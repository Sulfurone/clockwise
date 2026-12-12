#pragma once

#include <Adafruit_GFX.h>
#include <WiFiUdp.h>
#include <IClockface.h>
#include <Locator.h>
#include "CodexBackground.h"

class CodexClockface : public IClockface
{
public:
  explicit CodexClockface(Adafruit_GFX *display) : display_(*display)
  {
    Locator::provide(display);
  }

  void setup(CWDateTime *) override
  {
    display_.setFont(nullptr);
    display_.setTextSize(1);
    display_.setTextWrap(false);
    startReceiver(millis());
    draw();
  }

  void update() override
  {
    const unsigned long now = millis();
    if (!listening_ && now - lastListenAttempt_ >= 5000UL) {
      startReceiver(now);
    }
    if (listening_) {
      receive(now);
    }
    if (fresh_ && now - receivedAt_ >= staleAfterMs) {
      fresh_ = false;
      draw();
    }
    if (shownTheme_ != ClockwiseParams::getInstance()->codexTheme) {
      draw();
    }
  }

private:
  static constexpr uint16_t udpPort = 42190;
  static constexpr unsigned long staleAfterMs = 180000UL;
  static constexpr uint8_t unavailable = 255;

  struct Window {
    uint16_t minutes = 0;
    uint8_t remaining = unavailable;
  };

  void startReceiver(unsigned long now)
  {
    lastListenAttempt_ = now;
    listening_ = udp_.begin(udpPort) != 0;
    if (listening_) {
      Serial.printf("[Codex] listening for LAN updates on UDP %u\n", static_cast<unsigned>(udpPort));
    }
  }

  void receive(unsigned long now)
  {
    // CQ1 followed by two windows: big-endian duration in minutes, then remaining percent.
    uint8_t packet[9];
    const int size = udp_.parsePacket();
    if (size == 0) {
      return;
    }
    if (size != sizeof(packet)) {
      udp_.flush();
      return;
    }
    if (udp_.read(packet, sizeof(packet)) != sizeof(packet) || memcmp(packet, "CQ1", 3) != 0) {
      return;
    }

    bool changed = !fresh_;
    Window incoming[2];
    for (size_t i = 0; i < 2; ++i) {
      const uint8_t *data = packet + 3 + i * 3;
      incoming[i].minutes = (static_cast<uint16_t>(data[0]) << 8) | data[1];
      incoming[i].remaining = data[2];
      if (incoming[i].remaining > 100 && incoming[i].remaining != unavailable) {
        return;
      }
      changed |= incoming[i].remaining != windows_[i].remaining ||
                 incoming[i].minutes != windows_[i].minutes;
    }

    windows_[0] = incoming[0];
    windows_[1] = incoming[1];
    receivedAt_ = now;
    fresh_ = true;
    if (changed) {
      draw();
      Serial.printf("[Codex] updated: %um=%u, %um=%u\n",
                    static_cast<unsigned>(windows_[0].minutes), static_cast<unsigned>(windows_[0].remaining),
                    static_cast<unsigned>(windows_[1].minutes), static_cast<unsigned>(windows_[1].remaining));
    }
    if (udp_.beginPacket(udp_.remoteIP(), udp_.remotePort())) {
      udp_.write(reinterpret_cast<const uint8_t *>("CQ1+"), 4);
      udp_.endPacket();
    }
  }

  void draw()
  {
    const uint8_t theme = ClockwiseParams::getInstance()->codexTheme;
    display_.fillScreen(0);
    drawRow(1, windows_[0].minutes == 300 ? "5H" : "1", windows_[0]);
    drawCodexScene(display_, theme);
    drawRow(18, windows_[1].minutes == 10080 ? "7D" : "2", windows_[1]);
    if (shownTheme_ != theme) {
      shownTheme_ = theme;
      Serial.printf("[Codex] theme %u\n", static_cast<unsigned>(theme));
    }
  }

  void drawDigit(int16_t x, int16_t y, uint8_t digit)
  {
    // Three columns by five rows, with every on-pixel doubled in each direction.
    static constexpr uint8_t glyphs[10][5] = {
      {7, 5, 5, 5, 7}, // 0
      {2, 6, 2, 2, 7}, // 1
      {7, 1, 7, 4, 7}, // 2
      {7, 1, 7, 1, 7}, // 3
      {5, 5, 7, 1, 1}, // 4
      {7, 4, 7, 1, 7}, // 5
      {7, 4, 7, 5, 7}, // 6
      {7, 1, 2, 2, 2}, // 7
      {7, 5, 7, 5, 7}, // 8
      {7, 5, 7, 1, 7}, // 9
    };
    for (int16_t row = 0; row < 5; ++row) {
      for (int16_t column = 0; column < 3; ++column) {
        if (glyphs[digit][row] & (4 >> column)) {
          display_.fillRect(x + 2 * column, y + 2 * row, 2, 2, 0xffff);
        }
      }
    }
  }

  void drawPercentage(int16_t y, uint8_t remaining)
  {
    if (remaining == unavailable || remaining == 100) {
      display_.setCursor(remaining == 100 ? 13 : 19, y + 1);
      display_.print(remaining == 100 ? "100" : "--");
      return;
    }

    if (remaining >= 10) {
      drawDigit(14, y, remaining / 10);
    }
    drawDigit(21, y, remaining % 10);
    static const uint8_t percentMark[] PROGMEM = {0xa0, 0x20, 0x40, 0x80, 0xa0};
    display_.drawBitmap(28, y + 3, percentMark, 3, 5, 0xffff);
  }

  void drawRow(int16_t y, const char *label, const Window &window)
  {
    constexpr int16_t left = 1;
    constexpr int16_t width = 30;
    constexpr int16_t barHeight = 3;
    constexpr uint16_t gray = 0x2104;
    constexpr uint16_t green = 0x07e0;
    constexpr uint16_t yellow = 0xffe0;
    constexpr uint16_t red = 0xf800;
    const uint8_t remaining = fresh_ ? window.remaining : unavailable;

    display_.setTextColor(0xffff);
    display_.setCursor(left, y + 1);
    display_.print(label);
    drawPercentage(y, remaining);

    const int16_t barY = y + 10;
    display_.fillRect(left, barY, width, barHeight, gray);
    if (remaining != unavailable) {
      if (remaining == 0) {
        display_.drawFastVLine(left, barY, barHeight, red);
      } else {
        const uint16_t color = remaining <= 10 ? red : (remaining <= 30 ? yellow : green);
        const int16_t filled = (width * remaining + 99) / 100;
        display_.fillRect(left, barY, filled, barHeight, color);
      }
    }
  }

  Adafruit_GFX &display_;
  WiFiUDP udp_;
  Window windows_[2];
  uint8_t shownTheme_ = 255;
  bool listening_ = false;
  bool fresh_ = false;
  unsigned long lastListenAttempt_ = 0;
  unsigned long receivedAt_ = 0;
};
