#include <TFT_eSPI.h>
#include <LD2451.hpp>
#include <SD.h>
#include <SPI.h>
#include <lvgl.h>

// ============================ CYD2USB (ESP32) ============================
// ESP32-2432S028 two-USB Cheap Yellow Display + HLK-LD2451
//
// Build with platformio env "cyd2usb".
//
// Requires in platformio.ini:
//   lib_deps:  bodmer/TFT_eSPI@^2.5.43
//              lvgl/lvgl@^9.3.0
//   build_flags: -DLV_CONF_SKIP -DLV_COLOR_DEPTH=16 -DLV_FONT_MONTSERRAT_24=1
//
// Architecture note: LVGL renders into drawBuf1/drawBuf2 and calls
// disp_flush(); disp_flush pushes those pixels to the panel through TFT_eSPI.
// TFT_eSPI is the hardware layer -- it must stay. LVGL never touches the
// panel itself.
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

HardwareSerial &ld2451Serial = Serial2;

// ---- Hardware display layer -------------------------------------------------
TFT_eSPI tft = TFT_eSPI();

// Two partial-render buffers, each 20 lines of the screen (~25 KB total).
static uint8_t drawBuf1[screenWidth * 20 * 2];
static uint8_t drawBuf2[screenWidth * 20 * 2];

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
static lv_obj_t *dotSd;       // green/red circle, bottom-left
static lv_obj_t *dotRadar;    // green/red circle, bottom-right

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

  // Centre: target readout, large
  lblTarget = lv_label_create(scr);
  lv_obj_set_width(lblTarget, screenWidth - 20);
  lv_label_set_long_mode(lblTarget, LV_LABEL_LONG_WRAP);
  lv_obj_align(lblTarget, LV_ALIGN_CENTER, 0, -10);
  lv_obj_set_style_text_align(lblTarget, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_text_font(lblTarget, &lv_font_montserrat_24, 0);
  lv_obj_set_style_text_color(lblTarget, lv_color_hex(0xFFFFFF), 0);
  lv_label_set_text(lblTarget, "Starting...");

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

// ---- Logging ----------------------------------------------------------------
void sdLog(const char *line) {
  if (!sdOk) return;
  File f = SD.open(LOG_FILENAME, FILE_APPEND);
  if (!f) return;
  f.print(millis());
  f.print(", ");
  f.println(line);
  f.close();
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

  // SD on the ESP32's default VSPI pins (already wired to the CYD socket).
  sdOk = SD.begin(SD_CS, SPI);
  Serial.println(sdOk ? "SD card initialized." : "SD card initialization failed!");

  lv_init();
  lv_tick_set_cb(my_tick_cb);

  lv_display_t *disp = lv_display_create(screenWidth, screenHeight);
  lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB565);
  lv_display_set_flush_cb(disp, disp_flush);
  lv_display_set_buffers(disp, drawBuf1, drawBuf2, sizeof(drawBuf1),
                         LV_DISPLAY_RENDER_MODE_PARTIAL);

  build_ui();
  set_dot(dotSd, sdOk);
  lv_timer_handler();   // render the initial frame now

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
