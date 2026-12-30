#include <TFT_eSPI.h>
#include <LD2451.hpp>
#include <SdFat.h>
#include <SPI.h>
#include <WiFi.h>
#include <time.h>
#include <esp_heap_caps.h>
#include <lvgl.h>

#define screenWidth 320
#define screenHeight 240

using namespace esphome::ld245x;

#define RADAR_RX 22   // radar TX -> this pin (P3 header, pin 2)
#define RADAR_TX 27   // radar RX -> this pin (CN1 header, pin 2)
#define SD_CS 5
#define SPEED_HISTORY_FILENAME "/speed-history.csv"
#define WIFI_FILENAME "/wifi.txt"
#define KPH_to_MPH(mph) (mph*0.6213712)

// How often to rejoin WiFi and re-sync the clock. 6 hours keeps the ESP32's
// internal-clock drift to roughly a second at most.
#define RESYNC_INTERVAL_MS (6UL * 60UL * 60UL * 1000UL)

#define DRAW_BUF_LINES 20
#define DRAW_BUF_BYTES (screenWidth * DRAW_BUF_LINES * 2)

HardwareSerial &ld2451Serial = Serial2;
SdFs sd;
TFT_eSPI tft = TFT_eSPI();

static uint8_t *drawBuf1 = nullptr;
static uint8_t *drawBuf2 = nullptr;

static uint32_t my_tick_cb(void) { return millis(); }

unsigned long abs_diff(unsigned long a, unsigned long b){
  if (a > b){
    return (a - b);
  }
  else {
    return (b - a);
  }
}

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

  // Radar output
  lblTarget = lv_label_create(scr);
  lv_obj_set_width(lblTarget, screenWidth - 20);
  lv_label_set_long_mode(lblTarget, LV_LABEL_LONG_WRAP);
  lv_obj_align(lblTarget, LV_ALIGN_CENTER, 0, -10);
  lv_obj_set_style_text_align(lblTarget, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(lblTarget, &lv_font_montserrat_24, 0);
  lv_obj_set_style_text_color(lblTarget, lv_color_hex(0xFFFFFF), 0);
  lv_label_set_text(lblTarget, "Starting...");

  // datetime readout
  lblClock = lv_label_create(scr);
  lv_obj_align(lblClock, LV_ALIGN_BOTTOM_MID, 0, -6);
  lv_obj_set_style_text_color(lblClock, lv_color_hex(0xAACCFF), 0);
  lv_label_set_text(lblClock, "----:--:--  --");

  // clock-sync indicator
  lv_obj_t *lblNet = lv_label_create(scr);
  lv_obj_set_style_text_color(lblNet, lv_color_hex(0xAAAAAA), 0);
  lv_label_set_text(lblNet, "Clock/wifi");
  lv_obj_align(lblNet, LV_ALIGN_TOP_LEFT, 22, 5);
  dotNet = make_dot(scr, LV_ALIGN_TOP_LEFT, 5, 5);

  // SD connection status
  lv_obj_t *lblSd = lv_label_create(scr);
  lv_obj_set_style_text_color(lblSd, lv_color_hex(0xAAAAAA), 0);
  lv_label_set_text(lblSd, "SD");
  lv_obj_align(lblSd, LV_ALIGN_TOP_LEFT, 157, 5);
  dotSd = make_dot(scr, LV_ALIGN_TOP_LEFT, 140, 5);

  // Radar connection status
  lv_obj_t *lblRad = lv_label_create(scr);
  lv_obj_set_style_text_color(lblRad, lv_color_hex(0xAAAAAA), 0);
  lv_label_set_text(lblRad, "Radar");
  lv_obj_align(lblRad, LV_ALIGN_TOP_LEFT, 247, 5);
  dotRadar = make_dot(scr, LV_ALIGN_TOP_LEFT, 230, 5);
}

static char wifiSsid[33] = "";   // 802.11 SSIDs are <= 32 octets
static char wifiPass[65] = "";   // typical PSK limit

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

  int c;
  size_t i = 0;
  while ((c = f.read()) >= 0 && c != '\n' && i < sizeof(line) - 1) {
    line[i++] = (char)c;
  }
  line[i] = '\0';
  trimTo(wifiSsid, line, sizeof(wifiSsid));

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

static bool timeValid() {
  return time(nullptr) > 1688000000;
}

tm nowUTC(){
  time_t now = time(nullptr);
  struct tm tmUTC;
  gmtime_r(&now, &tmUTC);
  return tmUTC;
}

tm nowLocal(){
  struct tm localNow; 
  getLocalTime(&localNow);
  return localNow;
}

// Render the current UTC date/time the same way it appears in the log.
// Puts at most 20 chars into out; returns false when the clock is unset
static bool formatNowForDisplay(char *out, size_t len) {
  if (!timeValid()) return false;
  struct tm tmUTC = nowLocal();
  strftime(out, len, "%Y-%m-%d %H:%M:%S", &tmUTC);
  return true;
}

void setTimezone(String timezone){
  // SOURCE: https://randomnerdtutorials.com/esp32-ntp-timezones-daylight-saving/
  // DOC: Timezone options: https://github.com/nayarsystems/posix_tz_db/blob/master/zones.csv
  Serial.printf("  Setting Timezone to %s\n",timezone.c_str());
  setenv("TZ",timezone.c_str(),1);  //  Now adjust the TZ.  Clock settings are adjusted to show the new local time
  tzset();
}

// return the timestamp or milliseconds from start if the clock wasn't set 
static std::string getTimestampUTC() {
  if (timeValid()) {
    struct tm now = nowUTC();
    char ts[24];
    strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%SZ", &now);
    return std::string(ts);
  } else {
    return std::string("ms="+std::to_string(millis()));
  }
}

