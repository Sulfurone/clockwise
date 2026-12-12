#pragma once

#include <Adafruit_GFX.h>
#include <WiFiUdp.h>
#include "CodexBackground.h"

class CodexDisplay
{
public:
  explicit CodexDisplay(Adafruit_GFX &display) : display_(display) {}

  void begin()
  {
    hasShown_ = false;
    frameTick_ = 0;
    lastFrameAt_ = millis();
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
      needsRender = true;
    }
    if (shownTheme_ != DeviceConfig::instance().codexTheme) {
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
  static constexpr unsigned long frameIntervalMs = 80UL;
  static constexpr uint8_t unavailable = 255;

  struct Window {
    uint16_t minutes = 0;
    uint8_t remaining = unavailable;
  };

  struct BarPalette {
    uint16_t start;
    uint16_t end;
    uint16_t pill;
  };

  void startReceiver(unsigned long now)
  {
    lastListenAttempt_ = now;
    listening_ = udp_.begin(udpPort) != 0;
    if (listening_) {
      Serial.printf("[Codex] listening for LAN updates on UDP %u\n", static_cast<unsigned>(udpPort));
    }
  }

  bool receive(unsigned long now)
  {
    // CQ1 followed by two windows: big-endian duration in minutes, then remaining percent.
    uint8_t packet[9];
    const int size = udp_.parsePacket();
    if (size == 0) {
      return false;
    }
    if (size != sizeof(packet)) {
      udp_.flush();
      return false;
    }
    if (udp_.read(packet, sizeof(packet)) != sizeof(packet) || memcmp(packet, "CQ1", 3) != 0) {
      return false;
    }

    bool changed = !fresh_;
    Window incoming[2];
    for (size_t i = 0; i < 2; ++i) {
      const uint8_t *data = packet + 3 + i * 3;
      incoming[i].minutes = (static_cast<uint16_t>(data[0]) << 8) | data[1];
      incoming[i].remaining = data[2];
      if (incoming[i].remaining > 100 && incoming[i].remaining != unavailable) {
        return false;
      }
      changed |= incoming[i].remaining != windows_[i].remaining ||
                 incoming[i].minutes != windows_[i].minutes;
    }

    const bool wasFresh = fresh_;
    windows_[0] = incoming[0];
    windows_[1] = incoming[1];
    receivedAt_ = now;
    fresh_ = true;

    for (size_t i = 0; i < 2; ++i) {
      if (!wasFresh || !barInitialized_[i]) {
        displayedPct_[i] = windows_[i].remaining == unavailable ? 0 : windows_[i].remaining;
        barInitialized_[i] = windows_[i].remaining != unavailable;
      }
    }

    if (changed) {
      Serial.printf("[Codex] updated: %um=%u, %um=%u\n",
                    static_cast<unsigned>(windows_[0].minutes), static_cast<unsigned>(windows_[0].remaining),
                    static_cast<unsigned>(windows_[1].minutes), static_cast<unsigned>(windows_[1].remaining));
    }
    if (udp_.beginPacket(udp_.remoteIP(), udp_.remotePort())) {
      udp_.write(reinterpret_cast<const uint8_t *>("CQ1+"), 4);
      udp_.endPacket();
    }
    return changed;
  }

  void stepAnimations()
  {
    for (size_t i = 0; i < 2; ++i) {
      if (!fresh_ || windows_[i].remaining == unavailable) {
        barInitialized_[i] = false;
        continue;
      }
      const uint8_t target = windows_[i].remaining;
      if (displayedPct_[i] < target) {
        const uint8_t delta = static_cast<uint8_t>(target - displayedPct_[i]);
        displayedPct_[i] = static_cast<uint8_t>(displayedPct_[i] + (delta > 4 ? 4 : 1));
      } else if (displayedPct_[i] > target) {
        const uint8_t delta = static_cast<uint8_t>(displayedPct_[i] - target);
        displayedPct_[i] = static_cast<uint8_t>(displayedPct_[i] - (delta > 4 ? 4 : 1));
      }
    }
  }

  static BarPalette paletteFor(uint8_t remaining)
  {
    using codex_gfx::rgb565;
    if (remaining == unavailable) {
      return {rgb565(64, 78, 98), rgb565(88, 104, 128), rgb565(76, 90, 110)};
    }
    if (remaining <= 15) {
      return {rgb565(224, 34, 54), rgb565(255, 96, 108), rgb565(255, 76, 88)};
    }
    if (remaining <= 35) {
      return {rgb565(238, 124, 24), rgb565(255, 214, 72), rgb565(255, 186, 52)};
    }
    return {rgb565(18, 192, 128), rgb565(92, 255, 174), rgb565(56, 236, 156)};
  }

  static int16_t digitWidth(uint8_t digit)
  {
    return digit == 1 ? 3 : 4;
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
    static constexpr uint8_t kGlyph5[5] = {0x7, 0x4, 0x7, 0x1, 0x7};
    static constexpr uint8_t kGlyphH[5] = {0x5, 0x5, 0x7, 0x5, 0x5};
    static constexpr uint8_t kGlyph7[5] = {0x7, 0x1, 0x2, 0x2, 0x2};
    static constexpr uint8_t kGlyphD[5] = {0x6, 0x5, 0x5, 0x5, 0x6};
    static constexpr uint8_t kGlyph1[5] = {0x2, 0x6, 0x2, 0x2, 0x7};
    static constexpr uint8_t kGlyph2[5] = {0x7, 0x1, 0x7, 0x4, 0x7};
    static constexpr uint8_t kGlyphPct[5] = {0x5, 0x1, 0x2, 0x4, 0x5};
    static constexpr uint8_t kGlyphDash[5] = {0x0, 0x0, 0x7, 0x0, 0x0};

    const uint8_t *glyph = nullptr;
    switch (ch) {
      case '5': glyph = kGlyph5; break;
      case 'H': glyph = kGlyphH; break;
      case '7': glyph = kGlyph7; break;
      case 'D': glyph = kGlyphD; break;
      case '1': glyph = kGlyph1; break;
      case '2': glyph = kGlyph2; break;
      case '%': glyph = kGlyphPct; break;
      case '-': glyph = kGlyphDash; break;
      default: return;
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

  void drawProgressBar(int16_t y, uint8_t remaining, uint8_t shownPct, const codex_gfx::ThemeStyle &style)
  {
    using codex_gfx::blend565;
    using codex_gfx::putPixel;
    using codex_gfx::rgb565;

    constexpr int16_t left = 1;
    constexpr int16_t width = 30;
    const BarPalette pal = paletteFor(remaining);

    for (int16_t dx = 0; dx < width; ++dx) {
      const int16_t x = left + dx;
      const bool isTick = (dx == 7 || dx == 15 || dx == 22);
      putPixel(frame_, x, y, style.trackColor);
      putPixel(frame_, x, y + 1, isTick ? style.tickColor : blend565(style.trackColor, 0x0000, 70));
    }

    if (remaining == unavailable) {
      const int16_t scan = static_cast<int16_t>(codex_gfx::triangleWave(frameTick_, 40) * (width - 3) / 255U);
      const uint16_t pulse = blend565(style.trackColor, style.labelColor, 140);
      putPixel(frame_, left + scan, y, pulse);
      putPixel(frame_, left + scan + 1, y, style.labelColor);
      putPixel(frame_, left + scan + 2, y, pulse);
      return;
    }

    if (remaining == 0) {
      const uint8_t blink = codex_gfx::triangleWave(frameTick_, 16);
      const uint16_t alert = blend565(rgb565(160, 20, 32), rgb565(255, 88, 96), blink);
      putPixel(frame_, left, y, alert);
      putPixel(frame_, left, y + 1, blend565(alert, 0x0000, 90));
      return;
    }

    const int16_t filled = shownPct == 0 ? 1 : (width * shownPct + 99) / 100;
    for (int16_t dx = 0; dx < filled; ++dx) {
      const uint8_t grad = width > 1 ? static_cast<uint8_t>((dx * 255) / (width - 1)) : 255;
      uint16_t topColor = blend565(pal.start, pal.end, grad);
      if (dx == filled - 1) {
        topColor = blend565(topColor, 0xFFFF, 92);
      }
      const uint16_t bottomColor = blend565(topColor, 0x0000, 108);
      putPixel(frame_, left + dx, y, topColor);
      putPixel(frame_, left + dx, y + 1, bottomColor);
    }
  }

  void drawRow(size_t index, int16_t y, const char *label, const codex_gfx::ThemeStyle &style)
  {
    const uint8_t remaining = fresh_ ? windows_[index].remaining : unavailable;
    const BarPalette pal = paletteFor(remaining);

    for (int16_t dy = 0; dy < 5; ++dy) {
      const uint16_t c = (dy == 0 || dy == 4) ? codex_gfx::blend565(pal.pill, 0x0000, 80) : pal.pill;
      codex_gfx::putPixel(frame_, 1, y + 1 + dy, c);
    }

    const uint16_t labelColor = remaining == unavailable ? codex_gfx::blend565(style.labelColor, 0x0000, 110)
                                                         : style.labelColor;
    int16_t lx = 3;
    for (const char *p = label; *p != '\0'; ++p) {
      drawGlyph3x5(lx, y + 1, *p, labelColor);
      lx += 4;
    }

    drawPercentage(y, remaining, style);
    drawProgressBar(y + 8, remaining, displayedPct_[index], style);
  }

  void renderFrame()
  {
    const uint8_t theme = DeviceConfig::instance().codexTheme;
    const codex_gfx::ThemeStyle &style = codex_gfx::themeStyle(theme);

    codex_gfx::drawCodexBackdrop(frame_, theme, frameTick_);
    drawRow(0, 1, windows_[0].minutes == 300 ? "5H" : "1", style);
    drawRow(1, 12, windows_[1].minutes == 10080 ? "7D" : "2", style);

    flush();

    if (shownTheme_ != theme) {
      shownTheme_ = theme;
      Serial.printf("[Codex] theme %u\n", static_cast<unsigned>(theme));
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
  Window windows_[2];
  uint16_t frame_[codex_gfx::kWidth * codex_gfx::kHeight] = {};
  uint16_t shown_[codex_gfx::kWidth * codex_gfx::kHeight] = {};
  uint8_t displayedPct_[2] = {0, 0};
  bool barInitialized_[2] = {false, false};
  bool hasShown_ = false;
  uint8_t shownTheme_ = 255;
  bool listening_ = false;
  bool fresh_ = false;
  unsigned long lastListenAttempt_ = 0;
  unsigned long receivedAt_ = 0;
  unsigned long lastFrameAt_ = 0;
  uint32_t frameTick_ = 0;
};
