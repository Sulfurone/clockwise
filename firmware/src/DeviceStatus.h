#pragma once

#include <Arduino.h>
#include <Adafruit_GFX.h>

struct DeviceStatus
{
  static void showBootSplash(Adafruit_GFX &display)
  {
    display.fillScreen(0);
    display.drawRect(0, 0, 32, 32, 0x39E7);
    display.fillRect(5, 7, 22, 3, 0x1E70);   // emerald bar
    display.fillRect(5, 14, 16, 3, 0xFD66);  // amber bar
    display.fillRect(5, 21, 10, 3, 0xF9A6);  // coral bar
  }

  static void showWifiConnecting(Adafruit_GFX &display)
  {
    display.fillScreen(0);
    display.drawRect(0, 0, 32, 32, 0x2459);
  }

  static void showWifiPortal(Adafruit_GFX &display)
  {
    display.fillScreen(0);
    display.drawRect(0, 0, 32, 32, 0xFA28);
  }

  static void forceRestart()
  {
    delay(400);
    ESP.restart();
  }
};
