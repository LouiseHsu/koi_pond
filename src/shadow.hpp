#pragma once
#include "vec2.hpp"
#include "pondConfig.hpp"
#include <LovyanGFX.hpp>
#include "colours.hpp"

struct PixelOffset { int8_t x, y; };

class Shadow {
    public:
        static constexpr Vec3 SUNLIGHT_DIR = {0.8f, 0.8f, 1.0f};
        LGFX_Sprite shadow_mask;
        LGFX_Sprite sun_mask;
        Vec2i shiftFromSun[MAX_POND_DEPTH + 1];
        uint8_t shadowAlpha[MAX_POND_DEPTH + 1];

        static float getShadowStrength(int casterDepth, int recieverDepth);
        // depths: the koi depths (pads at 0 are added automatically). Repeats are fine.
        void begin();
        // void drawShadows(LGFX_Sprite &canvas);
        void clearShadows();
        void clearSun();
        void shadeFish(LGFX_Sprite &canvas, BoundingBox box, uint8_t depth);
        void shadeFloor(LGFX_Sprite &canvas);

        static Vec2 getShadowOffset(int casterDepth, int recieverDepth) {
            int z_offset = recieverDepth - casterDepth;
            float z_scale = z_offset / SUNLIGHT_DIR.z;
            return Vec2(z_scale * SUNLIGHT_DIR.x, z_scale * SUNLIGHT_DIR.y);
        }

    private:

};

struct PondPixel {
  uint8_t depth    : 4;   // 4 bits
  uint8_t unused   : 3;
  uint8_t shadowed : 1;   // 1 bit

  // The whole byte as a plain number, for drawing calls that want a "colour".
  uint8_t toByte() const { uint8_t b; memcpy(&b, this, 1); return b; }
};