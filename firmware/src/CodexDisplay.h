#pragma once

#include <Adafruit_GFX.h>
#include <WiFiUdp.h>
#include <time.h>
#include "CodexBackground.h"
#include "Dht22Sensor.h"

class CodexDisplay
{
public:
  explicit CodexDisplay(Adafruit_GFX &display) : display_(display) {}

  void begin()
  {
    hasShown_ = false;
    frameTick_ = 0;
    lastFrameAt_ = millis();
    standbyThemeOffset_ = 0;
    standbyRotateAt_ = lastFrameAt_;
    lastConfigTheme_ = DeviceConfig::instance().codexTheme;
    startReceiver(lastFrameAt_);
    renderFrame();
  }

  void update()
  {
    const unsigned long now = millis();
    bool needsRender = false;

    if (!listening_ && now - lastListenAttempt_ >= 5000UL) {
      startReceiver(now);
    }
    if (listening_) {
      needsRender |= receive(now);
    }
    if (fresh_ && now - receivedAt_ >= staleAfterMs) {
      fresh_ = false;
      standbyThemeOffset_ = 0;
      standbyRotateAt_ = now;
      Serial.println("[Quota] PC offline timeout -> switching to standby clock");
      needsRender = true;
    }

    const uint8_t configTheme = DeviceConfig::instance().codexTheme;
    if (lastConfigTheme_ != configTheme) {
      lastConfigTheme_ = configTheme;
      standbyThemeOffset_ = 0;
      standbyRotateAt_ = now;
      needsRender = true;
    }

    // While PC is shut down (!fresh_), auto-rotate background every 30 minutes.
    if (!fresh_ && now - standbyRotateAt_ >= standbyRotateMs) {
      standbyRotateAt_ = now;
      standbyThemeOffset_ = static_cast<uint8_t>((standbyThemeOffset_ + 1U) % DeviceConfig::kThemeCount);
      needsRender = true;
    }

    if (shownTheme_ != activeTheme() ||
        shownMode_ != DeviceConfig::instance().displayMode) {
      needsRender = true;
    }
    if (now - lastFrameAt_ >= frameIntervalMs) {
      lastFrameAt_ = now;
      ++frameTick_;
      stepAnimations();
      needsRender = true;
    }
    if (needsRender) {
      renderFrame();
    }
  }

private:
  static constexpr uint16_t udpPort = 42190;
  static constexpr unsigned long staleAfterMs = 180000UL;
  static constexpr unsigned long standbyRotateMs = 30UL * 60UL * 1000UL;
  static constexpr unsigned long frameIntervalMs = 80UL;
  static constexpr uint8_t unavailable = 255;
  static constexpr time_t kMinValidEpoch = 1700000000;

  enum Provider : size_t {
    kCodex = 0,
    kGemini = 1,
  };

  struct Window {
    uint16_t minutes = 0;
    uint8_t remaining = unavailable;
  };

  struct BarColors {
    uint16_t start;
    uint16_t end;
  };

  void startReceiver(unsigned long now)
  {
    lastListenAttempt_ = now;
    listening_ = udp_.begin(udpPort) != 0;
    if (listening_) {
      Serial.printf("[Quota] listening for LAN updates on UDP %u\n", static_cast<unsigned>(udpPort));
    }
  }

  static bool decodeWindows(const uint8_t *src, Window *dst, size_t count)
  {
    for (size_t i = 0; i < count; ++i) {
      const uint8_t *data = src + i * 3;
      dst[i].minutes = (static_cast<uint16_t>(data[0]) << 8) | data[1];
      dst[i].remaining = data[2];
      if (dst[i].remaining > 100 && dst[i].remaining != unavailable) {
        return false;
      }
    }
    return true;
  }

  void sendAck(const char *ack)
  {
    if (udp_.beginPacket(udp_.remoteIP(), udp_.remotePort())) {
      udp_.write(reinterpret_cast<const uint8_t *>(ack), 4);
      udp_.endPacket();
    }
  }

