#include "shadow.hpp"

Vec2 Shadow::getShadowOffset(int casterDepth, int recieverDepth) {
    int z_offset = recieverDepth - casterDepth;
    float scale_z = height / SUNLIGHT_DIR.z;
}

void Shadow::begin()
{
    shadow_mask = LGFX_Sprite();
    shadow_mask.setColorDepth(16);
    shadow_mask.createSprite(CANVAS_W, CANVAS_H);
}