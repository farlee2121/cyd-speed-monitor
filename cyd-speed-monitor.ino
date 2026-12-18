#include <TFT_eSPI.h>
#include <LD2451.hpp>
#include <SdFat.h>
#include <SPI.h>
#include <WiFi.h>
#include <time.h>
#include <esp_heap_caps.h>
#include <lvgl.h>

// ============================ CYD2USB (ESP32) ============================
// ESP32-2432S028 two-USB Cheap Yellow Display + HLK-LD2451
//
// Build with platformio env "cyd2usb".
//
// Requires in platformio.ini:
//   lib_deps:  bodmer/TFT_eSPI@^2.5.43
//              lvgl/lvgl@^9.3.0
//              greiman/SdFat@^2.3.0
//   build_flags: -DLV_CONF_SKIP -DLV_COLOR_FORMAT_DEFAULT=LV_COLOR_FORMAT_RGB565
//                -DLV_FONT_MONTSERRAT_24=1
//
// Architecture note: LVGL renders into drawBuf1/drawBuf2 and calls
// disp_flush(); disp_flush pushes those pixels to the panel through TFT_eSPI.
// TFT_eSPI is the hardware layer -- it must stay. LVGL never touches the
// panel itself.
//
// RAM note: the draw buffers are allocated from the heap at runtime
// (heap_caps_malloc, DMA-capable) rather than as static arrays. Static
// placement overflows the ESP32's dram0 segment once the WiFi stack's
// static footprint is included.
//
// SD card: uses Bill Greiman's SdFat v2 instead of the bundled SD library.
// The SdFs class auto-detects the filesystem, so FAT16/FAT32 cards and
// exFAT cards (>32 GB, straight out of the box) all mount. NOTE: the SdFat
// instance is deliberately named 'sd' (lowercase): the ESP32 Arduino core's
// bundled SD library defines its own global 'SD', and since PlatformIO's
// dependency finder can pull that library into the build via the include
// graph, a same-named global here collides at link time.
//
// WiFi credentials: read from a file named "wifi.txt" in the SD card root,
// two lines, no quotes:
//     line 1: SSID
//     line 2: password
// (Windows Notepad-style CRLF line endings are handled.) If the file or SD
// card is missing, time sync is skipped and ms-only timestamps are logged.
// Keeping secrets on the removable card also keeps them out of the firmware
// binary, which is convenient when sharing the project.
//
// Timestamping: the board has no RTC, so time comes from NTP over WiFi.
// The sketch syncs once at boot, then re-syncs every RESYNC_INTERVAL_MS
// (see below) to cancel the internal clock's drift. During a (bounded,
// ~15 s worst-case) sync the loop blocks, so a couple of radar frames are
// skipped -- the log is simply missing those lines, not corrupted.
// WiFi is off between syncs. The on-screen clock (bottom-centre) shows UTC;
// it matches the timestamps written to speed.log.
//
// Wiring:
//   SD:     default VSPI pins (SCK=18, MISO=19, MOSI=23, CS=5).
//   Radar:  Serial2 (UART2) at GPIO22 (RX) / GPIO27 (TX) -- the free pins on
//           the P3/CN1 headers. Do NOT wire the radar to the JST 'UART'
//           connector: those pins go through the CH340 USB chip.

#define screenWidth 320
#define screenHeight 240

using namespace esphome::ld245x;

#define RADAR_RX 22   // radar TX -> this pin (P3 header, pin 2)
#define RADAR_TX 27   // radar RX -> this pin (CN1 header, pin 2)
#define SD_CS 5
#define LOG_FILENAME "/speed.log"
#define WIFI_FILENAME "/wifi.txt"

// How often to rejoin WiFi and re-sync the clock. 6 hours keeps the ESP32's
// internal-clock drift to roughly a second at most.
#define RESYNC_INTERVAL_MS (6UL * 60UL * 60UL * 1000UL)

// Draw buffer geometry: 20 scanlines each, 2 bytes/pixel (RGB565), two
// buffers. 12.8 KB apiece -- allocated at runtime, see RAM note above.
#define DRAW_BUF_LINES 20
#define DRAW_BUF_BYTES (screenWidth * DRAW_BUF_LINES * 2)

HardwareSerial &ld2451Serial = Serial2;