  bool receive(unsigned long now)
  {
    // CQ0 (3B):  PC shutting down / standby -> ACK "CQ0+" and switch to clock immediately
    // CQ1 (9B):  Codex [primary, secondary] -> ACK "CQ1+"
    // CQ2 (15B): Codex [primary, secondary] + Gemini [primary, secondary] -> ACK "CQ2+"
    uint8_t packet[15];
    const int size = udp_.parsePacket();
    if (size == 0) {
      return false;
    }
    if (size != 3 && size != 9 && size != 15) {
      udp_.flush();
      return false;
    }
    if (udp_.read(packet, size) != size) {
      return false;
    }

    if (size == 3 && memcmp(packet, "CQ0", 3) == 0) {
      const bool wasFresh = fresh_;
      fresh_ = false;
      standbyThemeOffset_ = 0;
      standbyRotateAt_ = now;
      sendAck("CQ0+");
      if (wasFresh) {
        Serial.println("[Quota] PC standby received -> switching to clock");
      }
      return wasFresh;
    }

    const bool isV2 = (size == 15 && memcmp(packet, "CQ2", 3) == 0);
    const bool isV1 = (size == 9 && memcmp(packet, "CQ1", 3) == 0);
    if (!isV2 && !isV1) {
      return false;
    }

    Window incoming[2][2];
    if (!decodeWindows(packet + 3, incoming[kCodex], 2)) {
      return false;
    }
    if (isV2) {
      if (!decodeWindows(packet + 9, incoming[kGemini], 2)) {
        return false;
      }
    } else {
      incoming[kGemini][0] = {};
      incoming[kGemini][1] = {};
    }

    bool changed = !fresh_;
    for (size_t p = 0; p < 2; ++p) {
      for (size_t w = 0; w < 2; ++w) {
        changed |= incoming[p][w].remaining != windows_[p][w].remaining ||
                   incoming[p][w].minutes != windows_[p][w].minutes;
      }
    }

    const bool wasFresh = fresh_;
    for (size_t p = 0; p < 2; ++p) {
      for (size_t w = 0; w < 2; ++w) {
        windows_[p][w] = incoming[p][w];
        if (!wasFresh || !barInitialized_[p][w]) {
          displayedPct_[p][w] = windows_[p][w].remaining == unavailable ? 0 : windows_[p][w].remaining;
          barInitialized_[p][w] = windows_[p][w].remaining != unavailable;
        }
      }
    }

    receivedAt_ = now;
    fresh_ = true;
    standbyThemeOffset_ = 0;

    if (changed) {
      Serial.printf("[Quota] Codex(%u/%u) Gemini(%u/%u)\n",
                    static_cast<unsigned>(windows_[kCodex][0].remaining),
                    static_cast<unsigned>(windows_[kCodex][1].remaining),
                    static_cast<unsigned>(windows_[kGemini][0].remaining),
                    static_cast<unsigned>(windows_[kGemini][1].remaining));
    }

    sendAck(isV2 ? "CQ2+" : "CQ1+");
    return changed;
  }

  void stepAnimations()
  {
    for (size_t p = 0; p < 2; ++p) {
      for (size_t w = 0; w < 2; ++w) {
        if (!fresh_ || windows_[p][w].remaining == unavailable) {
          barInitialized_[p][w] = false;
          continue;
        }
        const uint8_t target = windows_[p][w].remaining;
        if (displayedPct_[p][w] < target) {
          const uint8_t delta = static_cast<uint8_t>(target - displayedPct_[p][w]);
          displayedPct_[p][w] = static_cast<uint8_t>(displayedPct_[p][w] + (delta > 4 ? 4 : 1));
        } else if (displayedPct_[p][w] > target) {
          const uint8_t delta = static_cast<uint8_t>(displayedPct_[p][w] - target);
          displayedPct_[p][w] = static_cast<uint8_t>(displayedPct_[p][w] - (delta > 4 ? 4 : 1));
        }
      }
    }
  }

  static BarColors primaryBarColors(Provider provider, uint8_t remaining)
  {
    using codex_gfx::rgb565;
    if (remaining <= 15) {
      return {rgb565(228, 36, 56), rgb565(255, 98, 110)};
    }
    if (remaining <= 35) {
      return {rgb565(240, 126, 24), rgb565(255, 214, 72)};
    }
    if (provider == kGemini) {
      return {rgb565(62, 142, 255), rgb565(136, 216, 255)};
    }
    return {rgb565(18, 198, 130), rgb565(96, 255, 178)};
  }

  static BarColors secondaryBarColors(Provider provider, uint8_t remaining)
  {
    using codex_gfx::rgb565;
    if (remaining <= 15) {
      return {rgb565(168, 24, 44), rgb565(220, 62, 78)};
    }
    if (remaining <= 35) {
      return {rgb565(186, 92, 18), rgb565(228, 162, 42)};
    }
    if (provider == kGemini) {
      return {rgb565(116, 70, 220), rgb565(194, 132, 255)};
    }
    return {rgb565(16, 126, 148), rgb565(64, 212, 224)};
  }

