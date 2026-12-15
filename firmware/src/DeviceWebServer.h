#pragma once

#include <Arduino.h>
#include <WiFi.h>
#include "DeviceConfig.h"
#include "DeviceStatus.h"
#include "Dht22Sensor.h"

#ifndef CODEX_FW_VERSION
#define CODEX_FW_VERSION "1.0.0"
#endif

#ifndef CODEX_FW_NAME
#define CODEX_FW_NAME "codex-quota-display"
#endif

static const char kWebPageHtml[] PROGMEM = R"HTML(<!doctype html>
<html lang="zh-CN"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Codex 点阵屏设置</title>
<style>
body{margin:0;padding:24px;background:#0f1722;color:#eef4fa;font:14px/1.5 system-ui,-apple-system,sans-serif}
.wrap{max-width:440px;margin:0 auto;background:#172130;border:1px solid #2a394e;border-radius:12px;padding:20px}
h1{margin:0 0 16px;font-size:18px}
label{display:block;margin:12px 0 4px;color:#9eb0c6;font-size:12px}
select,input,button{width:100%;box-sizing:border-box;padding:8px 10px;border-radius:8px;border:1px solid #30425a;background:#0f1722;color:#eef4fa;font:inherit}
button{margin-top:12px;background:#22c55e;border:none;color:#06210f;font-weight:600;cursor:pointer}
button.sec{background:#253347;color:#dbe7f5}
#msg{margin-top:12px;font-size:12px;color:#9eb0c6;min-height:18px}
</style></head><body><div class="wrap">
<h1>Codex &amp; Gemini 额度点阵屏</h1>
<div id="env" style="margin:-8px 0 12px;font-size:13px;color:#7dd3fc"></div>
<label>显示模式（立即生效）</label>
<select id="mode">
  <option value="0">自动（额度 / 关机切时钟）</option>
  <option value="1">常驻时钟（含温湿度）</option>
</select>
<label>背景主题（立即生效）</label>
<select id="theme">
  <option value="0">0 · 像素跳台</option>
  <option value="1">1 · 月下山脊</option>
  <option value="2">2 · 海底巡游</option>
  <option value="3">3 · 落日公路</option>
  <option value="4">4 · 森林萤火</option>
  <option value="5">5 · 霓虹赛博</option>
  <option value="6">6 · 樱花神社</option>
  <option value="7">7 · 极光雪夜</option>
  <option value="8">8 · 星际飞船</option>
  <option value="9">9 · 冬日壁炉</option>
  <option value="10">10 · 雨夜灯塔</option>
  <option value="11">11 · 沙漠绿洲</option>
  <option value="12">12 · 竹林灯影</option>
  <option value="13">13 · 熔岩火山</option>
  <option value="14">14 · 蒸汽列车</option>
</select>
<label>亮度 (0 - 255，需重启生效)</label>
<input id="bright" type="number" min="0" max="255">
<label>屏幕旋转（需重启生效）</label>
<select id="rot"><option value="0">0°</option><option value="1">90°</option><option value="2">180°</option><option value="3">270°</option></select>
<button onclick="saveDisplay()">保存亮度和方向并重启</button>
<button class="sec" onclick="post('/restart','正在重启…')">仅重启设备</button>
<div id="msg"></div>
</div><script>
const $=id=>document.getElementById(id),msg=t=>$('msg').textContent=t;
async function post(url,m){const r=await fetch(url,{method:'POST'});msg(r.ok?m:'操作失败 ('+r.status+')');}
async function load(){
  const r=await fetch('/get');
  $('mode').value=r.headers.get('X-displayMode')||'0';
  $('theme').value=r.headers.get('X-codexTheme')||'0';
  $('bright').value=r.headers.get('X-displayBright')||'32';
  $('rot').value=r.headers.get('X-displayRotation')||'0';
  const t=r.headers.get('X-dhtTemp'),h=r.headers.get('X-dhtHumidity');
  $('env').textContent=(t&&t!=='--')?('DHT22: '+t+' °C  ·  '+h+'% RH'):'DHT22 未检测到（GPIO 21）';
}
$('mode').onchange=()=>post('/set?displayMode='+$('mode').value,'已切换显示模式');
$('theme').onchange=()=>post('/set?codexTheme='+$('theme').value,'已切换背景主题');
async function saveDisplay(){
  await fetch('/set?displayBright='+$('bright').value,{method:'POST'});
  await fetch('/set?displayRotation='+$('rot').value,{method:'POST'});
  await post('/restart','已保存并正在重启设备…');
}
load();
</script></body></html>)HTML";

class DeviceWebServer
{
public:
  static DeviceWebServer &instance()
  {
    static DeviceWebServer server;
    return server;
  }

  void begin()
  {
    server_.begin();
  }

  void stop()
  {
    server_.stop();
  }

  void handle()
  {
    if (pendingRestart_) {
      DeviceStatus::forceRestart();
    }

    WiFiClient client = server_.available();
    if (!client) {
      return;
    }

    String requestLine;
    const unsigned long deadline = millis() + 1000UL;
    while (client.connected() && millis() < deadline) {
      if (!client.available()) {
        delay(1);
        continue;
      }
      const char c = static_cast<char>(client.read());
      if (c == '\r') {
        continue;
      }
      if (c == '\n') {
        break;
      }
      if (requestLine.length() < 256) {
        requestLine += c;
      }
    }

    if (requestLine.length() > 0) {
      const int sp1 = requestLine.indexOf(' ');
      const int sp2 = sp1 >= 0 ? requestLine.indexOf(' ', sp1 + 1) : -1;
      if (sp1 > 0 && sp2 > sp1) {
        const String method = requestLine.substring(0, sp1);
        String path = requestLine.substring(sp1 + 1, sp2);
        String key;
        String value;
        const int q = path.indexOf('?');
        if (q >= 0) {
          const int eq = path.indexOf('=', q + 1);
          if (eq > q) {
            key = path.substring(q + 1, eq);
            value = path.substring(eq + 1);
          }
          path = path.substring(0, q);
        }
        processRequest(client, method, path, key, value);
      }
    }

    delay(1);
    client.stop();
  }

private:
  void processRequest(WiFiClient &client, const String &method, const String &path,
                      const String &key, const String &value)
  {
    if (method == "GET" && path == "/") {
      client.println("HTTP/1.0 200 OK");
      client.println("Content-Type: text/html; charset=utf-8");
      client.println();
      client.println(FPSTR(kWebPageHtml));
      return;
    }

    if (method == "GET" && path == "/get") {
      sendSettings(client);
      return;
    }

    if (method == "GET" && path == "/read" && key == "pin") {
      client.println("HTTP/1.0 204 No Content");
      client.printf("X-pin: %d\r\n", analogRead(value.toInt()));
      client.println();
      return;
    }

    if (method == "POST" && path == "/restart") {
      client.println("HTTP/1.0 204 No Content");
      client.println();
      pendingRestart_ = true;
      return;
    }

    if (method == "POST" && path == "/set") {
      auto &cfg = DeviceConfig::instance();
      cfg.load();

      if (key == DeviceConfig::kDisplayBright) {
        cfg.displayBright = static_cast<uint8_t>(constrain(value.toInt(), 0, 255));
      } else if (key == DeviceConfig::kWifiSsid) {
        cfg.wifiSsid = value;
      } else if (key == DeviceConfig::kWifiPassword) {
        cfg.wifiPwd = value;
      } else if (key == "autoBright" && value.length() >= 9) {
        cfg.autoBrightMin = static_cast<uint16_t>(value.substring(0, 4).toInt());
        cfg.autoBrightMax = static_cast<uint16_t>(value.substring(5, 9).toInt());
      } else if (key == DeviceConfig::kSwapBlueGreen) {
        cfg.swapBlueGreen = (value == "1");
      } else if (key == DeviceConfig::kSwapBlueRed) {
        cfg.swapBlueRed = (value == "1");
      } else if (key == DeviceConfig::kLdrPin) {
        cfg.ldrPin = static_cast<uint8_t>(value.toInt());
      } else if (key == DeviceConfig::kDhtPin) {
        cfg.dhtPin = static_cast<uint8_t>(value.toInt());
      } else if (key == DeviceConfig::kDisplayRotation) {
        cfg.displayRotation = static_cast<uint8_t>(value.toInt() & 3);
      } else if (key == DeviceConfig::kCodexTheme) {
        const char *input = value.c_str();
        char *end = nullptr;
        const long theme = strtol(input, &end, 10);
        if (end == input || *end != '\0' || theme < 0 || theme >= DeviceConfig::kThemeCount) {
          client.println("HTTP/1.0 400 Bad Request");
          client.println();
          return;
        }
        cfg.codexTheme = static_cast<uint8_t>(theme);
      } else if (key == DeviceConfig::kDisplayMode) {
        const char *input = value.c_str();
        char *end = nullptr;
        const long mode = strtol(input, &end, 10);
        if (end == input || *end != '\0' || mode < 0 || mode >= DeviceConfig::kModeCount) {
          client.println("HTTP/1.0 400 Bad Request");
          client.println();
          return;
        }
        cfg.displayMode = static_cast<uint8_t>(mode);
      } else if (key == DeviceConfig::kDriver) {
        cfg.driver = static_cast<uint8_t>(value.toInt());
      } else if (key == DeviceConfig::kI2cSpeed) {
        cfg.i2cSpeed = static_cast<uint32_t>(value.toInt());
      } else if (key == DeviceConfig::kEPin) {
        cfg.ePin = static_cast<uint8_t>(value.toInt());
      } else if (key == DeviceConfig::kNtpServer) {
        cfg.ntpServer = value;
      } else if (key == DeviceConfig::kManualPosix) {
        cfg.posixTz = value;
      } else if (key == DeviceConfig::kNightBright) {
        cfg.nightBright = static_cast<uint8_t>(constrain(value.toInt(), 0, 255));
      } else if (key == DeviceConfig::kNightStart) {
        cfg.nightStartHour = static_cast<uint8_t>(constrain(value.toInt(), 0, 23));
      } else if (key == DeviceConfig::kNightEnd) {
        cfg.nightEndHour = static_cast<uint8_t>(constrain(value.toInt(), 0, 23));
      }

      cfg.save();
      client.println("HTTP/1.0 204 No Content");
      client.println();
      return;
    }

    client.println("HTTP/1.0 404 Not Found");
    client.println();
  }

  void sendSettings(WiFiClient &client)
  {
    auto &cfg = DeviceConfig::instance();
    cfg.load();

    client.println("HTTP/1.0 204 No Content");
    client.printf("X-%s: %u\r\n", DeviceConfig::kDisplayBright, static_cast<unsigned>(cfg.displayBright));
    client.printf("X-%s: %u\r\n", DeviceConfig::kAutoBrightMin, static_cast<unsigned>(cfg.autoBrightMin));
    client.printf("X-%s: %u\r\n", DeviceConfig::kAutoBrightMax, static_cast<unsigned>(cfg.autoBrightMax));
    client.printf("X-%s: %d\r\n", DeviceConfig::kSwapBlueGreen, cfg.swapBlueGreen ? 1 : 0);
    client.printf("X-%s: %d\r\n", DeviceConfig::kSwapBlueRed, cfg.swapBlueRed ? 1 : 0);
    client.printf("X-%s: %u\r\n", DeviceConfig::kLdrPin, static_cast<unsigned>(cfg.ldrPin));
    client.printf("X-%s: %u\r\n", DeviceConfig::kDhtPin, static_cast<unsigned>(cfg.dhtPin));
    const auto &dht = Dht22Sensor::instance();
    if (dht.valid()) {
      client.printf("X-dhtTemp: %.1f\r\n", dht.tempTenths() / 10.0f);
      client.printf("X-dhtHumidity: %.1f\r\n", dht.humiTenths() / 10.0f);
    } else {
      client.println("X-dhtTemp: --");
      client.println("X-dhtHumidity: --");
    }
    client.printf("X-%s: %s\r\n", DeviceConfig::kWifiSsid, cfg.wifiSsid.c_str());
    client.printf("X-%s: %u\r\n", DeviceConfig::kDisplayRotation, static_cast<unsigned>(cfg.displayRotation));
    client.printf("X-%s: %u\r\n", DeviceConfig::kDriver, static_cast<unsigned>(cfg.driver));
    client.printf("X-%s: %lu\r\n", DeviceConfig::kI2cSpeed, static_cast<unsigned long>(cfg.i2cSpeed));
    client.printf("X-%s: %u\r\n", DeviceConfig::kEPin, static_cast<unsigned>(cfg.ePin));
    client.printf("X-%s: %u\r\n", DeviceConfig::kCodexTheme, static_cast<unsigned>(cfg.codexTheme));
    client.printf("X-%s: %u\r\n", DeviceConfig::kDisplayMode, static_cast<unsigned>(cfg.displayMode));
    client.printf("X-%s: %s\r\n", DeviceConfig::kNtpServer, cfg.ntpServer.c_str());
    client.printf("X-%s: %s\r\n", DeviceConfig::kManualPosix, cfg.posixTz.c_str());
    client.printf("X-%s: %u\r\n", DeviceConfig::kNightBright, static_cast<unsigned>(cfg.nightBright));
    client.printf("X-%s: %u\r\n", DeviceConfig::kNightStart, static_cast<unsigned>(cfg.nightStartHour));
    client.printf("X-%s: %u\r\n", DeviceConfig::kNightEnd, static_cast<unsigned>(cfg.nightEndHour));
    client.printf("X-CW_FW_VERSION: %s\r\n", CODEX_FW_VERSION);
    client.printf("X-CW_FW_NAME: %s\r\n", CODEX_FW_NAME);
    client.println();
  }

  WiFiServer server_{80};
  bool pendingRestart_ = false;
};
