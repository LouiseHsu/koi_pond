#include "shadow.hpp"

Vec2 Shadow::getShadowOffset(int casterDepth, int recieverDepth) {
    int z_offset = recieverDepth - casterDepth;
    float z_scale = z_offset / SUNLIGHT_DIR.z;
    return Vec2(z_scale * SUNLIGHT_DIR.x, z_scale * SUNLIGHT_DIR.y);
}

byte Shadow::getShadowStrength(int casterDepth, int recieverDepth){
    float gap = (recieverDepth - casterDepth) / (float)MAX_POND_DEPTH;
    return std::clamp((int)(200 - gap * 120), 10, 250);
}

void Shadow::begin()
{
    shadow_mask.setColorDepth(8);
    shadow_mask.createSprite(CANVAS_W, CANVAS_H);
}



void Shadow::drawShadows(LGFX_Sprite &canvas) {
    uint8_t *mask_buffer = (uint8_t *)shadow_mask.getBuffer();
    for (int y = 0; y < shadow_mask.height(); y++) {
        for (int x = 0; x < shadow_mask.width(); x++) {
            uint8_t currMaskPixel = mask_buffer[y * (shadow_mask.width()) + x];
            if (currMaskPixel > 0) {
                canvas.drawPixel(x, y, lerp565(POND_COLOUR, POND_SHADOW_COLOUR, currMaskPixel / 255.0f));
            }
        }
    }
}

void Shadow::clear() {
    shadow_mask.clear();
}