  static uint16_t pillColorFor(Provider provider, uint8_t remaining)
  {
    using codex_gfx::rgb565;
    if (remaining == unavailable) {
      return rgb565(74, 88, 108);
    }
    if (remaining <= 15) {
      return rgb565(255, 76, 88);
    }
    if (remaining <= 35) {
      return rgb565(255, 186, 52);
    }
    return provider == kGemini ? rgb565(108, 176, 255) : rgb565(56, 236, 158);
  }

  static int16_t digitWidth(uint8_t digit)
  {
    return digit == 1 ? 3 : 4;
  }

  void drawDigit5x9(int16_t x, int16_t y, uint8_t digit, uint16_t color)
  {
    static constexpr uint8_t kClockGlyphs[10][9] = {
      {0x0E, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x11, 0x0E},  // 0
      {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x04, 0x04, 0x1F},  // 1
      {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x10, 0x10, 0x1F},  // 2
      {0x0E, 0x11, 0x01, 0x01, 0x06, 0x01, 0x01, 0x11, 0x0E},  // 3
      {0x11, 0x11, 0x11, 0x11, 0x1F, 0x01, 0x01, 0x01, 0x01},  // 4
      {0x1F, 0x10, 0x10, 0x1E, 0x01, 0x01, 0x01, 0x11, 0x0E},  // 5
      {0x0E, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x11, 0x11, 0x0E},  // 6
      {0x1F, 0x01, 0x02, 0x02, 0x04, 0x04, 0x08, 0x08, 0x08},  // 7
      {0x0E, 0x11, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x11, 0x0E},  // 8
      {0x0E, 0x11, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x11, 0x0E},  // 9
    };
    if (digit > 9) {
      return;
    }
    for (int16_t row = 0; row < 9; ++row) {
      const uint8_t bits = kClockGlyphs[digit][row];
      for (int16_t col = 0; col < 5; ++col) {
        if (bits & (16 >> col)) {
          codex_gfx::blendPixel(frame_, x + col + 1, y + row + 1, 0x0000, 155);
        }
      }
    }
    for (int16_t row = 0; row < 9; ++row) {
      const uint8_t bits = kClockGlyphs[digit][row];
      for (int16_t col = 0; col < 5; ++col) {
        if (bits & (16 >> col)) {
          codex_gfx::putPixel(frame_, x + col, y + row, color);
        }
      }
    }
  }

  void drawDigit4x7(int16_t x, int16_t y, uint8_t digit, uint16_t color)
  {
    static constexpr uint8_t kGlyphs[10][7] = {
      {0x6, 0x9, 0x9, 0x9, 0x9, 0x9, 0x6},  // 0
      {0x2, 0x6, 0x2, 0x2, 0x2, 0x2, 0x7},  // 1 (3px wide)
      {0xE, 0x1, 0x1, 0x6, 0x8, 0x8, 0xF},  // 2
      {0xE, 0x1, 0x1, 0x6, 0x1, 0x1, 0xE},  // 3
      {0x9, 0x9, 0x9, 0xF, 0x1, 0x1, 0x1},  // 4
      {0xF, 0x8, 0x8, 0xE, 0x1, 0x1, 0xE},  // 5
      {0x6, 0x8, 0x8, 0xE, 0x9, 0x9, 0x6},  // 6
      {0xF, 0x1, 0x2, 0x2, 0x4, 0x4, 0x4},  // 7
      {0x6, 0x9, 0x9, 0x6, 0x9, 0x9, 0x6},  // 8
      {0x6, 0x9, 0x9, 0x7, 0x1, 0x1, 0x6},  // 9
    };
    const int16_t w = digitWidth(digit);
    const uint8_t msb = static_cast<uint8_t>(1U << (w - 1));
    for (int16_t row = 0; row < 7; ++row) {
      const uint8_t bits = kGlyphs[digit][row];
      for (int16_t col = 0; col < w; ++col) {
        if (bits & (msb >> col)) {
          codex_gfx::blendPixel(frame_, x + col + 1, y + row + 1, 0x0000, 150);
        }
      }
    }
    for (int16_t row = 0; row < 7; ++row) {
      const uint8_t bits = kGlyphs[digit][row];
      for (int16_t col = 0; col < w; ++col) {
        if (bits & (msb >> col)) {
          codex_gfx::putPixel(frame_, x + col, y + row, color);
        }
      }
    }
  }