// ---- SD (SdFat v2: FAT16/FAT32/exFAT) ----------------------------------------
// SdFs auto-detects the filesystem type at mount. Files are FsFile objects,
// and open() flags are SdFat's O_* codes (not the ESP32 SD lib's modes).
// Named 'sd' to avoid clashing with the core SD library's global 'SD'.
SdFs sd;

// ---- Hardware display layer -------------------------------------------------
TFT_eSPI tft = TFT_eSPI();

static uint8_t *drawBuf1 = nullptr;
static uint8_t *drawBuf2 = nullptr;

static uint32_t my_tick_cb(void) { return millis(); }

void disp_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
  uint32_t w = area->x2 - area->x1 + 1;
  uint32_t h = area->y2 - area->y1 + 1;
  tft.startWrite();
  tft.setAddrWindow(area->x1, area->y1, w, h);
  // swap=true: byte-swaps the RGB565 pixels from LVGL's little-endian buffer
  // into the SPI big-endian wire order. If colors render wrong, toggle this
  // flag before touching anything else.
  tft.pushColors((uint16_t *)px_map, w * h, true);
  tft.endWrite();
  lv_display_flush_ready(disp);
}

// ---- UI ---------------------------------------------------------------------
LD2451 ld2451;
bool sdOk = false;

static lv_obj_t *lblName;
static lv_obj_t *lblFw;
static lv_obj_t *lblMac;
static lv_obj_t *lblTarget;   // big centre readout
static lv_obj_t *lblClock;    // date/time readout, bottom-centre
static lv_obj_t *dotSd;       // green/red circle, bottom-left
static lv_obj_t *dotRadar;    // green/red circle, bottom-right
static lv_obj_t *dotNet;      // green/red circle, top-right (clock sync)

