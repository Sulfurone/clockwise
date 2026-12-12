#include <Arduino.h>
#include <ESP32-HUB75-MatrixPanel-I2S-DMA.h>
#include <ESP32-VirtualMatrixPanel-I2S-DMA.h>
#include <utility>

#include "CodexDisplay.h"
#include "DeviceConfig.h"
#include "DeviceStatus.h"
#include "DeviceWebServer.h"
#include "WiFiProvisioner.h"

namespace {

constexpr uint16_t kPanelSize = 32;
// Single-scan 32x32 panel requires 32 row addresses (5 address pins A..E),
// so DMA height is doubled to 64 and wrapped in a 32x32 VirtualMatrixPanel.
constexpr uint16_t kDmaHeight = kPanelSize * 2;

MatrixPanel_I2S_DMA *dmaDisplay = nullptr;
VirtualMatrixPanel *virtualDisplay = nullptr;
CodexDisplay *codexDisplay = nullptr;
WiFiProvisioner wifi;

bool autoBrightEnabled = false;
uint8_t currentBright = 32;
unsigned long lastLdrReadAt = 0;

bool isValidDriver(uint8_t drv)
{
  return drv <= 5;
}

Adafruit_GFX &setupDisplay(const DeviceConfig &cfg)
{
#if defined(CONFIG_IDF_TARGET_ESP32S3)
  HUB75_I2S_CFG mxconfig(kPanelSize, kDmaHeight, 1, {
    6, 7, 8, 14, 12, 13,  // R1, G1, B1, R2, G2, B2
    9, 10, 5, 17, -1,     // A, B, C, D, E
    4, 15, 16             // LAT, OE, CLK
  });
#else
  HUB75_I2S_CFG mxconfig(kPanelSize, kDmaHeight, 1);
#endif

  if (cfg.swapBlueGreen) {
    std::swap(mxconfig.gpio.b1, mxconfig.gpio.g1);
    std::swap(mxconfig.gpio.b2, mxconfig.gpio.g2);
  }
  if (cfg.swapBlueRed) {
    std::swap(mxconfig.gpio.b1, mxconfig.gpio.r1);
    std::swap(mxconfig.gpio.b2, mxconfig.gpio.r2);
  }

  mxconfig.gpio.e = cfg.ePin;
  mxconfig.clkphase = false;

  if (isValidDriver(cfg.driver)) {
    mxconfig.driver = static_cast<HUB75_I2S_CFG::shift_driver>(cfg.driver);
  }
  if (cfg.i2cSpeed > 0) {
    mxconfig.i2sspeed = static_cast<HUB75_I2S_CFG::clk_speed>(cfg.i2cSpeed);
  }

  dmaDisplay = new MatrixPanel_I2S_DMA(mxconfig);
  if (dmaDisplay->begin()) {
    dmaDisplay->setBrightness8(cfg.displayBright);
    dmaDisplay->clearScreen();
    Serial.printf("[Display] HUB75 %ux%u initialized (E=%d)\n",
                  static_cast<unsigned>(kPanelSize), static_cast<unsigned>(kPanelSize), mxconfig.gpio.e);
  } else {
    Serial.println("[Display] HUB75 initialization failed");
  }

  virtualDisplay = new VirtualMatrixPanel(*dmaDisplay, 1, 1, kPanelSize, kPanelSize);
  virtualDisplay->setRotation(cfg.displayRotation);
  return *virtualDisplay;
}

void updateAutoBrightness()
{
  if (!autoBrightEnabled || millis() - lastLdrReadAt < 3000UL) {
    return;
  }
  lastLdrReadAt = millis();

  const auto &cfg = DeviceConfig::instance();
  const uint16_t raw = static_cast<uint16_t>(analogRead(cfg.ldrPin));
  const uint16_t clamped = constrain(raw, cfg.autoBrightMin, cfg.autoBrightMax);
  const uint8_t target = static_cast<uint8_t>(
      map(clamped, cfg.autoBrightMin, cfg.autoBrightMax, 0, cfg.displayBright));

  if (abs(static_cast<int>(currentBright) - static_cast<int>(target)) > 1) {
    currentBright = target;
    dmaDisplay->setBrightness8(currentBright);
  }
}

}  // namespace

void setup()
{
  Serial.begin(115200);

  auto &cfg = DeviceConfig::instance();
  cfg.load();
  pinMode(cfg.ldrPin, INPUT);

  Adafruit_GFX &display = setupDisplay(cfg);
  codexDisplay = new CodexDisplay(display);

  autoBrightEnabled = (cfg.autoBrightMax > 0 && cfg.autoBrightMax > cfg.autoBrightMin);
  currentBright = cfg.displayBright;

  DeviceStatus::showBootSplash(display);
  delay(600);

  wifi.begin(display);
}

void loop()
{
  if (wifi.update()) {
    codexDisplay->begin();
  }

  if (wifi.isConnected()) {
    DeviceWebServer::instance().handle();
  }

  if (wifi.connectedOnce()) {
    codexDisplay->update();
  }

  updateAutoBrightness();
}