  void drawGlyph3x5(int16_t x, int16_t y, char ch, uint16_t color)
  {
    static constexpr uint8_t kDigits[10][5] = {
      {0x7, 0x5, 0x5, 0x5, 0x7},  // 0
      {0x2, 0x6, 0x2, 0x2, 0x7},  // 1
      {0x7, 0x1, 0x7, 0x4, 0x7},  // 2
      {0x7, 0x1, 0x7, 0x1, 0x7},  // 3
      {0x5, 0x5, 0x7, 0x1, 0x1},  // 4
      {0x7, 0x4, 0x7, 0x1, 0x7},  // 5
      {0x7, 0x4, 0x7, 0x5, 0x7},  // 6
      {0x7, 0x1, 0x2, 0x2, 0x2},  // 7
      {0x7, 0x5, 0x7, 0x5, 0x7},  // 8
      {0x7, 0x5, 0x7, 0x1, 0x7},  // 9
    };
    static constexpr uint8_t kGlyphC[5] = {0x7, 0x4, 0x4, 0x4, 0x7};
    static constexpr uint8_t kGlyphX[5] = {0x5, 0x5, 0x2, 0x5, 0x5};
    static constexpr uint8_t kGlyphPct[5] = {0x5, 0x1, 0x2, 0x4, 0x5};
    static constexpr uint8_t kGlyphDash[5] = {0x0, 0x0, 0x7, 0x0, 0x0};

    const uint8_t *glyph = nullptr;
    if (ch >= '0' && ch <= '9') {
      glyph = kDigits[ch - '0'];
    } else {
      switch (ch) {
        case 'C': glyph = kGlyphC; break;
        case 'X': glyph = kGlyphX; break;
        case '%': glyph = kGlyphPct; break;
        case '-': glyph = kGlyphDash; break;
        default: return;
      }
    }

    for (int16_t row = 0; row < 5; ++row) {
      for (int16_t col = 0; col < 3; ++col) {
        if (glyph[row] & (4 >> col)) {
          codex_gfx::blendPixel(frame_, x + col + 1, y + row + 1, 0x0000, 140);
        }
      }
    }
    for (int16_t row = 0; row < 5; ++row) {
      for (int16_t col = 0; col < 3; ++col) {
        if (glyph[row] & (4 >> col)) {
          codex_gfx::putPixel(frame_, x + col, y + row, color);
        }
      }
    }
  }

  void drawGlyphG4x5(int16_t x, int16_t y, uint16_t color)
  {
    static constexpr uint8_t kGlyphG[5] = {0x7, 0x8, 0xB, 0x9, 0x7};
    for (int16_t row = 0; row < 5; ++row) {
      for (int16_t col = 0; col < 4; ++col) {
        if (kGlyphG[row] & (8 >> col)) {
          codex_gfx::blendPixel(frame_, x + col + 1, y + row + 1, 0x0000, 140);
        }
      }
    }
    for (int16_t row = 0; row < 5; ++row) {
      for (int16_t col = 0; col < 4; ++col) {
        if (kGlyphG[row] & (8 >> col)) {
          codex_gfx::putPixel(frame_, x + col, y + row, color);
        }
      }
    }
  }

  void drawGeminiSparkle(int16_t x, int16_t y, bool active)
  {
    using codex_gfx::blend565;
    using codex_gfx::blendPixel;
    using codex_gfx::putPixel;
    using codex_gfx::rgb565;

    const uint8_t pulse = active ? codex_gfx::triangleWave(frameTick_, 30) : 0;
    uint16_t blue = rgb565(82, 164, 255);
    uint16_t violet = rgb565(192, 126, 255);
    uint16_t mid = rgb565(156, 178, 255);
    uint16_t core = blend565(rgb565(204, 224, 255), rgb565(255, 255, 255), pulse);

    if (!active) {
      blue = blend565(blue, 0x0000, 130);
      violet = blend565(violet, 0x0000, 130);
      mid = blend565(mid, 0x0000, 130);
      core = blend565(core, 0x0000, 110);
    }

    blendPixel(frame_, x + 3, y + 1, 0x0000, 130);
    blendPixel(frame_, x + 1, y + 3, 0x0000, 130);
    blendPixel(frame_, x + 3, y + 3, 0x0000, 130);
    blendPixel(frame_, x + 5, y + 3, 0x0000, 130);
    blendPixel(frame_, x + 3, y + 5, 0x0000, 130);

    putPixel(frame_, x + 2, y + 0, blue);
    putPixel(frame_, x + 2, y + 1, mid);
    putPixel(frame_, x + 0, y + 2, blue);
    putPixel(frame_, x + 1, y + 2, mid);
    putPixel(frame_, x + 2, y + 2, core);
    putPixel(frame_, x + 3, y + 2, mid);
    putPixel(frame_, x + 4, y + 2, violet);
    putPixel(frame_, x + 2, y + 3, mid);
    putPixel(frame_, x + 2, y + 4, violet);

    const uint8_t diagAlpha = active ? static_cast<uint8_t>(65 + pulse / 4) : 35;
    blendPixel(frame_, x + 1, y + 1, blue, diagAlpha);
    blendPixel(frame_, x + 3, y + 1, mid, diagAlpha);
    blendPixel(frame_, x + 1, y + 3, mid, diagAlpha);
    blendPixel(frame_, x + 3, y + 3, violet, diagAlpha);
  }

