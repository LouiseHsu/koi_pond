#include "shadow.hpp"

float Shadow::getShadowStrength(int casterDepth, int recieverDepth) {
  float gap = (recieverDepth - casterDepth) / (float)MAX_POND_DEPTH;
  constexpr float maxStrength = 0.40f; // closest shadow
  constexpr float minStrength = 0.10f; // furthest shadow
  return maxStrength - gap * (maxStrength - minStrength);
} // TODO tune the shadows

void Shadow::begin() {
  scene_depth.setColorDepth(8);
  scene_depth.createSprite(CANVAS_W, CANVAS_H);

  Vec2 maxOff = getShadowOffset(0, MAX_POND_DEPTH);

  shadow_map.setColorDepth(8);
  shadow_map.createSprite(CANVAS_W + lroundf(maxOff.x), CANVAS_H + lroundf(maxOff.y));

  for (int i = 0; i < MAX_POND_DEPTH + 1; i++) {
    shiftFromSun[i] = toVec2i(getShadowOffset(i, MAX_POND_DEPTH));
    shadowAlpha[i] = getShadowStrength(0, i) * 255;
  }

  // maybe precompute offsets
}

void Shadow::shadeFish(LGFX_Sprite &canvas, BoundingBox box, uint8_t depth) {
  PondPixel *shadow_mask_buffer = (PondPixel *)scene_depth.getBuffer();
  uint8_t *sun_mask_buffer = (uint8_t *)shadow_map.getBuffer();
  u_int16_t *canvas_buffer = (u_int16_t *)canvas.getBuffer();
  auto [offX, offY] = shiftFromSun[depth];

  int visibleMinX = std::max(box.minX, 0);
  int visibleMinY = std::max(box.minY, 0);
  int visibleMaxX = std::min(box.maxX, CANVAS_W - 1);
  int visibleMaxY = std::min(box.maxY, CANVAS_H - 1);

  for (int y = visibleMinY; y <= visibleMaxY; y++) {
    for (int x = visibleMinX; x <= visibleMaxX; x++) {
      PondPixel &shadow_pixel = shadow_mask_buffer[y * scene_depth.width() + x];
      if (shadow_pixel.depth != depth) continue; // the shadow at this pixel is not for this fish/this level
      if (shadow_pixel.shadowed == 1) continue;  // we already processed this pixel for another same-depth fish

      auto casterDepth = sun_mask_buffer[(y + offY) * shadow_map.width() + x + offX];
      if (casterDepth != 255) {
        uint16_t colour = __builtin_bswap16(canvas_buffer[y * (scene_depth.width()) + x]);
        canvas_buffer[y * scene_depth.width() + x] =
            __builtin_bswap16(lerp565fast(colour, CASTER_SHADOW_COLOUR, shadowAlpha[depth - casterDepth]));
        shadow_pixel.shadowed = 1;
      }
    }
  }
}

void Shadow::shadeFloor(LGFX_Sprite &canvas) {
  PondPixel *shadow_mask_buffer = (PondPixel *)scene_depth.getBuffer();
  uint8_t *sun_mask_buffer = (uint8_t *)shadow_map.getBuffer();
  u_int16_t *canvas_buffer = (u_int16_t *)canvas.getBuffer();

  for (int y = 0; y < canvas.height(); y++) {
    for (int x = 0; x < canvas.width(); x++) {
      PondPixel &shadow_pixel = shadow_mask_buffer[y * scene_depth.width() + x];
      if (shadow_pixel.depth != MAX_POND_DEPTH) continue;
      auto casterDepth = sun_mask_buffer[y * shadow_map.width() + x];
      if (casterDepth != 255) {
        uint16_t colour = __builtin_bswap16(canvas_buffer[y * (scene_depth.width()) + x]);
        canvas_buffer[y * scene_depth.width() + x] =
            __builtin_bswap16(lerp565fast(colour, CASTER_SHADOW_COLOUR, shadowAlpha[MAX_POND_DEPTH - casterDepth]));
        shadow_pixel.shadowed = 1;
      }
    }
  }
}

void Shadow::clearShadows() {
  memset(shadow_map.getBuffer(), 255, shadow_map.width() * shadow_map.height());
}

void Shadow::clearSceneDepths() {
  PondPixel defaultPixel = {.depth = MAX_POND_DEPTH, .unused = 0, .shadowed = 0};
  memset(scene_depth.getBuffer(), defaultPixel.toByte(), scene_depth.width() * scene_depth.height());
}
