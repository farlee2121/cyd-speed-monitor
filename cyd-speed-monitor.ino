#include <TFT_eSPI.h>
#include <LD2451.hpp>
#include <SD.h>
#include <SdFat.h>



// Q: Is there a way to get screen dimensions programmatically? Maybe once I look into LVGL
#define screenWidth 320
#ifndef screenHeight
#define screenHeight 240
#endif

using namespace esphome::ld245x;

#define P5RX 3
#define P5TX 1
#define CN1RX 22
#define CN1TX 27
#ifdef CYD2USB
  #define ld2451Serial Serial0
#elifdef PICO2350
  #define ld2451Serial Serial2
#endif

LD2451 ld2451;
TFT_eSPI tft = TFT_eSPI();
File logFile;
SdFat sd;
// SdFile logFile;
#define fontNum 2

void setup() {
  Serial.begin(LD2451_SERIAL_SPEED); 
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 3000) { delay(10); }

  Serial.println("Setting SD pins");
  SPI1.setRX(SD_RX);
  SPI1.setTX(SD_TX);
  SPI1.setSCK(SD_SCK);

  if (!SD.begin(SD_CS, SPI1)) {
    Serial.println("SD card initialization failed!");
  }
  else{
    logFile =  SD.open("example.txt", FILE_WRITE);
    logFile.write("hello sd\n");
    logFile.close();
    Serial.println("Wrote example");
  }
  
  // Start the tft display and set it to black
  tft.init();
  tft.setRotation(1); //This is the display in landscape
  
  // Clear the screen before writing to it
  tft.fillScreen(TFT_BLACK);

  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  int x = 5;
  int y = 10;
  tft.drawString("Hello", x, y, fontNum); // Left Aligned
  x = screenWidth / 2;
  // y += 16;
  #ifdef CYD2USB
    ld2451Serial.begin(LD2451_SERIAL_SPEED, SERIAL_8N1, P5RX, P5TX);
  #else
    ld2451Serial.begin(LD2451_SERIAL_SPEED);
  #endif
  ld2451.begin(ld2451Serial);
  ld2451.beginConfigurationSession();
  ld2451.queryFirmwareVersion();
  ld2451.queryMacAddress();
  ld2451.endConfigurationSession();


  LOG_INFO_FTS("Sensor name: '%s'\n", ld2451.getNameString());
  LOG_INFO_FTS("Firmware value: '%s'\n", ld2451.getFirmwareString());
  LOG_INFO_FTS("MacAddress value: '%s'\n", ld2451.getMacAddressString());
  
  tft.setTextColor(TFT_BLUE, TFT_BLACK);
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

// int i = 0;
void loop() {
  // LOG_INFO_FTS("Firmware value: '%s'\n", ld2451.getFirmwareString());
  if(ld2451.update()) {
    int sensor_got_valid_targets = ld2451.getNrValidTargets();
    while(0<sensor_got_valid_targets--) {
      auto target = ld2451.getTarget(sensor_got_valid_targets);
      tft.drawCentreString(target.format(), screenWidth/2, screenHeight/2, fontNum);
      Serial.println(target.format().c_str());
    }
  }
  else{
    tft.drawCentreString("No Targets", screenWidth/2, screenHeight/2, fontNum);
    tft.setTextColor(TFT_WHITE, TFT_BLACK);
    int x = 5;
    int y = 10;
    tft.drawString("Hello", x, y, fontNum); // Left Aligned
    x = screenWidth / 2;
    tft.setTextColor(TFT_BLUE, TFT_BLACK);
    tft.drawCentreString(ld2451.getNameString(), x, y, fontNum);
    y += 16;
    tft.drawCentreString(ld2451.getFirmwareString(), x, y, fontNum);
    y += 16;
    tft.drawCentreString(ld2451.getMacAddressString(), x, y, fontNum);
  }
}