  void drawStandbyClock(const codex_gfx::ThemeStyle &style)
  {
    using codex_gfx::blend565;
    using codex_gfx::blendPixel;
    using codex_gfx::putPixel;
    using codex_gfx::rgb565;

    const time_t nowEpoch = time(nullptr);
    const bool timeValid = nowEpoch >= kMinValidEpoch;
    const uint16_t digitColor = rgb565(246, 250, 255);
    const uint8_t colonPulse = codex_gfx::triangleWave(frameTick_, 25);  // ~2s smooth breath
    const uint16_t colonColor = blend565(style.trackColor, style.labelColor,
                                         static_cast<uint8_t>(85 + (colonPulse * 170U) / 255U));

    if (!timeValid) {
      // Waiting for SNTP sync: centered "--:--" + gentle scanning bar
      const uint16_t dim = rgb565(132, 146, 168);
      for (int16_t dx = 0; dx < 4; ++dx) {
        putPixel(frame_, 3 + dx, 7, dim);
        putPixel(frame_, 9 + dx, 7, dim);
        putPixel(frame_, 19 + dx, 7, dim);
        putPixel(frame_, 25 + dx, 7, dim);
      }
      putPixel(frame_, 15, 5, colonColor);
      putPixel(frame_, 16, 5, colonColor);
      putPixel(frame_, 15, 9, colonColor);
      putPixel(frame_, 16, 9, colonColor);

      const int16_t scan = static_cast<int16_t>(codex_gfx::triangleWave(frameTick_, 36) * 24 / 255U);
      for (int16_t x = 2; x <= 29; ++x) {
        putPixel(frame_, x, 20, style.trackColor);
      }
      putPixel(frame_, 2 + scan, 20, blend565(style.trackColor, style.labelColor, 140));
      putPixel(frame_, 3 + scan, 20, style.labelColor);
      putPixel(frame_, 4 + scan, 20, blend565(style.trackColor, style.labelColor, 140));
      return;
    }

    struct tm localTime;
    localtime_r(&nowEpoch, &localTime);

    const uint8_t hour = static_cast<uint8_t>(localTime.tm_hour);
    const uint8_t minute = static_cast<uint8_t>(localTime.tm_min);
    const uint8_t month = static_cast<uint8_t>(localTime.tm_mon + 1);
    const uint8_t day = static_cast<uint8_t>(localTime.tm_mday);
    // Convert tm_wday (0=Sun..6=Sat) -> Mon=0..Sun=6
    const int16_t weekday = (localTime.tm_wday + 6) % 7;

    // Big centered 5x9 HH:MM at y = 2..10 (x = 2..29)
    drawDigit5x9(2, 2, hour / 10, digitColor);
    drawDigit5x9(8, 2, hour % 10, digitColor);
    drawDigit5x9(19, 2, minute / 10, digitColor);
    drawDigit5x9(25, 2, minute % 10, digitColor);

    // Smoothly breathing 2x2 colon dots at x = 15..16
    for (int16_t dy = 0; dy < 2; ++dy) {
      for (int16_t dx = 0; dx < 2; ++dx) {
        blendPixel(frame_, 15 + dx + 1, 4 + dy + 1, 0x0000, 120);
        blendPixel(frame_, 15 + dx + 1, 8 + dy + 1, 0x0000, 120);
        putPixel(frame_, 15 + dx, 4 + dy, colonColor);
        putPixel(frame_, 15 + dx, 8 + dy, colonColor);
      }
    }

    // Integrated live DHT22 temp & humidity ("24.6° 52%") right under the clock;
    // falls back to "MM-DD" date if no DHT22 sensor is connected.
    const auto &dht = Dht22Sensor::instance();
    if (dht.valid()) {
      drawCompactEnv3x5(13, dht.tempTenths(), dht.humiTenths());
    } else {
      const uint16_t dateColor = style.labelColor;
      const uint16_t dashColor = style.unitColor;
      drawGlyph3x5(6, 13, static_cast<char>('0' + month / 10), dateColor);
      drawGlyph3x5(10, 13, static_cast<char>('0' + month % 10), dateColor);
      drawGlyph3x5(14, 13, '-', dashColor);
      drawGlyph3x5(18, 13, static_cast<char>('0' + day / 10), dateColor);
      drawGlyph3x5(22, 13, static_cast<char>('0' + day % 10), dateColor);
    }

    // 7-day Mon..Sun indicator dashes at y = 19 (7 x 3px + 6 x 1px gap = 27px, x = 2..28)
    for (int16_t d = 0; d < 7; ++d) {
      const int16_t x0 = 2 + d * 4;
      const bool isToday = (d == weekday);
      const bool isWeekend = (d >= 5);
      uint16_t col = isWeekend ? blend565(style.trackColor, style.unitColor, 75) : style.trackColor;
      if (isToday) {
        col = blend565(style.labelColor, 0xFFFF, 64);
      }
      putPixel(frame_, x0, 19, col);
      putPixel(frame_, x0 + 1, 19, col);
      putPixel(frame_, x0 + 2, 19, col);
    }
  }

