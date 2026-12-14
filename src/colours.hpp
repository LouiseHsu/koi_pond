#pragma once
#include <LovyanGFX.hpp>

constexpr uint16_t lerp565(uint16_t a, uint16_t b, float t) {
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  int r = ar + (br - ar) * t;
  int g = ag + (bg - ag) * t;
  int bl = ab + (bb - ab) * t;
  return (r << 11) | (g << 5) | bl;
}

constexpr uint16_t lerp565fast(uint16_t a, uint16_t b, uint8_t alpha) {
  int ar = (a >> 11) & 31, ag = (a >> 5) & 63, ab = a & 31;
  int br = (b >> 11) & 31, bg = (b >> 5) & 63, bb = b & 31;
  int r = ar + (((br - ar) * alpha) >> 8);
  int g = ag + (((bg - ag) * alpha) >> 8);
  int bl = ab + (((bb - ab) * alpha) >> 8);
  return (r << 11) | (g << 5) | bl;
}

// constexpr uint16_t POND_COLOUR   = lgfx::color565(140, 210, 255);
// constexpr uint16_t POND_COLOUR = lgfx::color565(48, 225, 185);
// constexpr uint16_t POND_COLOUR = lgfx::color565(77, 155, 230);
// constexpr uint16_t LIGHT_POND_COLOUR = lgfx::color565(143, 211, 255);
constexpr uint16_t POND_COLOUR = lgfx::color565(14, 175, 155);
constexpr uint16_t LIGHT_POND_COLOUR = lgfx::color565(143, 248, 226);

constexpr uint16_t SHADOW_COLOUR = lgfx::color565(84, 126, 153);

constexpr uint16_t BLACKLIST_COLOUR = lgfx::color565(168, 132, 243);
constexpr uint16_t POND_SHADOW_COLOUR = lerp565(POND_COLOUR, SHADOW_COLOUR, 0.5f);

constexpr uint16_t CASTER_SHADOW_COLOUR = lgfx::color565(21, 32, 38);