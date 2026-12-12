#include <Arduino.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <utility>

#if defined(CW_HUB75_SINGLE_SCAN)
#include <ESP32-VirtualMatrixPanel-I2S-DMA.h>
#endif

#ifndef CW_PANEL_SIZE
#define CW_PANEL_SIZE 64
#endif

#if defined(CW_CODEX_DISPLAY)
#include "CodexClockface.h"
using Clockface = CodexClockface;
#elif CW_PANEL_SIZE == 32
#include "CompactClockface.h"
using Clockface = CompactClockface;
#else
#include <Clockface.h>
#endif

// Commons
#include <WiFiController.h>
#include <CWDateTime.h>
#include <CWPreferences.h>
#include <CWWebServer.h>
#include <StatusController.h>

#define MIN_BRIGHT_DISPLAY_ON 4
#define MIN_BRIGHT_DISPLAY_OFF 0

#define ESP32_LED_BUILTIN 2

MatrixPanel_I2S_DMA *dma_display = nullptr;

Clockface *clockface;

WiFiController wifi;
CWDateTime cwDateTime;

bool autoBrightEnabled;
long autoBrightMillis = 0;
uint8_t currentBrightSlot = -1;

bool isValidI2SSpeed(uint32_t speed) {
  return speed == 8000000 || speed == 16000000 || speed == 20000000;
}

bool isValidDriver(uint32_t drv) {
  return drv >= 0 && drv <= 5;
}



Adafruit_GFX *displaySetup(bool swapBlueGreen, bool swapBlueRed, uint8_t displayBright, uint8_t displayRotation, uint8_t driver, uint32_t i2cSpeed)
{
#if defined(CW_HUB75_SINGLE_SCAN)
  // The DMA driver allocates one address per pair of rows. Double the DMA
  // height to scan every row through RGB1 on the single-scan panel.
  constexpr uint16_t dmaHeight = CW_PANEL_SIZE * 2;
#else
  constexpr uint16_t dmaHeight = CW_PANEL_SIZE;
#endif

#if defined(CONFIG_IDF_TARGET_ESP32S3)
  HUB75_I2S_CFG mxconfig(CW_PANEL_SIZE, dmaHeight, 1, {
    6, 7, 8, 14, 12, 13, // R1, G1, B1, R2, G2, B2
    9, 10, 5, 17, -1,    // A, B, C, D, E
    4, 15, 16            // LAT, OE, CLK
  });
#else
  HUB75_I2S_CFG mxconfig(CW_PANEL_SIZE, dmaHeight, 1);
#endif

  if (swapBlueGreen)
  {
    // Swap Blue and Green pins because the panel is RBG instead of RGB.
    std::swap(mxconfig.gpio.b1, mxconfig.gpio.g1);
    std::swap(mxconfig.gpio.b2, mxconfig.gpio.g2);
  }

  if (swapBlueRed)
  {
    // Swap Blue and Red pins. 
    std::swap(mxconfig.gpio.b1, mxconfig.gpio.r1);
    std::swap(mxconfig.gpio.b2, mxconfig.gpio.r2);
  }

  mxconfig.gpio.e = dmaHeight == 64 ? ClockwiseParams::getInstance()->E_pin : -1;
  mxconfig.clkphase = false;

  if (isValidDriver(driver)) {
    mxconfig.driver = static_cast<HUB75_I2S_CFG::shift_driver>(driver);
  } else {
    Serial.printf("[ERROR] Invalid driver from config:%d\n", driver);
  }
  if (isValidI2SSpeed(i2cSpeed)) {
    mxconfig.i2sspeed = static_cast<HUB75_I2S_CFG::clk_speed>(i2cSpeed);
  } else {
    Serial.printf("[ERROR] Invalid I2S speed from config:%d\n", i2cSpeed);
  }

  // Display Setup
  dma_display = new MatrixPanel_I2S_DMA(mxconfig);
  if (dma_display->begin()) {
    dma_display->setBrightness8(displayBright);
    dma_display->clearScreen();
    Serial.printf("[Display] HUB75 %dx%d initialized (%u scan addresses, E=%d)\n",
                  CW_PANEL_SIZE, CW_PANEL_SIZE, static_cast<unsigned>(dmaHeight / 2), mxconfig.gpio.e);
  } else {
    Serial.println("[Display] HUB75 initialization failed");
  }

#if defined(CW_HUB75_SINGLE_SCAN)
  auto *display = new VirtualMatrixPanel(*dma_display, 1, 1, CW_PANEL_SIZE, CW_PANEL_SIZE);
#else
  auto *display = dma_display;
#endif
  display->setRotation(displayRotation);
  return display;
}