  void drawPercentage(int16_t y, uint8_t remaining, const codex_gfx::ThemeStyle &style)
  {
    using codex_gfx::rgb565;
    constexpr int16_t rightEdge = 30;

    if (remaining == unavailable) {
      const uint16_t dim = rgb565(118, 132, 152);
      drawGlyph3x5(rightEdge - 6, y + 1, '-', dim);
      drawGlyph3x5(rightEdge - 2, y + 1, '-', dim);
      return;
    }

    uint8_t digits[3];
    uint8_t count = 0;
    if (remaining >= 100) {
      digits[count++] = 1;
      digits[count++] = 0;
      digits[count++] = 0;
    } else if (remaining >= 10) {
      digits[count++] = remaining / 10;
      digits[count++] = remaining % 10;
    } else {
      digits[count++] = remaining;
    }

    int16_t totalWidth = 3;
    for (uint8_t i = 0; i < count; ++i) {
      totalWidth += digitWidth(digits[i]) + 1;
    }

    const uint16_t numColor = remaining <= 10 ? rgb565(255, 212, 214) : rgb565(244, 248, 255);
    int16_t cursor = rightEdge - totalWidth + 1;
    for (uint8_t i = 0; i < count; ++i) {
      drawDigit4x7(cursor, y, digits[i], numColor);
      cursor += digitWidth(digits[i]) + 1;
    }
    drawGlyph3x5(cursor, y + 2, '%', style.unitColor);
  }

  void drawSingleLayer(int16_t y, uint8_t remaining, uint8_t shownPct, const BarColors &colors,
                       uint16_t trackColor, uint16_t tickColor, uint16_t scanColor, bool showScan)
  {
    using codex_gfx::blend565;
    using codex_gfx::putPixel;
    using codex_gfx::rgb565;

    constexpr int16_t left = 1;
    constexpr int16_t width = 30;

    for (int16_t dx = 0; dx < width; ++dx) {
      const bool isTick = (dx == 7 || dx == 15 || dx == 22);
      putPixel(frame_, left + dx, y, isTick ? tickColor : trackColor);
    }

    if (remaining == unavailable) {
      if (showScan) {
        const int16_t scan = static_cast<int16_t>(codex_gfx::triangleWave(frameTick_, 40) * (width - 3) / 255U);
        const uint16_t edge = blend565(trackColor, scanColor, 140);
        putPixel(frame_, left + scan, y, edge);
        putPixel(frame_, left + scan + 1, y, scanColor);
        putPixel(frame_, left + scan + 2, y, edge);
      }
      return;
    }

    if (remaining == 0) {
      const uint8_t blink = codex_gfx::triangleWave(frameTick_, 16);
      const uint16_t alert = blend565(rgb565(160, 20, 32), rgb565(255, 88, 96), blink);
      putPixel(frame_, left, y, alert);
      return;
    }

    const int16_t filled = shownPct == 0 ? 1 : (width * shownPct + 99) / 100;
    for (int16_t dx = 0; dx < filled; ++dx) {
      const uint8_t grad = width > 1 ? static_cast<uint8_t>((dx * 255) / (width - 1)) : 255;
      uint16_t c = blend565(colors.start, colors.end, grad);
      if (dx == filled - 1) {
        c = blend565(c, 0xFFFF, 88);
      }
      putPixel(frame_, left + dx, y, c);
    }
  }

