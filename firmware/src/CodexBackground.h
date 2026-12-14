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
    // 5: 霓虹赛博 — cyberpunk violet-navy
    {rgb565(8, 4, 22), rgb565(20, 9, 44), rgb565(255, 112, 222), rgb565(126, 214, 240),
     rgb565(26, 16, 54), rgb565(58, 32, 96), rgb565(82, 238, 255)},
    // 6: 樱花神社 — twilight sakura plum
    {rgb565(14, 6, 20), rgb565(34, 14, 44), rgb565(255, 174, 214), rgb565(210, 154, 186),
     rgb565(42, 20, 50), rgb565(78, 38, 86), rgb565(255, 198, 226)},
    // 7: 极光雪夜 — arctic aurora teal
    {rgb565(3, 10, 20), rgb565(6, 24, 38), rgb565(104, 255, 210), rgb565(146, 196, 224),
     rgb565(12, 34, 52), rgb565(28, 66, 88), rgb565(180, 240, 255)},
    // 8: 星际飞船 — deep cosmos obsidian
    {rgb565(4, 3, 16), rgb565(12, 7, 32), rgb565(198, 174, 255), rgb565(150, 168, 214),
     rgb565(20, 16, 48), rgb565(46, 38, 92), rgb565(232, 238, 255)},
    // 9: 冬日壁炉 — cozy hearth espresso
    {rgb565(16, 7, 4), rgb565(40, 17, 9), rgb565(255, 194, 116), rgb565(206, 152, 118),
     rgb565(48, 22, 12), rgb565(88, 42, 22), rgb565(255, 212, 128)},
    // 10: 雨夜灯塔 — stormy coastal slate-teal
    {rgb565(3, 10, 18), rgb565(8, 24, 42), rgb565(132, 224, 255), rgb565(136, 182, 210),
     rgb565(12, 32, 52), rgb565(28, 60, 88), rgb565(255, 232, 128)},
    // 11: 沙漠绿洲 — starry desert dusk
    {rgb565(14, 8, 22), rgb565(42, 22, 32), rgb565(255, 212, 124), rgb565(212, 166, 126),
     rgb565(44, 24, 34), rgb565(84, 48, 52), rgb565(255, 236, 180)},
    // 12: 竹林灯影 — serene bamboo jade
    {rgb565(3, 13, 9), rgb565(8, 30, 20), rgb565(148, 242, 184), rgb565(136, 194, 162),
     rgb565(12, 38, 26), rgb565(28, 68, 48), rgb565(255, 214, 108)},
    // 13: 熔岩火山 — volcanic obsidian crimson
    {rgb565(16, 5, 6), rgb565(44, 12, 12), rgb565(255, 154, 86), rgb565(214, 134, 116),
     rgb565(50, 16, 16), rgb565(94, 32, 26), rgb565(255, 210, 96)},
    // 14: 蒸汽列车 — twilight express indigo
    {rgb565(7, 8, 22), rgb565(16, 20, 48), rgb565(255, 224, 138), rgb565(154, 174, 216),
     rgb565(20, 24, 54), rgb565(44, 52, 96), rgb565(255, 240, 184)},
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

    case 5: {
      // 霓虹赛博: pulsing neon beacons + flying cyber spinner car + street shimmer
      const uint8_t pinkPulse = triangleWave(tick, 22);
      const uint8_t cyanPulse = triangleWave(tick + 11, 26);
      putPixel(canvas, 4, 24, blend565(rgb565(140, 20, 48), rgb565(255, 76, 120), pinkPulse));
      putPixel(canvas, 17, 24, blend565(rgb565(20, 128, 164), rgb565(120, 252, 255), cyanPulse));
      putPixel(canvas, 27, 24, blend565(rgb565(140, 24, 118), rgb565(255, 92, 226), pinkPulse));

      // Flying spinner car zipping left-to-right at y = 23 with magenta trail
      const int16_t carX = static_cast<int16_t>((tick % 44U)) - 6;
      blendPixel(canvas, carX - 2, 23, rgb565(255, 56, 200), 90);
      blendPixel(canvas, carX - 1, 23, rgb565(255, 76, 212), 185);
      putPixel(canvas, carX, 23, rgb565(200, 248, 255));
      putPixel(canvas, carX + 1, 23, rgb565(72, 244, 255));

      // Wet street neon reflection shimmer on y = 31
      const uint8_t shim = static_cast<uint8_t>(60 + pinkPulse / 2);
      blendPixel(canvas, 11, 31, rgb565(255, 72, 210), shim);
      blendPixel(canvas, 12, 31, rgb565(255, 72, 210), shim);
      blendPixel(canvas, 17, 31, rgb565(64, 238, 255), static_cast<uint8_t>(60 + cyanPulse / 2));
      break;
    }

    case 6: {
      // 樱花神社: gently drifting sakura petals + warm flickering stone lantern
      static constexpr uint8_t kPetalStartX[5] = {2, 9, 16, 23, 29};
      static constexpr uint8_t kPetalPhase[5] = {0, 13, 27, 7, 19};
      static constexpr uint8_t kPetalSpeed[5] = {3, 4, 3, 5, 4};

      for (size_t i = 0; i < 5; ++i) {
        const uint32_t step = (tick + kPetalPhase[i]) / kPetalSpeed[i];
        const int16_t py = 22 + static_cast<int16_t>(step % 9U);
        const int16_t px = static_cast<int16_t>((kPetalStartX[i] + (step / 2U) + ((step % 2U) ? 1U : 0U)) % 32U);
        const uint16_t petalCol = (i % 2U == 0) ? rgb565(255, 198, 224) : rgb565(255, 136, 188);
        blendPixel(canvas, px, py, petalCol, 220);
      }

      // Warm stone lantern glow at (24, 28)
      const uint8_t flame = triangleWave(tick, 18);
      const uint16_t light = blend565(rgb565(255, 164, 48), rgb565(255, 236, 140), flame);
      putPixel(canvas, 24, 28, light);
      blendPixel(canvas, 23, 28, rgb565(255, 180, 72), static_cast<uint8_t>(38 + flame / 5));
      blendPixel(canvas, 25, 28, rgb565(255, 180, 72), static_cast<uint8_t>(38 + flame / 5));
      break;
    }

    case 7: {
      // 极光雪夜: rippling emerald-cyan-violet aurora curtains + drifting snow + cozy cabin glow
      for (int16_t x = 0; x < kWidth; ++x) {
        const uint8_t w1 = triangleWave(tick + static_cast<uint32_t>(x) * 2U, 36);
        const uint8_t w2 = triangleWave(tick * 2U + static_cast<uint32_t>(x) * 3U, 48);
        const uint16_t auroraCol = blend565(rgb565(46, 255, 178), rgb565(156, 92, 255), w2);
        const uint8_t aTop = static_cast<uint8_t>(w1 / 4);
        const uint8_t aMid = static_cast<uint8_t>(w1 / 2);
        blendPixel(canvas, x, 22, auroraCol, aTop);
        blendPixel(canvas, x, 23, auroraCol, aMid);
        blendPixel(canvas, x, 24, auroraCol, static_cast<uint8_t>(aMid * 3U / 4U));
      }

      // 4 soft drifting snowflakes
      static constexpr uint8_t kSnowX[4] = {3, 12, 21, 29};
      static constexpr uint8_t kSnowPhase[4] = {0, 11, 23, 5};
      for (size_t i = 0; i < 4; ++i) {
        const uint32_t s = (tick + kSnowPhase[i]) / 4U;
        const int16_t sy = 22 + static_cast<int16_t>(s % 9U);
        const int16_t sx = static_cast<int16_t>((kSnowX[i] + ((s / 2U) % 2U)) % 32U);
        blendPixel(canvas, sx, sy, rgb565(234, 246, 255), 185);
      }

      // Cozy cabin window flicker at (13..14, 29)
      const uint8_t glow = triangleWave(tick, 20);
      const uint16_t win = blend565(rgb565(255, 168, 44), rgb565(255, 232, 132), glow);
      putPixel(canvas, 13, 29, win);
      putPixel(canvas, 14, 29, win);
      break;
    }

    case 8: {
      // 星际飞船: cruising pixel rocket with flickering thruster + periodic shooting star
      const int16_t shipX = static_cast<int16_t>((tick / 2U) % 44U) - 8;
      const int16_t shipY = 26 + ((tick / 10U) % 2U == 0 ? 0 : 1);
      // Thruster flame
      const uint8_t flame = triangleWave(tick, 8);
      putPixel(canvas, shipX - 2, shipY, blend565(rgb565(255, 84, 32), rgb565(255, 226, 96), flame));
      if (flame > 110) {
        blendPixel(canvas, shipX - 3, shipY, rgb565(255, 120, 40), 140);
      }
      // Rocket hull & cyan cockpit
      putPixel(canvas, shipX - 1, shipY - 1, rgb565(232, 82, 108));
      putPixel(canvas, shipX - 1, shipY + 1, rgb565(232, 82, 108));
      putPixel(canvas, shipX - 1, shipY, rgb565(212, 224, 242));
      putPixel(canvas, shipX, shipY, rgb565(96, 244, 255));
      putPixel(canvas, shipX + 1, shipY, rgb565(244, 248, 255));
      putPixel(canvas, shipX + 2, shipY, rgb565(255, 204, 112));

      // Periodic shooting star streaking across y = 22..23
      const uint32_t meteorCycle = tick % 56U;
      if (meteorCycle < 12U) {
        const int16_t mx = 28 - static_cast<int16_t>(meteorCycle) * 2;
        const int16_t my = 22 + static_cast<int16_t>(meteorCycle / 6U);
        putPixel(canvas, mx, my, rgb565(255, 255, 255));
        blendPixel(canvas, mx + 1, my, rgb565(180, 212, 255), 170);
        blendPixel(canvas, mx + 2, my, rgb565(132, 152, 255), 90);
      }

      // Twinkling distant stars
      blendPixel(canvas, 1, 24, rgb565(255, 255, 255), static_cast<uint8_t>(110 + triangleWave(tick, 24) / 2));
      blendPixel(canvas, 23, 24, rgb565(180, 224, 255), static_cast<uint8_t>(90 + triangleWave(tick + 13, 30) / 2));
      break;
    }

    case 9: {
      // 冬日壁炉: dancing multi-layered fireplace flames + rising glowing embers
      const uint8_t f1 = triangleWave(tick, 10);
      const uint8_t f2 = triangleWave(tick + 4, 14);
      const uint8_t f3 = triangleWave(tick + 7, 12);

      // Clear inner hearth flame region before redrawing organic tongues
      for (int16_t y = 26; y <= 29; ++y) {
        for (int16_t x = 11; x <= 20; ++x) {
          putPixel(canvas, x, y, rgb565(24, 10, 6));
        }
      }

      // Base crimson/orange glow & dancing flame columns (x = 12..19)
      static constexpr uint8_t kBaseHeight[8] = {1, 2, 3, 4, 4, 3, 2, 1};
      for (int16_t i = 0; i < 8; ++i) {
        const int16_t x = 12 + i;
        const uint8_t wave = (i % 3 == 0) ? f1 : ((i % 3 == 1) ? f2 : f3);
        const int16_t h = kBaseHeight[i] + (wave > 165 ? 1 : (wave < 65 && kBaseHeight[i] > 1 ? -1 : 0));
        for (int16_t dy = 0; dy < h; ++dy) {
          const int16_t y = 29 - dy;
          uint16_t col = rgb565(212, 48, 20);
          if (dy == 0 && i >= 2 && i <= 5) {
            col = blend565(rgb565(255, 214, 72), rgb565(255, 252, 204), wave);
          } else if (dy <= 1 && i >= 1 && i <= 6) {
            col = blend565(rgb565(255, 116, 24), rgb565(255, 212, 68), wave);
          } else {
            col = blend565(rgb565(198, 42, 18), rgb565(255, 136, 32), wave);
          }
          putPixel(canvas, x, y, col);
        }
      }

      // Tiny rising warm sparks drifting up above the fireplace (y = 22..25)
      for (size_t i = 0; i < 3; ++i) {
        const uint32_t s = (tick + i * 9U) / 3U;
        const int16_t sy = 25 - static_cast<int16_t>(s % 4U);
        const int16_t sx = 13 + static_cast<int16_t>((i * 3U + (s % 2U)) % 6U);
        const uint8_t alpha = static_cast<uint8_t>(220 - (25 - sy) * 52);
        blendPixel(canvas, sx, sy, rgb565(255, 186, 68), alpha);
      }

      // Subtle warm firelight pulse on surrounding mantle bricks
      const uint8_t warmth = static_cast<uint8_t>(26 + f2 / 7);
      for (int16_t x = 10; x <= 21; ++x) {
        blendPixel(canvas, x, 24, rgb565(255, 132, 40), warmth);
      }
      break;
    }

    case 10: {
      // 雨夜灯塔: sweeping golden searchlight beam + falling rain + rolling sea foam
      const uint8_t sweep = triangleWave(tick, 44);
      const int16_t beamLen = 5 + static_cast<int16_t>((sweep * 18U) / 255U);
      const uint16_t beamCol = rgb565(255, 232, 118);
      putPixel(canvas, 6, 25, blend565(rgb565(255, 200, 64), rgb565(255, 255, 210), sweep));
      for (int16_t d = 1; d <= beamLen; ++d) {
        const int16_t bx = 6 + d;
        const uint8_t fade = static_cast<uint8_t>(180U * (beamLen + 1 - d) / (beamLen + 1));
        blendPixel(canvas, bx, 25, beamCol, fade);
        if (d >= 4) {
          blendPixel(canvas, bx, 24, beamCol, fade / 2);
          blendPixel(canvas, bx, 26, beamCol, fade / 3);
        }
      }

      // Diagonal rain drops across y = 22..29
      static constexpr uint8_t kRainX[5] = {2, 11, 18, 24, 30};
      static constexpr uint8_t kRainPhase[5] = {0, 3, 7, 11, 5};
      for (size_t i = 0; i < 5; ++i) {
        const uint32_t s = (tick + kRainPhase[i]) % 8U;
        const int16_t ry = 22 + static_cast<int16_t>(s);
        const int16_t rx = static_cast<int16_t>((kRainX[i] + 32U - (s / 2U)) % 32U);
        blendPixel(canvas, rx, ry, rgb565(132, 206, 248), 150);
      }

      // Gently rolling ocean foam crests on y = 29 (x = 11..30)
      const uint32_t waveOff = (tick / 3U) % 7U;
      for (int16_t x = 11; x < kWidth - 1; ++x) {
        const uint32_t p = (static_cast<uint32_t>(x) + waveOff) % 7U;
        putPixel(canvas, x, 29, p < 2U ? rgb565(140, 216, 248) : rgb565(16, 62, 98));
      }
      break;
    }

    case 11: {
      // 沙漠绿洲: shimmering turquoise oasis ripples + twinkling desert night stars
      const uint8_t shimmer = triangleWave(tick, 24);
      const int16_t glintX = 20 + static_cast<int16_t>((tick / 4U) % 5U);
      blendPixel(canvas, glintX, 30, rgb565(180, 255, 255), static_cast<uint8_t>(110 + shimmer / 2));
      blendPixel(canvas, 20 + ((glintX + 2) % 5), 31, rgb565(76, 224, 236), static_cast<uint8_t>(70 + shimmer / 3));

      // Twinkling desert stars above the pyramids
      blendPixel(canvas, 2, 22, rgb565(255, 240, 196), static_cast<uint8_t>(70 + triangleWave(tick, 28) / 2));
      blendPixel(canvas, 15, 23, rgb565(255, 234, 178), static_cast<uint8_t>(60 + triangleWave(tick + 11, 34) / 2));
      blendPixel(canvas, 27, 22, rgb565(255, 246, 210), static_cast<uint8_t>(80 + triangleWave(tick + 19, 26) / 2));

      // Subtle warm golden glow kissing the pyramid peak (6, 25)
      blendPixel(canvas, 6, 24, rgb565(255, 192, 96), static_cast<uint8_t>(24 + shimmer / 7));
      break;
    }

    case 12: {
      // 竹林灯影: warm breathing paper lanterns + drifting bamboo leaves + pond lantern reflection
      const uint8_t p1 = triangleWave(tick, 26);
      const uint8_t p2 = triangleWave(tick + 13, 30);
      const uint16_t core1 = blend565(rgb565(255, 168, 48), rgb565(255, 242, 150), p1);
      const uint16_t core2 = blend565(rgb565(255, 168, 48), rgb565(255, 242, 150), p2);
      putPixel(canvas, 11, 26, core1);
      putPixel(canvas, 18, 26, core2);
      blendPixel(canvas, 11, 24, rgb565(255, 112, 68), static_cast<uint8_t>(36 + p1 / 5));
      blendPixel(canvas, 18, 24, rgb565(255, 112, 68), static_cast<uint8_t>(36 + p2 / 5));
      // Warm reflection shimmer in the pond below the bridge
      blendPixel(canvas, 12, 30, rgb565(255, 148, 72), static_cast<uint8_t>(35 + p1 / 5));
      blendPixel(canvas, 17, 30, rgb565(255, 148, 72), static_cast<uint8_t>(35 + p2 / 5));

      // 3 gently drifting jade bamboo leaves
      static constexpr uint8_t kLeafX[3] = {5, 14, 24};
      static constexpr uint8_t kLeafPhase[3] = {0, 11, 23};
      for (size_t i = 0; i < 3; ++i) {
        const uint32_t s = (tick + kLeafPhase[i]) / 4U;
        const int16_t ly = 22 + static_cast<int16_t>(s % 8U);
        const int16_t lx = static_cast<int16_t>((kLeafX[i] + (s / 2U)) % 32U);
        blendPixel(canvas, lx, ly, rgb565(116, 236, 154), 185);
      }
      break;
    }

    case 13: {
      // 熔岩火山: pulsing molten crater + erupting lava sparks + flowing magma pulse
      const uint8_t surge = triangleWave(tick, 16);
      const uint16_t hot = blend565(rgb565(255, 120, 24), rgb565(255, 244, 128), surge);
      putPixel(canvas, 16, 25, hot);
      putPixel(canvas, 17, 25, hot);
      blendPixel(canvas, 16, 24, rgb565(255, 196, 68), static_cast<uint8_t>(110 + surge / 2));
      blendPixel(canvas, 17, 24, rgb565(255, 196, 68), static_cast<uint8_t>(110 + surge / 2));

      // Erupting glowing sparks shooting up from crater (x=14..19, y=22..24)
      for (size_t i = 0; i < 4; ++i) {
        const uint32_t s = (tick + i * 7U) / 2U;
        const int16_t step = static_cast<int16_t>(s % 5U);
        const int16_t sy = 24 - (step < 3 ? step : (4 - step));
        const int16_t sx = 16 + static_cast<int16_t>(i < 2 ? -step : step);
        const uint8_t alpha = static_cast<uint8_t>(230 - step * 42);
        blendPixel(canvas, sx, sy, i % 2 == 0 ? rgb565(255, 224, 88) : rgb565(255, 96, 32), alpha);
      }

      // Flowing pulse along magma stream & lava lake at bottom
      const int16_t flowRow = 26 + static_cast<int16_t>((tick / 3U) % 5U);
      const int16_t flowX = 16 - static_cast<int16_t>((flowRow - 26) / 2);
      blendPixel(canvas, flowX, flowRow, rgb565(255, 232, 96), 190);
      blendPixel(canvas, 14 + static_cast<int16_t>((tick / 2U) % 5U), 31, rgb565(255, 220, 84), 160);
      break;
    }

    case 14: {
      // 蒸汽列车: illuminated steam locomotive + passenger cars cruising across viaduct + rising steam puffs
      const int16_t headX = static_cast<int16_t>((tick / 2U) % 52U) - 8;
      // Headlight beam ahead of locomotive
      blendPixel(canvas, headX + 1, 27, rgb565(255, 240, 148), 210);
      blendPixel(canvas, headX + 2, 27, rgb565(255, 224, 112), 130);
      blendPixel(canvas, headX + 3, 27, rgb565(255, 200, 88), 65);

      // Locomotive (headX-3 .. headX, y=26..27)
      putPixel(canvas, headX, 27, rgb565(255, 236, 132));       // headlight lamp
      putPixel(canvas, headX - 1, 27, rgb565(44, 52, 74));      // boiler
      putPixel(canvas, headX - 2, 27, rgb565(44, 52, 74));      // boiler
      putPixel(canvas, headX - 1, 26, rgb565(76, 86, 116));     // smokestack
      putPixel(canvas, headX - 3, 26, rgb565(186, 54, 62));     // cab roof
      putPixel(canvas, headX - 3, 27, rgb565(255, 198, 72));    // warm cab window

      // Two lit passenger carriages trailing behind
      for (int16_t car = 0; car < 2; ++car) {
        const int16_t cx = headX - 5 - car * 5;
        for (int16_t dx = 0; dx < 4; ++dx) {
          putPixel(canvas, cx - dx, 26, rgb565(64, 78, 118));
          const bool isWin = (dx == 1 || dx == 2);
          putPixel(canvas, cx - dx, 27, isWin ? rgb565(255, 212, 92) : rgb565(42, 52, 80));
        }
      }
      // Red caboose taillight
      putPixel(canvas, headX - 14, 27, rgb565(255, 58, 72));

      // Fluffy white pixel steam puffs trailing upward from smokestack (headX - 1, 26)
      for (int16_t p = 0; p < 4; ++p) {
        const int16_t px = headX - 1 - p * 2 - static_cast<int16_t>((tick / 3U) % 2U);
        const int16_t py = 25 - (p < 3 ? p : 3);
        const uint8_t alpha = static_cast<uint8_t>(200 - p * 46);
        blendPixel(canvas, px, py, rgb565(214, 228, 248), alpha);
        if (p >= 1) {
          blendPixel(canvas, px - 1, py, rgb565(180, 200, 232), alpha / 2);
        }
      }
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
