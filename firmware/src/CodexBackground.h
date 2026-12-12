#pragma once

#include <Adafruit_GFX.h>
#include <CWPreferences.h>

inline void drawCodexScene(Adafruit_GFX &display, uint8_t theme)
{
  constexpr int16_t width = 32;
  constexpr int16_t height = 4;
  static const uint16_t scenes[][width * height] PROGMEM = {
#define CODEX_SCENE(name, ...) { __VA_ARGS__ },
#include "CodexScenes.inc"
#undef CODEX_SCENE
  };
  static_assert(sizeof(scenes) / sizeof(scenes[0]) == ClockwiseParams::codexThemeCount,
                "The scene list must match the theme setting.");

  display.drawRGBBitmap(0, 14, scenes[theme], width, height);
}