  void drawProviderRow(Provider provider, int16_t y, const codex_gfx::ThemeStyle &style)
  {
    using codex_gfx::blend565;
    using codex_gfx::putPixel;
    using codex_gfx::rgb565;

    const uint8_t rem5h = fresh_ ? windows_[provider][0].remaining : unavailable;
    const uint8_t rem7d = fresh_ ? windows_[provider][1].remaining : unavailable;
    const uint8_t headline = rem5h != unavailable ? rem5h : rem7d;
    const uint16_t pill = pillColorFor(provider, headline);

    for (int16_t dy = 0; dy < 5; ++dy) {
      const uint16_t c = (dy == 0 || dy == 4) ? blend565(pill, 0x0000, 80) : pill;
      putPixel(frame_, 1, y + 1 + dy, c);
    }

    if (provider == kCodex) {
      const uint16_t base = blend565(rgb565(92, 242, 204), style.labelColor, 64);
      const uint16_t col = headline == unavailable ? blend565(base, 0x0000, 115) : base;
      drawGlyph3x5(3, y + 1, 'C', col);
      drawGlyph3x5(7, y + 1, 'X', col);
    } else {
      drawGeminiSparkle(3, y + 1, headline != unavailable);
      const uint16_t base = rgb565(178, 200, 255);
      const uint16_t col = headline == unavailable ? blend565(base, 0x0000, 120) : base;
      drawGlyphG4x5(9, y + 1, col);
    }

    drawPercentage(y, headline, style);

    const uint16_t topTrack = style.trackColor;
    const uint16_t botTrack = blend565(style.trackColor, 0x0000, 72);
    const uint16_t scanCol = provider == kGemini ? rgb565(116, 176, 255) : style.labelColor;
    const bool bothMissing = (rem5h == unavailable && rem7d == unavailable);

    drawSingleLayer(y + 8, rem5h, displayedPct_[provider][0],
                    primaryBarColors(provider, rem5h), topTrack, style.tickColor, scanCol, bothMissing);
    drawSingleLayer(y + 9, rem7d, displayedPct_[provider][1],
                    secondaryBarColors(provider, rem7d), botTrack, style.tickColor, scanCol, false);
  }

  void drawDegree2x2(int16_t x, int16_t y, uint16_t color)
  {
    codex_gfx::blendPixel(frame_, x + 2, y + 1, 0x0000, 130);
    codex_gfx::blendPixel(frame_, x + 1, y + 2, 0x0000, 130);
    codex_gfx::putPixel(frame_, x, y, color);
    codex_gfx::putPixel(frame_, x + 1, y, color);
    codex_gfx::putPixel(frame_, x, y + 1, color);
    codex_gfx::putPixel(frame_, x + 1, y + 1, color);
  }

