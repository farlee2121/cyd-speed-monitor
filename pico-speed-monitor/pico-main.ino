//
// Runs on https://www.waveshare.com/rp2350-lcd-1.47-a.htm
//
#include <TFT_eSPI.h>
#include <LD2451.hpp>
#include <SD.h>
#include <SPI.h>

#define screenWidth 320
#define screenHeight 172

using namespace esphome::ld245x;

#define SD_CS 15
#define SD_MISO 12
#define SD_MOSI 11
#define SD_SCK 10
#define LOG_FILENAME "/speed.log"

HardwareSerial &ld2451Serial = Serial2;

LD2451 ld2451;
TFT_eSPI tft = TFT_eSPI();
bool sdOk = false;

#define fontNum 2

void sdLog(const char *line) {
  if (!sdOk) return;
  File f = SD.open(LOG_FILENAME, FILE_WRITE);
  if (!f) return;
  f.print(millis());
  f.print(", ");
  f.println(line);
  f.close();
}

void setup() {

  Serial.begin(115200);
  for (int i = 0; i < 50 && !Serial; i++) delay(100);

  tft.init();
  tft.setRotation(1);
  tft.fillScreen(TFT_BLACK);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString("Booting...", 5, 10, fontNum);

  // Route SPI1 to the Waveshare SD socket before touching the card.
  SPI1.setRX(SD_MISO);
  SPI1.setTX(SD_MOSI);
  SPI1.setSCK(SD_SCK);
  sdOk = SD.begin(SD_CS, SPI1);

  if (sdOk) {
    Serial.println("SD card initialized.");
    tft.setTextColor(TFT_GREEN, TFT_BLACK);
    tft.drawString("SD OK", 5, screenHeight - 20, fontNum);
  } else {
    Serial.println("SD card initialization failed!");
    tft.setTextColor(TFT_RED, TFT_BLACK);
    tft.drawString("SD FAIL", 5, screenHeight - 20, fontNum);
  }

  delay(100);

  ld2451Serial.begin(LD2451_SERIAL_SPEED);

  ld2451.begin(ld2451Serial);
  ld2451.beginConfigurationSession();
  ld2451.queryFirmwareVersion();
  ld2451.queryMacAddress();
  ld2451.endConfigurationSession();

  LOG_INFO_FTS("Sensor name: '%s'\n", ld2451.getNameString());
  LOG_INFO_FTS("Firmware value: '%s'\n", ld2451.getFirmwareString());
  LOG_INFO_FTS("MacAddress value: '%s'\n", ld2451.getMacAddressString());


  if (strlen(ld2451.getFirmwareString()) == 0) {
    Serial.println("LD2451 not responding -- check TX/RX wiring and power.");
    tft.setTextColor(TFT_ORANGE, TFT_BLACK);
    tft.drawCentreString("No radar reply!",
                         screenWidth / 2, screenHeight - 40, fontNum);
  }

  tft.setTextColor(TFT_BLUE, TFT_BLACK);
  int x = screenWidth / 2;
  int y = 10;
  tft.drawCentreString(ld2451.getNameString(), x, y, fontNum);
  y += 16;
  char firmwareMessage[35];
  sprintf(firmwareMessage, "firmware: %s", ld2451.getFirmwareString());
  tft.drawCentreString(firmwareMessage, x, y, fontNum);
  y += 16;
  char macAddressMessage[35];
  sprintf(macAddressMessage, "mac: %s", ld2451.getMacAddressString());
  tft.drawCentreString(macAddressMessage, x, y, fontNum);
}

void loop() {
  if (ld2451.update()) {
    int nr = ld2451.getNrValidTargets();
    while (0 < nr--) {
      auto target = ld2451.getTarget(nr);
      String text = target.format();
      tft.drawCentreString(text, screenWidth / 2, screenHeight / 2, fontNum);
      Serial.println(text.c_str());
      sdLog(text.c_str());
    }
  } else {
    tft.drawCentreString("No Targets    ", screenWidth / 2, screenHeight / 2, fontNum);
  }
}
