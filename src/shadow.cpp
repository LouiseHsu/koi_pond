#include "shadow.hpp"





byte Shadow::getShadowStrength(int casterDepth, int recieverDepth){
    float gap = (recieverDepth - casterDepth) / (float)MAX_POND_DEPTH;
    return std::clamp((int)(100 - gap * 7), 30, 100);
} // TODO tune the shadows

void Shadow::begin(const int *depths, int count)
{
    shadow_mask.setColorDepth(8);
    shadow_mask.createSprite(CANVAS_W, CANVAS_H);

    bool used[MAX_POND_DEPTH + 1] = {};
    used[0] = true;  // lily pads
    for (int i = 0; i < count; i++) {
        if (depths[i] >= 0 && depths[i] <= MAX_POND_DEPTH) used[depths[i]] = true;
    }
    casterDepthCount = 0;
    for (int d = MAX_POND_DEPTH; d >= 0; d--) {
        if (used[d]) casterDepths[casterDepthCount++] = d;
    }

    for (int caster = 0; caster <= MAX_POND_DEPTH; caster++) {
        for (int reciever = 0; reciever <= MAX_POND_DEPTH; reciever++) {
            Vec2 offset = getShadowOffset(caster, reciever);
            lookBack[caster][reciever] = {(int8_t)-roundf(offset.x), (int8_t)-roundf(offset.y)};
        }
    }
}

void Shadow::drawShadows(LGFX_Sprite &canvas) {
    PondPixel *mask_buffer = (PondPixel *)shadow_mask.getBuffer();
    u_int16_t *canvas_buffer = (u_int16_t *)canvas.getBuffer();
    for (int y = 0; y < shadow_mask.height(); y++) {
        for (int x = 0; x < shadow_mask.width(); x++) {
            PondPixel& currMaskPixel = mask_buffer[y * (shadow_mask.width()) + x];
            uint8_t recieverDepth = currMaskPixel.depth;
            for (int k = 0; k < casterDepthCount; k++) {
                int i = casterDepths[k];
                if (i >= recieverDepth) continue;
                int candidate_y = y + lookBack[i][recieverDepth].y;
                int candidate_x = x + lookBack[i][recieverDepth].x;

                if (candidate_y >= shadow_mask.height() || candidate_y < 0) continue;
                if (candidate_x >= shadow_mask.width() || candidate_x < 0) continue;

                PondPixel candidate = mask_buffer[candidate_y * (shadow_mask.width()) + candidate_x];

                if (candidate.depth == i) {
                    currMaskPixel.shadowed = 1;

                    uint16_t colour = __builtin_bswap16(canvas_buffer[y * (shadow_mask.width()) + x]);

                    canvas_buffer[y * shadow_mask.width() + x] = __builtin_bswap16(lerp565(colour, CASTER_SHADOW_COLOUR, getShadowStrength(candidate.depth, recieverDepth) / 255.0f * 0.4f));
                    break;
                }
            }
        }
    }
}

void Shadow::clear() {
    PondPixel defaultPixel = {.depth = MAX_POND_DEPTH,.unused = 0, .shadowed = 0 };
    memset(shadow_mask.getBuffer(), defaultPixel.toByte(), shadow_mask.width() * shadow_mask.height()); 
}