  void drawCompactEnv3x5(int16_t y, int16_t tempTenths, int16_t humiTenths)
  {
    using codex_gfx::rgb565;
    const bool neg = tempTenths < 0;
    const int16_t absTenths = neg ? -tempTenths : tempTenths;
    const int16_t wholeT = constrain(absTenths / 10, 0, 99);
    const uint8_t fracT = static_cast<uint8_t>(absTenths % 10);
    const int16_t humiInt = constrain((humiTenths + 5) / 10, 0, 99);

    // Show 0.1° precision ("24.6° 52%") unless negative 2-digit temp ("-12° 52%").
    const bool showDecimal = !(neg && wholeT >= 10);

    char tChars[4];
    uint8_t tLen = 0;
    if (neg) {
      tChars[tLen++] = '-';
    }
    if (wholeT >= 10) {
      tChars[tLen++] = static_cast<char>('0' + wholeT / 10);
    }
    tChars[tLen++] = static_cast<char>('0' + wholeT % 10);

    const uint8_t hTens = static_cast<uint8_t>(humiInt / 10);
    const uint8_t hOnes = static_cast<uint8_t>(humiInt % 10);
    const int16_t tWidth = tLen * 4 + (showDecimal ? 6 : 0) + 2;  // digits (+ ".X") + 2px degree
    const int16_t hWidth = (hTens > 0 ? 4 : 0) + 4 + 3;           // digits + '%'
    const int16_t gap = showDecimal ? 2 : 3;
    const int16_t totalW = tWidth + gap + hWidth;
    int16_t cx = (codex_gfx::kWidth - totalW) / 2;

    const int16_t signedWhole = neg ? -wholeT : wholeT;
    const uint16_t tCol = signedWhole >= 28 ? rgb565(255, 132, 92)
                                            : (signedWhole <= 16 ? rgb565(126, 210, 255) : rgb565(255, 204, 112));
    const uint16_t hCol = rgb565(96, 232, 248);

    for (uint8_t i = 0; i < tLen; ++i) {
      drawGlyph3x5(cx, y, tChars[i], tCol);
      cx += 4;
    }
    if (showDecimal) {
      codex_gfx::blendPixel(frame_, cx + 1, y + 5, 0x0000, 140);
      codex_gfx::putPixel(frame_, cx, y + 4, rgb565(255, 224, 168));
      cx += 2;
      drawGlyph3x5(cx, y, static_cast<char>('0' + fracT), tCol);
      cx += 4;
    }
    drawDegree2x2(cx, y, rgb565(255, 224, 168));
    cx += 2 + gap;

    if (hTens > 0) {
      drawGlyph3x5(cx, y, static_cast<char>('0' + hTens), hCol);
      cx += 4;
    }
    drawGlyph3x5(cx, y, static_cast<char>('0' + hOnes), hCol);
    cx += 4;
    drawGlyph3x5(cx, y, '%', rgb565(146, 200, 220));
  }

  uint8_t activeTheme() const
  {
    const uint8_t base = DeviceConfig::instance().codexTheme;
    if (fresh_) {
      return base;
    }
    return static_cast<uint8_t>((base + standbyThemeOffset_) % DeviceConfig::kThemeCount);
  }

  void renderFrame()
  {
    const auto &cfg = DeviceConfig::instance();
    const uint8_t theme = activeTheme();
    const uint8_t mode = cfg.displayMode;
    const codex_gfx::ThemeStyle &style = codex_gfx::themeStyle(theme);

    codex_gfx::drawCodexBackdrop(frame_, theme, frameTick_);
    if (mode == 0 && fresh_) {
      drawProviderRow(kCodex, 1, style);
      drawProviderRow(kGemini, 12, style);
    } else {
      drawStandbyClock(style);
    }

    flush();

    if (shownTheme_ != theme) {
      shownTheme_ = theme;
      Serial.printf("[Quota] theme %u%s\n", static_cast<unsigned>(theme), fresh_ ? "" : " (standby)");
    }
    if (shownMode_ != mode) {
      shownMode_ = mode;
      Serial.printf("[Quota] mode %u (%s)\n", static_cast<unsigned>(mode), mode == 1 ? "clock" : "auto");
    }
  }

  void flush()
  {
    for (int16_t y = 0; y < codex_gfx::kHeight; ++y) {
      const int16_t rowOffset = y * codex_gfx::kWidth;
      for (int16_t x = 0; x < codex_gfx::kWidth; ++x) {
        const uint16_t next = frame_[rowOffset + x];
        if (!hasShown_ || shown_[rowOffset + x] != next) {
          display_.drawPixel(x, y, next);
          shown_[rowOffset + x] = next;
        }
      }
    }
    hasShown_ = true;
  }

  Adafruit_GFX &display_;
  WiFiUDP udp_;
  Window windows_[2][2];
  uint16_t frame_[codex_gfx::kWidth * codex_gfx::kHeight] = {};
  uint16_t shown_[codex_gfx::kWidth * codex_gfx::kHeight] = {};
  uint8_t displayedPct_[2][2] = {{0, 0}, {0, 0}};
  bool barInitialized_[2][2] = {{false, false}, {false, false}};
  bool hasShown_ = false;
  uint8_t shownTheme_ = 255;
  uint8_t shownMode_ = 255;
  uint8_t lastConfigTheme_ = 255;
  uint8_t standbyThemeOffset_ = 0;
  bool listening_ = false;
  bool fresh_ = false;
  unsigned long lastListenAttempt_ = 0;
  unsigned long receivedAt_ = 0;
  unsigned long standbyRotateAt_ = 0;
  unsigned long lastFrameAt_ = 0;
  uint32_t frameTick_ = 0;
};
