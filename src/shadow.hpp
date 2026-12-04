#pragma once
#include "vec2.hpp"
#include "pondConfig.hpp"
#include <LovyanGFX.hpp>
#include "colours.hpp"

struct PixelOffset { int8_t x, y; };

class Shadow {
    public:
        static constexpr Vec3 SUNLIGHT_DIR = {1.0f, 1.0f, 1.0f};
        LGFX_Sprite shadow_mask;

        static byte getShadowStrength(int casterDepth, int recieverDepth);
        // depths: the koi depths (pads at 0 are added automatically). Repeats are fine.
        void begin(const int *depths, int count);
        void drawShadows(LGFX_Sprite &canvas);
        void clear();

        static Vec2 getShadowOffset(int casterDepth, int recieverDepth) {
            int z_offset = recieverDepth - casterDepth;
            float z_scale = z_offset / SUNLIGHT_DIR.z;
            return Vec2(z_scale * SUNLIGHT_DIR.x, z_scale * SUNLIGHT_DIR.y);
        }

    private:
        PixelOffset lookBack[MAX_POND_DEPTH + 1][MAX_POND_DEPTH + 1];

        int casterDepths[MAX_POND_DEPTH + 1];
        int casterDepthCount = 0;
};

struct PondPixel {
  uint8_t depth    : 4;   // 4 bits
  uint8_t unused   : 3;
  uint8_t shadowed : 1;   // 1 bit

  // The whole byte as a plain number, for drawing calls that want a "colour".
  uint8_t toByte() const { uint8_t b; memcpy(&b, this, 1); return b; }
};