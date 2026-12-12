#pragma once

#include <Arduino.h>
#include <ESPmDNS.h>
#include <WiFi.h>
#include <WiFiManager.h>
#include "DeviceConfig.h"
#include "DeviceStatus.h"
#include "DeviceWebServer.h"

class WiFiProvisioner
{
public:
  static constexpr unsigned long kStationTimeoutMs = 15000UL;
  static constexpr unsigned long kPortalTimeoutMs = 180000UL;

  void begin(Adafruit_GFX &display)
  {
    display_ = &display;
    WiFi.mode(WIFI_STA);
    WiFi.disconnect();

    auto &cfg = DeviceConfig::instance();
    cfg.load();
    startedAt_ = millis();

    if (!cfg.wifiSsid.isEmpty()) {
      state_ = State::Connecting;
      DeviceStatus::showWifiConnecting(*display_);
      Serial.printf("[WiFi] Connecting to %s\n", cfg.wifiSsid.c_str());
      WiFi.begin(cfg.wifiSsid.c_str(), cfg.wifiPwd.c_str());
    } else {
      startPortal();
    }
  }

  bool update()
  {
    if (state_ == State::Connected) {
      return false;
    }

    if (WiFi.status() == WL_CONNECTED) {
      onConnected();
      return true;
    }

    const unsigned long now = millis();
    if (state_ == State::Connecting && now - startedAt_ >= kStationTimeoutMs) {
      Serial.println("[WiFi] Saved credentials timed out, starting AP setup portal");
      WiFi.disconnect();
      startPortal();
      return false;
    }

    if (state_ == State::Portal) {
      if (wm_.getConfigPortalActive()) {
        wm_.process();
      }
      if (now - startedAt_ >= kPortalTimeoutMs) {
        Serial.println("[WiFi] AP portal timed out, restarting");
        DeviceStatus::forceRestart();
      }
    }

    return false;
  }

  bool isConnected() const
  {
    return WiFi.status() == WL_CONNECTED;
  }

  bool connectedOnce() const
  {
    return connectedOnce_;
  }

private:
  enum class State {
    Connecting,
    Portal,
    Connected,
  };

  void startPortal()
  {
    state_ = State::Portal;
    startedAt_ = millis();
    if (display_) {
      DeviceStatus::showWifiPortal(*display_);
    }
    wm_.setConfigPortalBlocking(false);
    wm_.setConfigPortalTimeout(0);
    wm_.startConfigPortal("Codex-Display-WiFi");
    Serial.println("[WiFi] AP 'Codex-Display-WiFi' started");
  }

  void onConnected()
  {
    auto &cfg = DeviceConfig::instance();
    cfg.load();
    const String ssid = WiFi.SSID();
    const String pwd = WiFi.psk();
    if (!ssid.isEmpty() && (cfg.wifiSsid != ssid || cfg.wifiPwd != pwd)) {
      cfg.wifiSsid = ssid;
      cfg.wifiPwd = pwd;
      cfg.save();
    }

    if (wm_.getConfigPortalActive()) {
      wm_.stopConfigPortal();
    }

    state_ = State::Connected;
    connectedOnce_ = true;

    DeviceWebServer::instance().begin();
    if (MDNS.begin("clockwise")) {
      MDNS.addService("http", "tcp", 80);
    }

    Serial.printf("[WiFi] Connected to %s, IP %s\n",
                  ssid.c_str(), WiFi.localIP().toString().c_str());
  }

  Adafruit_GFX *display_ = nullptr;
  WiFiManager wm_;
  State state_ = State::Connecting;
  unsigned long startedAt_ = 0;
  bool connectedOnce_ = false;
};
