#pragma once
#include "vec2.hpp"
#include "colours.hpp"
#include <LovyanGFX.hpp>

class Pellet {
    public:
        Vec2 velocity = {0, 0};
        Vec2 position = {0, 0};
        bool active = false;
        int radius = 1;
        
        void draw(LGFX_Sprite &canvas);
};