void automaticBrightControl()
{
  if (autoBrightEnabled) {
    if (millis() - autoBrightMillis > 3000)
    {
      int16_t currentValue = analogRead(ClockwiseParams::getInstance()->ldrPin);

      uint16_t ldrMin = ClockwiseParams::getInstance()->autoBrightMin;
      uint16_t ldrMax = ClockwiseParams::getInstance()->autoBrightMax;

      const uint8_t minBright = (currentValue < ldrMin ? MIN_BRIGHT_DISPLAY_OFF : MIN_BRIGHT_DISPLAY_ON);
      uint8_t maxBright = ClockwiseParams::getInstance()->displayBright;

      uint8_t slots = 10; //10 slots
      uint8_t mapLDR = map(currentValue > ldrMax ? ldrMax : currentValue, ldrMin, ldrMax, 1, slots);
      uint8_t mapBright = map(mapLDR, 1, slots, minBright, maxBright);

      // Serial.printf("LDR: %d, mapLDR: %d, Bright: %d\n", currentValue, mapLDR, mapBright);
      if(abs(currentBrightSlot - mapLDR ) >= 2 || mapBright == 0){
           dma_display->setBrightness8(mapBright);
           currentBrightSlot=mapLDR;
          //  Serial.printf("setBrightness: %d , Update currentBrightSlot to %d\n", mapBright, mapLDR);
      }
      autoBrightMillis = millis();
    }
  }
}

void setup()
{
  Serial.begin(115200);
  pinMode(ESP32_LED_BUILTIN, OUTPUT);

  StatusController::getInstance()->blink_led(5, 100);

  ClockwiseParams::getInstance()->load();

  pinMode(ClockwiseParams::getInstance()->ldrPin, INPUT);

  uint8_t driver = ClockwiseParams::getInstance()->driver;
  uint32_t i2cSpeed = ClockwiseParams::getInstance()->i2cSpeed;
  
  auto *display = displaySetup(ClockwiseParams::getInstance()->swapBlueGreen, ClockwiseParams::getInstance()->swapBlueRed, ClockwiseParams::getInstance()->displayBright, ClockwiseParams::getInstance()->displayRotation, driver, i2cSpeed);
  clockface = new Clockface(display);

  autoBrightEnabled = (ClockwiseParams::getInstance()->autoBrightMax > 0);

  StatusController::getInstance()->clockwiseLogo();
  delay(1000);

  StatusController::getInstance()->wifiConnecting();
  wifi.begin(); // non-blocking; provisioning continues in loop()
}

// Runs once, as soon as Wi-Fi is up (stored credentials, Improv or AP portal).
void onNetworkReady()
{
  StatusController::getInstance()->ntpConnecting();
  cwDateTime.begin(ClockwiseParams::getInstance()->timeZone.c_str(), 
      ClockwiseParams::getInstance()->use24hFormat, 
      ClockwiseParams::getInstance()->ntpServer.c_str(),
      ClockwiseParams::getInstance()->manualPosix.c_str());
  clockface->setup(&cwDateTime);
}

void loop()
{
  cwDateTime.update();

  if (wifi.update()) // also services Improv Serial on every pass
  {
    onNetworkReady();
  }

  if (wifi.isConnected())
  {
    ClockwiseWebServer::getInstance()->handleHttpRequest();
    ezt::events();
  }

  if (wifi.connectionSucessfulOnce)
  {
    clockface->update();
  }

  automaticBrightControl();
}