static std::string getTimestamp() {
  if (timeValid()) {
    struct tm localNow = nowLocal();
    char ts[24];
    // We're not writing UTC, so don't include the Z at the end, which would suggest it's ISO 8601
    strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%S", &localNow);
    return std::string(ts);
  } else {
    return std::string("ms="+std::to_string(millis()));
  }
}

#define SPEED_HISTORY_HEADER "Local time, km/h, mph, target number, distance (meters), x, y, timestamp utc"
void ensureSpeedHistoryFile(){
  if(!sdOk) return;
  if(sd.exists(SPEED_HISTORY_FILENAME)){
    Serial.println("[SD] speed log file already exists");
  }
  else{
    FsFile f = sd.open(SPEED_HISTORY_FILENAME, O_WRONLY | O_CREAT | O_APPEND);
    if(!f) {
      Serial.println("[SD] failed to create history file");
      return;
    }
    f.println(SPEED_HISTORY_HEADER);
    f.flush();
    f.close();
    Serial.print("Wrote csv headers: "); Serial.println(SPEED_HISTORY_HEADER);
  }
}

void sdLog(RadarTarget &target) {
  if (!sdOk) return;
  FsFile f = sd.open(SPEED_HISTORY_FILENAME, O_WRONLY | O_CREAT | O_APPEND);
  if (!f) return;
  f.print(getTimestamp().c_str());
  f.print(", ");
  f.print(target.v);
  f.print(", ");
  f.print(KPH_to_MPH(target.v));
  f.print(", ");
  f.print(target.id);
  f.print(", ");
  f.print(target.d);
  f.print(", ");
  f.print(target.x);
  f.print(", ");
  f.print(target.y);
  f.print(", ");
  f.println(getTimestampUTC().c_str());
  // I think close is suppose to flush, but I'm seeing significant delay in record writes
  f.flush(); 
  f.close();
}

static bool wifiConfigured() {
  return wifiSsid[0] != '\0';
}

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

  configTime(0, 0, "pool.ntp.org");   // UTC: no offset, no DST
  for (int i = 0; i < 80 && !timeValid(); i++) delay(100);

  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);

  bool ok = timeValid();
  Serial.println(ok ? "[NTP] clock synced" : "[NTP] sync timed out");
  return ok;
}

static uint32_t lastSyncMs = 0; 

/// @brief Resync the clock with a Network Time Protocol. The CYD doesn't have an RTC to keep time precisely. 
/// It won't have any time set at boot and the clock will drift 
static void resyncIfDue() {
  if (!wifiConfigured()) return;
  if (lastSyncMs != 0 && millis() - lastSyncMs < RESYNC_INTERVAL_MS) return;

  lastSyncMs = millis();          // set BEFORE the attempt: a slow/failed
                                  // sync must not immediately re-trigger
  bool ok = syncNow();
  set_dot(dotNet, ok);
}

static std::string lastShown;   // skip redraw when unchanged
static unsigned long lastTargetUpdateTime = 0;
static long delayClearAfterLastTargetUpdateMilliseconds = 3000;
static bool showingTargets = false;

void setup() {
  Serial.begin(115200);
  for (int i = 0; i < 50 && !Serial; i++) delay(100);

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

  SPI.begin();   // ensure VSPI is initialized before SdFat claims it
  sdOk = sd.begin(SdSpiConfig(SD_CS, SHARED_SPI, SD_SCK_MHZ(25)));
  if (sdOk) {
    Serial.print("SD card mounted (fs type ");
    Serial.print(sd.vol()->fatType());
    Serial.println(").");   // exFAT shows as its own fatType code
    ensureSpeedHistoryFile();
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

  if (readWifiConfig()) {
    lastSyncMs = millis();
    set_dot(dotNet, syncNow());
    // probably want to fetch the timezone from settings on the SD card or such.
    setTimezone("CST6CDT,M3.2.0,M11.1.0");
  } else {
    Serial.println("No WiFi credentials -- using ms from boot as timestamp.");
  }

  delay(100);

  ld2451Serial.begin(LD2451_SERIAL_SPEED, SERIAL_8N1, RADAR_RX, RADAR_TX);

  ld2451.begin(ld2451Serial);
  ld2451.beginConfigurationSession();
  ld2451.queryFirmwareVersion();
  ld2451.queryMacAddress();
  ld2451.setBluetoothEnabled(false);
  ld2451.rebootModule();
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
  lv_label_set_text(lblTarget, "No Target");
}

void loop() {
  // Periodic clock resync (blocked, bounded; see RESYNC_INTERVAL_MS).
  resyncIfDue();

  // On-screen clock: refresh the label only when the second changes.
  static char lastClockText[20] = "";
  char clockText[20];
  if (formatNowForDisplay(clockText, sizeof(clockText))) {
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
    int nr = ld2451.getNrValidTargets();
    while (0 < nr--) {
      auto target = ld2451.getTarget(nr);
      if(nr == 0){
        std::string text = std::to_string(std::lround(KPH_to_MPH(abs(target.v)))) + "mph";
        // for the moment, just writing one target. I'd like to show the other targets nearby in smaller text, but I'll need to learn more lvgl for that
        if (text != lastShown) {
          lastShown = text;
          lv_label_set_text(lblTarget, text.c_str());
        }
      }
      Serial.print(getTimestamp().c_str()); Serial.println(target.format().c_str());
      sdLog(target);
    }
    lastTargetUpdateTime = millis();
  } else if (showingTargets && abs_diff(millis(),lastTargetUpdateTime) > delayClearAfterLastTargetUpdateMilliseconds) {
    showingTargets = false;
    lv_label_set_text(lblTarget, "No Targets");
  }

  lv_timer_handler();
  delay(5);
}
