#pragma once

#include <Arduino.h>
#include <Preferences.h>

struct DeviceConfig
{
  static constexpr const char *kNamespace = "clockwise";
  static constexpr uint8_t kThemeCount = 15;
  static constexpr uint8_t kModeCount = 2;  // 0 = Auto (Quota / Clock+DHT22), 1 = Clock+DHT22

  static constexpr const char *kSwapBlueGreen = "swapBlueGreen";
  static constexpr const char *kSwapBlueRed = "swapBlueRed";
  static constexpr const char *kDisplayBright = "displayBright";
  static constexpr const char *kAutoBrightMin = "autoBrightMin";
  static constexpr const char *kAutoBrightMax = "autoBrightMax";
  static constexpr const char *kLdrPin = "ldrPin";
  static constexpr const char *kDhtPin = "dhtPin";
  static constexpr const char *kWifiSsid = "wifiSsid";
  static constexpr const char *kWifiPassword = "wifiPwd";
  static constexpr const char *kDisplayRotation = "displayRotation";
  static constexpr const char *kDriver = "driver";
  static constexpr const char *kI2cSpeed = "i2cSpeed";
  static constexpr const char *kEPin = "E_pin";
  static constexpr const char *kCodexTheme = "codexTheme";
  static constexpr const char *kDisplayMode = "displayMode";
  static constexpr const char *kNtpServer = "ntpServer";
  static constexpr const char *kManualPosix = "manualPosix";
  static constexpr const char *kNightBright = "nightBright";
  static constexpr const char *kNightStart = "nightStart";
  static constexpr const char *kNightEnd = "nightEnd";

  Preferences preferences;

  bool swapBlueGreen = false;
  bool swapBlueRed = false;
  uint8_t displayBright = 32;
  uint16_t autoBrightMin = 0;
  uint16_t autoBrightMax = 0;
  uint8_t ldrPin = 1;
  uint8_t dhtPin = 21;
  String wifiSsid;
  String wifiPwd;
  uint8_t displayRotation = 0;
  uint8_t driver = 0;
  uint32_t i2cSpeed = 8000000;
  uint8_t ePin = 18;
  uint8_t codexTheme = 0;
  uint8_t displayMode = 0;
  String ntpServer = "ntp.aliyun.com";
  String posixTz = "CST-8";
  uint8_t nightBright = 10;
  uint8_t nightStartHour = 0;
  uint8_t nightEndHour = 8;

  DeviceConfig()
  {
    preferences.begin(kNamespace, false);
  }

  static DeviceConfig &instance()
  {
    static DeviceConfig cfg;
    return cfg;
  }

  void save()
  {
    preferences.putBool(kSwapBlueGreen, swapBlueGreen);
    preferences.putBool(kSwapBlueRed, swapBlueRed);
    preferences.putUInt(kDisplayBright, displayBright);
    preferences.putUInt(kAutoBrightMin, autoBrightMin);
    preferences.putUInt(kAutoBrightMax, autoBrightMax);
    preferences.putUInt(kLdrPin, ldrPin);
    preferences.putUInt(kDhtPin, dhtPin);
    preferences.putString(kWifiSsid, wifiSsid);
    preferences.putString(kWifiPassword, wifiPwd);
    preferences.putUInt(kDisplayRotation, displayRotation);
    preferences.putUInt(kDriver, driver);
    preferences.putUInt(kI2cSpeed, i2cSpeed);
    preferences.putUInt(kEPin, ePin);
    preferences.putUChar(kCodexTheme, codexTheme);
    preferences.putUChar(kDisplayMode, displayMode);
    preferences.putString(kNtpServer, ntpServer);
    preferences.putString(kManualPosix, posixTz);
    preferences.putUChar(kNightBright, nightBright);
    preferences.putUChar(kNightStart, nightStartHour);
    preferences.putUChar(kNightEnd, nightEndHour);
  }

  void load()
  {
    swapBlueGreen = preferences.getBool(kSwapBlueGreen, false);
    swapBlueRed = preferences.getBool(kSwapBlueRed, false);
    displayBright = static_cast<uint8_t>(preferences.getUInt(kDisplayBright, 32));
    autoBrightMin = static_cast<uint16_t>(preferences.getUInt(kAutoBrightMin, 0));
    autoBrightMax = static_cast<uint16_t>(preferences.getUInt(kAutoBrightMax, 0));
#if defined(CONFIG_IDF_TARGET_ESP32S3)
    ldrPin = static_cast<uint8_t>(preferences.getUInt(kLdrPin, 1));
    dhtPin = static_cast<uint8_t>(preferences.getUInt(kDhtPin, 21));
#else
    ldrPin = static_cast<uint8_t>(preferences.getUInt(kLdrPin, 35));
    dhtPin = static_cast<uint8_t>(preferences.getUInt(kDhtPin, 21));
#endif
    wifiSsid = preferences.getString(kWifiSsid, "");
    wifiPwd = preferences.getString(kWifiPassword, "");
    displayRotation = static_cast<uint8_t>(preferences.getUInt(kDisplayRotation, 0));
    driver = static_cast<uint8_t>(preferences.getUInt(kDriver, 0));
    i2cSpeed = preferences.getUInt(kI2cSpeed, 8000000U);
    ePin = static_cast<uint8_t>(preferences.getUInt(kEPin, 18));
    const uint8_t savedTheme = preferences.getUChar(kCodexTheme, 0);
    codexTheme = savedTheme < kThemeCount ? savedTheme : 0;
    const uint8_t savedMode = preferences.getUChar(kDisplayMode, 0);
    displayMode = savedMode < kModeCount ? savedMode : 0;
    ntpServer = preferences.getString(kNtpServer, "ntp.aliyun.com");
    if (ntpServer.isEmpty()) {
      ntpServer = "ntp.aliyun.com";
    }
    posixTz = preferences.getString(kManualPosix, "CST-8");
    if (posixTz.isEmpty()) {
      posixTz = "CST-8";
    }
    nightBright = preferences.getUChar(kNightBright, 10);
    const uint8_t savedStart = preferences.getUChar(kNightStart, 0);
    const uint8_t savedEnd = preferences.getUChar(kNightEnd, 8);
    nightStartHour = savedStart < 24 ? savedStart : 0;
    nightEndHour = savedEnd < 24 ? savedEnd : 8;
  }
};
