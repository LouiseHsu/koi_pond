#pragma once
#include "vec2.hpp"
#include "pondConfig.hpp"
#include <LovyanGFX.hpp>
#include "colours.hpp"



class Shadow {
    public:
        static constexpr Vec3 SUNLIGHT_DIR = {1.0f, 1.0f, 1.0f};
        LGFX_Sprite shadow_mask;

        static Vec2 getShadowOffset(int casterDepth, int recieverDepth);
        static byte getShadowStrength(int casterDepth, int recieverDepth);
        void begin();
        void drawShadows(LGFX_Sprite &canvas);
        void clear();
    private:

};