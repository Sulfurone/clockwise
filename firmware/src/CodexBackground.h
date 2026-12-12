#pragma once

#include <Arduino.h>
#include "DeviceConfig.h"

namespace codex_gfx {

constexpr int16_t kWidth = 32;
constexpr int16_t kHeight = 32;
constexpr int16_t kSceneHeight = 8;
constexpr int16_t kSceneY = kHeight - kSceneHeight;

struct ThemeStyle {
  uint16_t skyTop;
  uint16_t skyBottom;
  uint16_t labelColor;
  uint16_t unitColor;
  uint16_t trackColor;
  uint16_t tickColor;
  uint16_t starColor;
};

inline constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b)
{
  return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

inline uint16_t blend565(uint16_t bg, uint16_t fg, uint8_t alpha)
{
  const uint16_t inv = static_cast<uint16_t>(255 - alpha);
  const uint16_t r = (((bg >> 11) & 31U) * inv + ((fg >> 11) & 31U) * alpha + 127U) / 255U;
  const uint16_t g = (((bg >> 5) & 63U) * inv + ((fg >> 5) & 63U) * alpha + 127U) / 255U;
  const uint16_t b = ((bg & 31U) * inv + (fg & 31U) * alpha + 127U) / 255U;
  return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

inline uint8_t triangleWave(uint32_t tick, uint32_t period)
{
  const uint32_t half = period / 2U;
  if (half == 0) {
    return 0;
  }
  const uint32_t pos = tick % period;
  const uint32_t tri = pos < half ? pos : (period - pos);
  return static_cast<uint8_t>((tri * 255U) / half);
}

inline void putPixel(uint16_t *canvas, int16_t x, int16_t y, uint16_t color)
{
  if (x >= 0 && x < kWidth && y >= 0 && y < kHeight) {
    canvas[y * kWidth + x] = color;
  }
}

inline void blendPixel(uint16_t *canvas, int16_t x, int16_t y, uint16_t color, uint8_t alpha)
{
  if (x >= 0 && x < kWidth && y >= 0 && y < kHeight) {
    const int16_t idx = y * kWidth + x;
    canvas[idx] = blend565(canvas[idx], color, alpha);
  }
}

inline const ThemeStyle &themeStyle(uint8_t theme)
{
  static constexpr ThemeStyle kStyles[DeviceConfig::kThemeCount] = {
    // 0: 像素跳台 — retro twilight blue
    {rgb565(4, 9, 24), rgb565(10, 20, 48), rgb565(120, 224, 255), rgb565(145, 178, 212),
     rgb565(18, 30, 56), rgb565(34, 54, 92), rgb565(180, 220, 255)},
    // 1: 月下山脊 — midnight indigo
    {rgb565(3, 6, 18), rgb565(7, 14, 36), rgb565(186, 212, 255), rgb565(146, 166, 204),
     rgb565(16, 24, 48), rgb565(36, 52, 90), rgb565(220, 236, 255)},
    // 2: 海底巡游 — deep abyssal ocean
    {rgb565(2, 12, 24), rgb565(5, 32, 58), rgb565(92, 236, 226), rgb565(126, 184, 196),
     rgb565(10, 36, 56), rgb565(22, 64, 92), rgb565(122, 232, 255)},
    // 3: 落日公路 — warm dusk plum
    {rgb565(16, 6, 20), rgb565(56, 18, 48), rgb565(255, 184, 114), rgb565(212, 152, 142),
     rgb565(46, 20, 36), rgb565(82, 36, 52), rgb565(255, 200, 120)},
    // 4: 森林萤火 — deep midnight pine
    {rgb565(3, 12, 8), rgb565(7, 26, 18), rgb565(144, 242, 168), rgb565(132, 188, 154),
     rgb565(12, 36, 24), rgb565(28, 66, 44), rgb565(224, 255, 118)},
  };
  return kStyles[theme < DeviceConfig::kThemeCount ? theme : 0];
}

inline void animateScene(uint16_t *canvas, uint8_t theme, uint32_t tick)
{
  switch (theme) {
    case 0: {
      // 像素跳台: bobbing coin over '?' block + hopping tiny hero + starry sky glint
      const uint8_t coinPulse = triangleWave(tick, 24);
      const int16_t coinY = (tick / 8U) % 2U == 0 ? 22 : 23;
      blendPixel(canvas, 12, coinY, rgb565(255, 224, 72), 240);
      if (coinPulse > 160) {
        blendPixel(canvas, 12, coinY, rgb565(255, 255, 220), static_cast<uint8_t>(coinPulse - 80));
        blendPixel(canvas, 11, coinY, rgb565(255, 200, 60), 70);
        blendPixel(canvas, 13, coinY, rgb565(255, 200, 60), 70);
      }

      // Tiny pixel hopper on left grass platform (x=6..9, platform top y=28)
      const uint8_t hopCycle = static_cast<uint8_t>(tick % 28U);
      const int16_t hopOffset = (hopCycle == 2 || hopCycle == 5) ? 1 : ((hopCycle == 3 || hopCycle == 4) ? 2 : 0);
      const int16_t heroY = 27 - hopOffset;
      putPixel(canvas, 7, heroY - 1, rgb565(255, 72, 72));   // red cap
      putPixel(canvas, 7, heroY, rgb565(82, 224, 255));      // cyan suit

      // Subtle sky twinkles above the diorama
      blendPixel(canvas, 2, 22, rgb565(200, 232, 255), triangleWave(tick + 5, 36) / 2);
      blendPixel(canvas, 29, 23, rgb565(200, 232, 255), triangleWave(tick + 19, 44) / 2);
      break;
    }

    case 1: {
      // 月下山脊: breathing moon halo + twinkling night stars + cozy glowing cabin window
      const uint8_t halo = static_cast<uint8_t>(40 + triangleWave(tick, 40) / 3);
      const uint16_t haloColor = rgb565(190, 212, 255);
      blendPixel(canvas, 23, 23, haloColor, halo / 2);
      blendPixel(canvas, 24, 23, haloColor, halo);
      blendPixel(canvas, 25, 23, haloColor, halo);
      blendPixel(canvas, 26, 23, haloColor, halo / 2);
      blendPixel(canvas, 22, 24, haloColor, halo / 2);
      blendPixel(canvas, 27, 24, haloColor, halo / 2);

      // Gentle twinkling stars in upper horizon
      blendPixel(canvas, 1, 22, rgb565(220, 238, 255), static_cast<uint8_t>(60 + triangleWave(tick + 3, 32) / 2));
      blendPixel(canvas, 11, 22, rgb565(210, 230, 255), static_cast<uint8_t>(40 + triangleWave(tick + 17, 42) / 2));
      blendPixel(canvas, 18, 23, rgb565(230, 242, 255), static_cast<uint8_t>(50 + triangleWave(tick + 25, 36) / 2));

      // Warm flickering fireplace window in valley cabin (x=14, y=31)
      const uint8_t flicker = triangleWave(tick, 18);
      const uint16_t warm = blend565(rgb565(255, 140, 28), rgb565(255, 232, 130), flicker);
      putPixel(canvas, 14, 31, warm);
      blendPixel(canvas, 14, 30, rgb565(255, 176, 60), static_cast<uint8_t>(40 + flicker / 4));
      break;
    }

    case 2: {
      // 海底巡游: cute yellow mini-submarine cruising slowly across the reef + rising bubbles
      const int16_t subX = static_cast<int16_t>((tick / 3U) % 40U) - 6;
      const int16_t subY = 26 + ((tick / 12U) % 2U == 0 ? 0 : 1);
      // Tail fin + hull + cyan porthole
      putPixel(canvas, subX, subY, rgb565(255, 92, 68));
      putPixel(canvas, subX + 1, subY - 1, rgb565(255, 208, 44));
      putPixel(canvas, subX + 2, subY - 1, rgb565(255, 220, 72));
      putPixel(canvas, subX + 1, subY, rgb565(255, 212, 48));
      putPixel(canvas, subX + 2, subY, rgb565(96, 242, 255));
      putPixel(canvas, subX + 3, subY, rgb565(255, 192, 36));
      putPixel(canvas, subX + 1, subY + 1, rgb565(204, 136, 20));
      putPixel(canvas, subX + 2, subY + 1, rgb565(204, 136, 20));

      // Trailing propeller bubble + ambient rising bubbles
      if ((tick / 2U) % 2U == 0) {
        blendPixel(canvas, subX - 1, subY, rgb565(140, 236, 255), 180);
      }
      const int16_t b1Y = 29 - static_cast<int16_t>((tick / 4U) % 8U);
      const int16_t b2Y = 29 - static_cast<int16_t>(((tick + 17U) / 5U) % 8U);
      blendPixel(canvas, 7, b1Y, rgb565(140, 240, 255), 170);
      blendPixel(canvas, 23, b2Y, rgb565(140, 240, 255), 160);
      break;
    }

    case 3: {
      // 落日公路: warm horizon sky glow + scrolling highway dashes + cruising taillight car
      const uint8_t sunPulse = triangleWave(tick, 32);
      const uint16_t glow = rgb565(255, 148, 56);
      for (int16_t x = 11; x <= 20; ++x) {
        const int16_t dist = x < 15 ? (15 - x) : (x > 16 ? (x - 16) : 0);
        const uint8_t a = static_cast<uint8_t>((5 - dist) * (16 + sunPulse / 18));
        blendPixel(canvas, x, 23, glow, a);
        if (dist <= 2) {
          blendPixel(canvas, x, 22, rgb565(220, 72, 80), a / 2);
        }
      }

      // Smoothly scroll highway dashes on y = 30
      const uint16_t roadBase = rgb565(28, 24, 36);
      const uint16_t dashColor = rgb565(255, 214, 68);
      const uint32_t offset = (tick / 2U) % 7U;
      for (int16_t x = 0; x < kWidth; ++x) {
        const uint32_t phase = (static_cast<uint32_t>(x) + offset) % 7U;
        putPixel(canvas, x, 30, phase < 3U ? dashColor : roadBase);
      }

      // Tiny sunset cruiser silhouette with glowing taillights on y=29
      const int16_t carX = 22 + static_cast<int16_t>(triangleWave(tick, 64) / 64) - 2;
      putPixel(canvas, carX, 29, rgb565(255, 48, 64));
      putPixel(canvas, carX + 1, 29, rgb565(20, 14, 24));
      putPixel(canvas, carX + 2, 29, rgb565(255, 216, 132));
      blendPixel(canvas, carX - 1, 29, rgb565(255, 48, 64), 95);
      break;
    }

    case 4: {
      // 森林萤火: 5 gently drifting, pulsing golden-lime fireflies + bioluminescent mushroom pulse
      static constexpr int8_t kBaseX[5] = {4, 11, 17, 23, 28};
      static constexpr int8_t kBaseY[5] = {24, 26, 23, 27, 24};
      static constexpr uint8_t kPeriod[5] = {26, 34, 22, 30, 38};
      static constexpr uint8_t kPhase[5] = {0, 9, 15, 21, 5};

      for (size_t i = 0; i < 5; ++i) {
        const uint8_t pulse = triangleWave(tick + kPhase[i], kPeriod[i]);
        const int16_t dx = static_cast<int16_t>(triangleWave(tick + kPhase[i] * 2U, kPeriod[i] * 2U) / 86) - 1;
        const int16_t dy = static_cast<int16_t>(triangleWave(tick + kPhase[i] * 3U, kPeriod[i] + 12U) / 100) - 1;
        const int16_t fx = kBaseX[i] + dx;
        const int16_t fy = kBaseY[i] + dy;
        const uint8_t coreAlpha = static_cast<uint8_t>(70 + (pulse * 185U) / 255U);
        const uint8_t haloAlpha = static_cast<uint8_t>(pulse / 4);
        const uint16_t core = blend565(rgb565(176, 255, 72), rgb565(255, 255, 168), pulse);
        blendPixel(canvas, fx, fy, core, coreAlpha);
        blendPixel(canvas, fx - 1, fy, rgb565(132, 232, 64), haloAlpha);
        blendPixel(canvas, fx + 1, fy, rgb565(132, 232, 64), haloAlpha);
        blendPixel(canvas, fx, fy - 1, rgb565(132, 232, 64), haloAlpha);
      }

      // Soft bioluminescent pulse on the cyan mushroom at (29, 30)
      const uint8_t glow = triangleWave(tick + 7, 36);
      blendPixel(canvas, 29, 29, rgb565(78, 240, 192), static_cast<uint8_t>(24 + glow / 5));
      break;
    }

    default:
      break;
  }
}

inline void drawCodexBackdrop(uint16_t *canvas, uint8_t theme, uint32_t tick)
{
  static const uint16_t kScenes[][kWidth * kSceneHeight] PROGMEM = {
#define CODEX_SCENE(name, ...) { __VA_ARGS__ },
#include "CodexScenes.inc"
#undef CODEX_SCENE
  };
  static_assert(sizeof(kScenes) / sizeof(kScenes[0]) == DeviceConfig::kThemeCount,
                "The scene list must match the theme setting.");

  const uint8_t safeTheme = theme < DeviceConfig::kThemeCount ? theme : 0;
  const ThemeStyle &style = themeStyle(safeTheme);

  // Subtle dark ambient sky gradient across HUD region (y = 0..23)
  for (int16_t y = 0; y < kSceneY; ++y) {
    const uint8_t alpha = static_cast<uint8_t>((y * 255) / (kSceneY - 1));
    const uint16_t rowColor = blend565(style.skyTop, style.skyBottom, alpha);
    uint16_t *dst = canvas + y * kWidth;
    for (int16_t x = 0; x < kWidth; ++x) {
      dst[x] = rowColor;
    }
  }

  // Copy 32x8 handcrafted pixel-art scene into y = 24..31
  const uint16_t *scene = kScenes[safeTheme];
  for (int16_t y = 0; y < kSceneHeight; ++y) {
    uint16_t *dst = canvas + (kSceneY + y) * kWidth;
    for (int16_t x = 0; x < kWidth; ++x) {
      dst[x] = pgm_read_word(&scene[y * kWidth + x]);
    }
  }

  animateScene(canvas, safeTheme, tick);
}

}  // namespace codex_gfx