static lv_obj_t *make_dot(lv_obj_t *parent, lv_align_t align,
                          lv_coord_t x_ofs, lv_coord_t y_ofs) {
  lv_obj_t *d = lv_obj_create(parent);
  lv_obj_remove_style_all(d);
  lv_obj_set_size(d, 12, 12);
  lv_obj_set_style_radius(d, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_opa(d, LV_OPA_COVER, 0);
  lv_obj_set_style_bg_color(d, lv_color_hex(0x888888), 0);
  lv_obj_align(d, align, x_ofs, y_ofs);
  return d;
}

static void set_dot(lv_obj_t *dot, bool ok) {
  lv_obj_set_style_bg_color(dot, lv_color_hex(ok ? 0x00CC44 : 0xCC2200), 0);
}

static void build_ui() {
  lv_obj_t *scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, lv_color_hex(0x000000), 0);

  // Header: sensor identity (small, muted blue)
  lblName = lv_label_create(scr);
  lv_obj_align(lblName, LV_ALIGN_TOP_LEFT, 5, 5);
  lv_obj_set_style_text_color(lblName, lv_color_hex(0x88AAFF), 0);
  lv_label_set_text(lblName, "...");

  lblFw = lv_label_create(scr);
  lv_obj_align(lblFw, LV_ALIGN_TOP_LEFT, 5, 25);
  lv_obj_set_style_text_color(lblFw, lv_color_hex(0x5577AA), 0);
  lv_label_set_text(lblFw, "fw: ?");

  lblMac = lv_label_create(scr);
  lv_obj_align(lblMac, LV_ALIGN_TOP_LEFT, 5, 45);
  lv_obj_set_style_text_color(lblMac, lv_color_hex(0x5577AA), 0);
  lv_label_set_text(lblMac, "mac: ?");

  // Top-right: clock-sync indicator
  lv_obj_t *lblNet = lv_label_create(scr);
  lv_obj_set_style_text_color(lblNet, lv_color_hex(0xAAAAAA), 0);
  lv_label_set_text(lblNet, "Clock");
  lv_obj_align(lblNet, LV_ALIGN_TOP_RIGHT, -34, 5);
  dotNet = make_dot(scr, LV_ALIGN_TOP_RIGHT, -16, 7);

  // Centre: target readout, large
  lblTarget = lv_label_create(scr);
  lv_obj_set_width(lblTarget, screenWidth - 20);
  lv_label_set_long_mode(lblTarget, LV_LABEL_LONG_WRAP);
  lv_obj_align(lblTarget, LV_ALIGN_CENTER, 0, -10);
  lv_obj_set_style_text_align(lblTarget, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(lblTarget, &lv_font_montserrat_24, 0);
  lv_obj_set_style_text_color(lblTarget, lv_color_hex(0xFFFFFF), 0);
  lv_label_set_text(lblTarget, "Starting...");

  // Bottom-centre: date/time readout (default 14 px font), grey-blue.
  lblClock = lv_label_create(scr);
  lv_obj_align(lblClock, LV_ALIGN_BOTTOM_MID, 0, -6);
  lv_obj_set_style_text_color(lblClock, lv_color_hex(0xAACCFF), 0);
  lv_label_set_text(lblClock, "----:--:--  --");

  // Footer status indicators
  lv_obj_t *lblSd = lv_label_create(scr);
  lv_obj_set_style_text_color(lblSd, lv_color_hex(0xAAAAAA), 0);
  lv_label_set_text(lblSd, "SD");
  lv_obj_align(lblSd, LV_ALIGN_BOTTOM_LEFT, 22, -6);
  dotSd = make_dot(scr, LV_ALIGN_BOTTOM_LEFT, 5, -6);

  lv_obj_t *lblRad = lv_label_create(scr);
  lv_obj_set_style_text_color(lblRad, lv_color_hex(0xAAAAAA), 0);
  lv_label_set_text(lblRad, "RADAR");
  lv_obj_align(lblRad, LV_ALIGN_BOTTOM_RIGHT, -30, -6);
  dotRadar = make_dot(scr, LV_ALIGN_BOTTOM_RIGHT, -12, -6);
}

// ---- WiFi credentials from SD ------------------------------------------------
static char wifiSsid[33] = "";   // 802.11 SSIDs are <= 32 octets
static char wifiPass[65] = "";   // typical PSK limit

// Trim trailing CR/LF/space and cap the length at n-1 chars.
static void trimTo(char *dst, const char *src, size_t n) {
  size_t len = strlen(src);
  while (len > 0 && (src[len - 1] == '\r' || src[len - 1] == '\n' ||
                     src[len - 1] == ' ' || src[len - 1] == '\t')) {
    len--;
  }
  if (len >= n) len = n - 1;
  memcpy(dst, src, len);
  dst[len] = '\0';
}

// Read /wifi.txt: line 1 = SSID, line 2 = password. Returns true if an SSID
// was found. Leaves buffers empty on any failure -- the sketch then runs
// in ms-only timestamp mode rather than refusing to boot.
static bool readWifiConfig() {
  wifiSsid[0] = wifiPass[0] = '\0';

  if (!sdOk) {
    Serial.println("[WiFi] no SD card -- no credentials available");
    return false;
  }
  FsFile f = sd.open(WIFI_FILENAME, O_RDONLY);
  if (!f) {
    Serial.println("[WiFi] no " WIFI_FILENAME " on SD card");
    return false;
  }

  char line[80];
  if (!f.available()) {
    Serial.println("[WiFi] " WIFI_FILENAME " is empty");
    f.close();
    return false;
  }

  // Line 1: SSID
  int c;
  size_t i = 0;
  while ((c = f.read()) >= 0 && c != '\n' && i < sizeof(line) - 1) {
    line[i++] = (char)c;
  }
  line[i] = '\0';
  trimTo(wifiSsid, line, sizeof(wifiSsid));

  // Line 2: password (optional -- open networks have none)
  i = 0;
  while ((c = f.read()) >= 0 && c != '\n' && i < sizeof(line) - 1) {
    line[i++] = (char)c;
  }
  line[i] = '\0';
  trimTo(wifiPass, line, sizeof(wifiPass));

  f.close();

  bool ok = wifiSsid[0] != '\0';
  Serial.println(ok ? "[WiFi] credentials loaded from SD"
                    : "[WiFi] " WIFI_FILENAME " has no SSID");
  return ok;
}

// ---- Time helpers -----------------------------------------------------------
// True once NTP has set the clock (epoch later than mid-2023).
static bool timeValid() {
  return time(nullptr) > 1688000000;
}

// Render the current UTC date/time the same way it appears in the log.
// Puts at most 20 chars into out; returns false when the clock is unset
// (caller then shows dashes instead).
static bool formatNow(char *out, size_t len) {
  if (!timeValid()) return false;
  time_t now = time(nullptr);
  struct tm tmUTC;
  gmtime_r(&now, &tmUTC);
  strftime(out, len, "%Y-%m-%d %H:%M:%S", &tmUTC);
  return true;
}

// ---- Logging ----------------------------------------------------------------
// Emit the timestamp prefix for a log line: ISO-8601 UTC when the clock is
// set, otherwise a ms-since-boot marker so the log stays unambiguous.
static void logTimestamp(FsFile &f) {
  if (timeValid()) {
    char ts[24];
    time_t now = time(nullptr);
    struct tm tmUTC;
    gmtime_r(&now, &tmUTC);
    strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%SZ", &tmUTC);
    f.print(ts);
  } else {
    f.print("ms=");
    f.print(millis());
  }
}

void sdLog(const char *line) {
  if (!sdOk) return;
  FsFile f = sd.open(LOG_FILENAME, O_WRONLY | O_CREAT | O_APPEND);
  if (!f) return;
  logTimestamp(f);
  f.print(", ");
  f.println(line);
  f.close();
}

// ---- WiFi + NTP sync ---------------------------------------------------------
static bool wifiConfigured() {
  return wifiSsid[0] != '\0';
}

// One full sync attempt: join WiFi, ask NTP, drop the radio again.
// BLOCKING -- up to ~15 s worst case. Returns true if the clock is valid.
static bool syncNow() {
  if (!wifiConfigured()) return false;

  Serial.print("[NTP] Connecting to WiFi");
  WiFi.mode(WIFI_STA);
  WiFi.begin(wifiSsid, wifiPass);
  // Bounded: don't wedge the logger on a bad network. ~12 s total.
  for (int i = 0; i < 120 && WiFi.status() != WL_CONNECTED; i++) {
    delay(100);
    if (i % 10 == 0) Serial.print('.');
  }
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("\n[NTP] WiFi failed");
    return false;
  }
  Serial.println(" ok");

  // Re-calling configTime re-arms the SNTP request.
  configTime(0, 0, "pool.ntp.org");   // UTC: no offset, no DST
  for (int i = 0; i < 80 && !timeValid(); i++) delay(100);

  // Done with WiFi either way: the internal clock keeps running. Drop radio.
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);

  bool ok = timeValid();
  Serial.println(ok ? "[NTP] clock synced" : "[NTP] sync timed out");
  return ok;
}

static uint32_t lastSyncMs = 0;   // millis() of the last attempt (0 = never)

// Called from loop(): performs a resync when the interval has elapsed.
static void resyncIfDue() {
  if (!wifiConfigured()) return;
  if (lastSyncMs != 0 && millis() - lastSyncMs < RESYNC_INTERVAL_MS) return;

  lastSyncMs = millis();          // set BEFORE the attempt: a slow/failed
                                  // sync must not immediately re-trigger
  bool ok = syncNow();
  set_dot(dotNet, ok);
}

// ---- Target display bookkeeping ---------------------------------------------
static String lastShown;   // skip redraw when unchanged
static bool showingTargets = false;

void setup() {
  // Bounded wait for the serial monitor instead of blocking forever, so the
  // sketch still runs headless.
  Serial.begin(115200);
  for (int i = 0; i < 50 && !Serial; i++) delay(100);

  // Initialize the panel AND the backlight (TFT_BL=21 comes from build flags).
  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);

  // Allocate the LVGL draw buffers from the heap (DMA-capable, internal
  // RAM). Static arrays of this size overflow the ESP32's dram0 segment
  // at link time; the heap absorbs them easily at runtime.
  drawBuf1 = (uint8_t *)heap_caps_malloc(DRAW_BUF_BYTES,
                                         MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  drawBuf2 = (uint8_t *)heap_caps_malloc(DRAW_BUF_BYTES,
                                         MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  if (!drawBuf1 || !drawBuf2) {
    Serial.println("FATAL: LVGL draw buffer allocation failed");
    tft.fillScreen(TFT_RED);
    while (true) delay(1000);   // halt with a visible indication
  }

  // Mount the card with SdFat: the SdFs class auto-detects FAT vs exFAT.
  // SdSpiConfig(csPin, busMode, speed) -- SdFat drives the hardware SPI
  // object itself, which on the ESP32 defaults to the VSPI pins (18/19/23)
  // already wired to the CYD's card socket. SHARED_SPI is the safe mode
  // (works even if other devices later share the bus). 25 MHz is reliable
  // on short CYD socket traces; raise to SD_SCK_MHZ(40) if you need it.
  SPI.begin();   // ensure VSPI is initialized before SdFat claims it
  sdOk = sd.begin(SdSpiConfig(SD_CS, SHARED_SPI, SD_SCK_MHZ(25)));
  if (sdOk) {
    Serial.print("SD card mounted (fs type ");
    Serial.print(sd.vol()->fatType());
    Serial.println(").");   // exFAT shows as its own fatType code
  } else {
    Serial.println("SD card mount failed!");
  }

  lv_init();
  lv_tick_set_cb(my_tick_cb);

  lv_display_t *disp = lv_display_create(screenWidth, screenHeight);
  lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(disp, disp_flush);
  lv_display_set_buffers(disp, drawBuf1, drawBuf2, DRAW_BUF_BYTES,
                         LV_DISPLAY_RENDER_MODE_PARTIAL);

  build_ui();
  set_dot(dotSd, sdOk);
  set_dot(dotNet, false);
  lv_timer_handler();   // render the initial frame now

  // Load credentials (needs SD up), then do the initial clock sync.
  // With no credentials, red dot stays and ms-only timestamps are logged.
  if (readWifiConfig()) {
    lastSyncMs = millis();
    set_dot(dotNet, syncNow());
  } else {
    Serial.println("No WiFi credentials -- logging ms-only timestamps.");
  }

  delay(100);

  // UART2 on the free GPIO22/27 pair -- completely separate from UART0,
  // which stays dedicated to the CH340 USB port.
  ld2451Serial.begin(LD2451_SERIAL_SPEED, SERIAL_8N1, RADAR_RX, RADAR_TX);

  ld2451.begin(ld2451Serial);
  ld2451.beginConfigurationSession();
  ld2451.queryFirmwareVersion();
  ld2451.queryMacAddress();
  ld2451.endConfigurationSession();

  const char *fw = ld2451.getFirmwareString();
  const char *mac = ld2451.getMacAddressString();
  LOG_INFO_FTS("Sensor name: '%s'\n", ld2451.getNameString());
  LOG_INFO_FTS("Firmware value: '%s'\n", fw);
  LOG_INFO_FTS("MacAddress value: '%s'\n", mac);

  bool radarOk = (fw != nullptr) && (strlen(fw) > 0);
  if (!radarOk) {
    Serial.println("LD2451 not responding -- check TX/RX wiring and power.");
  }
  set_dot(dotRadar, radarOk);

  lv_label_set_text_fmt(lblName, "%s", ld2451.getNameString());
  lv_label_set_text_fmt(lblFw, "fw: %s", radarOk ? fw : "no reply");
  lv_label_set_text_fmt(lblMac, "mac: %s", radarOk ? mac : "no reply");
}

void loop() {
  // Periodic clock resync (blocked, bounded; see RESYNC_INTERVAL_MS).
  resyncIfDue();

  // On-screen clock: refresh the label only when the second changes.
  // (Building the string every loop would just burn CPU repainting.)
  static char lastClockText[20] = "";
  char clockText[20];
  if (formatNow(clockText, sizeof(clockText))) {
    if (strcmp(clockText, lastClockText) != 0) {
      strcpy(lastClockText, clockText);
      lv_label_set_text(lblClock, clockText);
    }
  } else if (lastClockText[0] != '\0') {
    lastClockText[0] = '\0';
    lv_label_set_text(lblClock, "--:--:--  (no clock)");
  }

  if (ld2451.update()) {
    if (!showingTargets) {
      showingTargets = true;
      lastShown = "";   // force redraw
    }
    String text;
    int nr = ld2451.getNrValidTargets();
    while (0 < nr--) {
      auto target = ld2451.getTarget(nr);
      text += target.format();
      text += '\n';
      Serial.println(target.format().c_str());
      sdLog(target.format().c_str());
    }
    if (text != lastShown) {
      lastShown = text;
      lv_label_set_text(lblTarget, text.c_str());
    }
  } else if (showingTargets) {
    showingTargets = false;
    lv_label_set_text(lblTarget, "No Targets");
  }

  lv_timer_handler();
  delay(5);
}
