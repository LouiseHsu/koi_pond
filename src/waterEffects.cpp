#include "waterEffects.hpp"
#include "colours.hpp"
#include "caustic_tile_tga.h"
#include "lilypads.h"
#include "shadow.hpp"
#include "koi.hpp"
#include "shadow.hpp"

static constexpr uint16_t SOFT_CAUSTIC_COLOUR = lerp565(POND_COLOUR, LIGHT_POND_COLOUR, WaterEffects::SOFT_CAUSTIC_AMOUNT);
static constexpr uint16_t BRIGHT_CAUSTIC_COLOUR = lerp565(POND_COLOUR, LIGHT_POND_COLOUR, WaterEffects::BRIGHT_CAUSTIC_AMOUNT);

bool isPointInCircle(Vec2 point, Vec2 center, float radius) {
  float dx = point.x - center.x;
  float dy = point.y - center.y;

  float distanceSquared = (dx * dx) + (dy * dy);
  float radiusSquared = radius * radius;

  // Use <= to include the edge, or < for strictly inside
  return distanceSquared <= radiusSquared;
}

// =============================================================================
// Setup
// =============================================================================

void WaterEffects::begin() {
  const char *err;
  causticTexture.loadTga(caustic_tile_tga, caustic_tile_tga_len, err);

  tile.setColorDepth(16);
  tile.createSprite(causticTexture.width(), causticTexture.height()); // match the texture size
  copyTextureToSprite(causticTexture, tile);

  beginLilyPads();
}

void WaterEffects::beginLilyPads() {
  for (int i = 0; i < NUM_LILYPADS; i++) {
    const char *err;
    if (!lilypadsTextures[i].loadTga(LILYPADS[i].data, LILYPADS[i].length, err)) {
      Serial.printf("%s: %s\n", LILYPADS[i].name, err);
    }
  }
  for (int i = 0; i < NUM_LILYPADS; i++) {
    lilypads[i].texture = &lilypadsTextures[i];
    lilypads[i].wanderSpeedX = random(0, 40) * 0.1f;
    lilypads[i].wanderSpeedY = random(0, 40) * 0.1f;

    int textureHeight = lilypads[i].texture->height();
    int textureWidth = lilypads[i].texture->width();
    lilypads[i].homePosition =
        Vec2{random(textureWidth, CANVAS_W - textureWidth), random(textureHeight, CANVAS_H - textureHeight)};
    lilypads[i].position = lilypads[i].homePosition;
  }
}

void WaterEffects::copyTextureToSprite(const SpriteLoader &texture, LGFX_Sprite &target) {
  for (int row = 0; row < texture.height(); row++) {
    for (int column = 0; column < texture.width(); column++) {
      uint16_t colour = texture.isOpaque(row, column) ? texture.colourAt(row, column) : BLACKLIST_COLOUR;
      target.drawPixel(column, row, colour);
    }
  }
}

// =============================================================================
// Ripples
// =============================================================================

void WaterEffects::startRippleAt(int canvas_x, int canvas_y, int16_t strength) {
  // pass in canvas coords, convert to water coords
  int16_t (*cur)[WATER_H] = water[now];

  int x = std::clamp(canvas_x / 2, 1, WATER_W - 2);
  int y = std::clamp(canvas_y / 2, 1, WATER_H - 2);
  cur[x][y] += strength;
  cur[x + 1][y] += strength / 2;
  cur[x - 1][y] += strength / 2;
  cur[x][y + 1] += strength / 2;
  cur[x][y - 1] += strength / 2;
  cur[x + 1][y + 1] += strength / 4;
  cur[x - 1][y - 1] += strength / 4;
  cur[x + 1][y - 1] += strength / 4;
  cur[x - 1][y + 1] += strength / 4;
}

void WaterEffects::updateRipples() {
  int16_t (*cur)[WATER_H] = water[now];
  int16_t (*prev)[WATER_H] = water[1 - now];
  for (int y = 0; y < WATER_H; y++) {
    for (int x = 0; x < WATER_W; x++) {
      // lol
      int up = y > 0 ? cur[x][y - 1] : 0;
      int down = y < (WATER_H - 1) ? cur[x][y + 1] : 0;
      int left = x > 0 ? cur[x - 1][y] : 0;
      int right = x < (WATER_W - 1) ? cur[x + 1][y] : 0;
      int upleft = y > 0 && x > 0 ? cur[x - 1][y - 1] : 0;
      int downright = x < (WATER_W - 1) && y < (WATER_H - 1) ? cur[x + 1][y + 1] : 0;
      int downleft = y < (WATER_H - 1) && x > 0 ? cur[x - 1][y + 1] : 0;
      int upright = y > 0 && x < (WATER_W - 1) ? cur[x + 1][y - 1] : 0;

      constexpr int borderThickness = 3;
      int val = (left + right + up + down + upleft + downright + downleft + upright) / 4 - prev[x][y];
      int damp = val / 32;
      if (damp == 0 && val != 0) damp = (val > 0) ? 1 : -1;
      val -= damp;

      if (x < borderThickness || x >= WATER_W - borderThickness || y < borderThickness ||
          y >= WATER_H - borderThickness) {
        int dist = std::min({x, WATER_W - 1 - x, y, WATER_H - 1 - y});
        val = (int)(val * (dist * (0.1f / borderThickness) + 0.9f));
      }
      prev[x][y] = val;
    }
  }
  now = 1 - now;
}

void WaterEffects::slopeAt(int x, int y, int &slopeX, int &slopeY) {
  int16_t (*cur)[WATER_H] = water[now];
  x = std::clamp(x, 0, WATER_W - 1);
  y = std::clamp(y, 0, WATER_H - 1);
  slopeX = cur[std::min(x + 1, WATER_W - 1)][y] - cur[std::max(x - 1, 0)][y];
  slopeY = cur[x][std::min(y + 1, WATER_H - 1)] - cur[x][std::max(y - 1, 0)];
}

// =============================================================================
// Caustics
// =============================================================================

static int wrapIndex(int a, int n) {
  return (a & (n - 1));
}

bool WaterEffects::isLight(int row, int column) {
  return causticTexture.isOpaque(row, column) && causticTexture.colourAt(row, column) != BLACKLIST_COLOUR;
}

void WaterEffects::updateCausticsBottom(LGFX_Sprite &canvas, LGFX_Sprite &shadows, float t) {
  PondPixel *mask_buffer = (PondPixel *)shadows.getBuffer();
  uint16_t *canvas_buffer = (uint16_t *)canvas.getBuffer();
  int offsetAx = (int)(t * SHEET_A_SPEED_X);
  int offsetAy = (int)(t * SHEET_A_SPEED_Y);
  int offsetBx = (int)(t * SHEET_B_SPEED_X);
  int offsetBy = (int)(t * SHEET_B_SPEED_Y);

  auto swappedBrightCaustic = swap565(BRIGHT_CAUSTIC_COLOUR);
  auto swappedSoftCaustic = swap565(SOFT_CAUSTIC_COLOUR);

  int textureW = causticTexture.width();
  int textureH = causticTexture.height();

  for (int y = 0; y < canvas.height(); y++) {
    int rowA = wrapIndex((y + offsetAy), textureH);
    int rowB = wrapIndex((y + offsetBy), textureH);

    for (int x = 0; x < canvas.width(); x++) {
      if (mask_buffer[y * canvas.width() + x].depth != MAX_POND_DEPTH || mask_buffer[y * canvas.width() + x].shadowed) continue;
      bool a = isLight(rowA, wrapIndex((x + offsetAx), textureW));
      bool b = isLight(rowB, wrapIndex((-x + offsetBx), textureW));

      if (a && b)
        canvas_buffer[y * CANVAS_W + x] = swappedBrightCaustic; // lines cross
      else if (a || b)
        canvas_buffer[y * CANVAS_W + x] = swappedSoftCaustic; // lines cross
    }
  }
}

void WaterEffects::updateCausticsTop(LGFX_Sprite &canvas, LGFX_Sprite &shadows, float t) {
  uint16_t brightColour = lerp565(POND_COLOUR, TFT_WHITE, 0.85);
  PondPixel *mask_buffer = (PondPixel *)shadows.getBuffer();
  uint16_t *canvas_buffer = (uint16_t *)canvas.getBuffer();
  // how far each sheet has drifted by now
  int offsetAx = (int)(t * SHEET_A_SPEED_X);
  int offsetAy = (int)(t * SHEET_A_SPEED_Y);
  int offsetBx = (int)(t * SHEET_B_SPEED_X);
  int offsetBy = (int)(t * SHEET_B_SPEED_Y);

  int textureW = causticTexture.width();
  int textureH = causticTexture.height();

  for (int y = 0; y < canvas.height(); y++) {
    // Texture row for each sheet.
    int rowA = wrapIndex((y + offsetAy), textureH);
    int rowB = wrapIndex((y + offsetBy), textureH);

    for (int x = 0; x < canvas.width(); x++) {
      if (mask_buffer[y * canvas.width() + x].depth == MAX_POND_DEPTH || mask_buffer[y * canvas.width() + x].shadowed)
        continue;
      bool a = isLight(rowA, wrapIndex((x + offsetAx), textureW));
      bool b = isLight(rowB, wrapIndex((-x + offsetBx), textureW));
      if (!(a && b)) continue;

      int idx = y * canvas.width() + x;
      uint16_t currPixel = read565(canvas_buffer, idx);
      if (currPixel == brightColour) continue;
      if (currPixel == SOFT_CAUSTIC_COLOUR) continue;
      if (currPixel == POND_COLOUR) continue;
      if (mask_buffer[y * shadows.width() + x].shadowed & 1) continue;

      write565(canvas_buffer, idx, lerp565fast(currPixel, brightColour, (int)(0.6f * 255)));
    }
  }
}

// =============================================================================
// Lily pads
// =============================================================================

void WaterEffects::updatePhase(float dt) {
  phase += dt;
}

void WaterEffects::updateLilyPads(float dt, std::span<Koi> kois) {
  updatePhase(dt);

  // get head direction and position of all koi
  auto koiHeads = kois | std::views::transform([](const Koi &k) { return std::pair{k.headingDir(), k.headPos()}; });

  for (int i = 0; i < NUM_LILYPADS; i++) {
    LilyPad &pad = lilypads[i];
    float max_push = 30;
    int gain = 50;
    pad.velocity -= waterPushAt(pad.position, dt, max_push, gain);

    // check if koi head is in pad for nudge
    float padR = pad.texture->width() * 0.5f;
    for (auto head : koiHeads) {
      Vec2 headPos = head.second;
      float koi_push = 150.0f;
      if (isPointInCircle(headPos, pad.position, padR)) {
        pad.velocity -= (Vec2)head.first * koi_push * dt;
      }
    }

    // passive wobble
    Vec2 target = {pad.homePosition.x + sinf(phase) + 1.5f * sinf(pad.wanderSpeedX * 0.5f * phase),
                   pad.homePosition.y + sinf(phase) + 1.5f * sinf(pad.wanderSpeedY * 0.5f * phase)};
    pad.velocity += (target - pad.position) * 3.7f * dt;

    int velocity_threshold = 5;
    float velocity_len = length(pad.velocity);

    if (velocity_len > velocity_threshold && !pad.firedRipple) {
      startRippleAt(pad.position.x, pad.position.y, 100);
      pad.firedRipple = true;
    }

    if (velocity_len < 1.5f) {
      pad.firedRipple = false;
    }

    pad.position = pad.position + pad.velocity * dt;

    // spring back to home
    Vec2 centreOffset = pad.position - pad.homePosition;
    if ((centreOffset.x * centreOffset.x) + (centreOffset.y * centreOffset.y) > stemLength * stemLength) {
      centreOffset = normalize(centreOffset) * stemLength;
      pad.position = pad.homePosition + centreOffset;
      pad.velocity = {0, 0};
    } else {
      pad.velocity *= (1 - 2 * dt);
    }
  }
}

Vec2 WaterEffects::waterPushAt(Vec2 pos, float dt, float maxPush, float gain) {
  Vec2 waterPos = pos / 2;
  int slopeX, slopeY;

  slopeAt((int)waterPos.x, (int)waterPos.y, slopeX, slopeY);
  return {slopeX / (1 + abs(slopeX) / maxPush) * dt * gain, slopeY / (1 + abs(slopeY) / maxPush) * dt * gain};
}

void WaterEffects::updatePellets(float dt) {
  float max_push = 30.0f;
  float gain = 40.0f;
  for (Pellet &pellet : pellets) {
    if (!pellet.active) continue;
    pellet.velocity -= waterPushAt(pellet.position, dt, max_push, gain);
    pellet.velocity *= (1.0f - 3.0f * dt);
    pellet.position = pellet.position + pellet.velocity * dt;

    if (pellet.position.x < 1.0f || pellet.position.x > CANVAS_W) {
      pellet.position.x = std::clamp(pellet.position.x, 1.0f, (float)(CANVAS_W - 1));
      pellet.velocity.x *= -1.0f;
    }
    if (pellet.position.y < 1.0f || pellet.position.y > CANVAS_H) {
      pellet.position.y = std::clamp(pellet.position.y, 1.0f, (float)(CANVAS_H - 1));
      pellet.velocity.y *= -1.0f;
    }

    for (const LilyPad &pad : lilypads) {
      if (length(pellet.position - pad.position) < (pad.texture->width() * 0.5f + pellet.radius)) {
        Vec2 directionToPad = normalize(pellet.position - pad.position);
        pellet.position = pad.position + (directionToPad * (pad.texture->width() * 0.5f + pellet.radius));
        pellet.velocity = directionToPad * length(pellet.velocity) * 0.3f;
      }
    }
  }
}

void WaterEffects::markPelletDepth(LGFX_Sprite &canvas, int offX, int offY) {}

void WaterEffects::dampUnderLilypads() {
  int16_t (*cur)[WATER_H] = water[now];
  for (int i = 0; i < NUM_LILYPADS; i++) {
    LilyPad &pad = lilypads[i];

    Vec2 pad_water_pos = pad.position / 2;
    int r = pad.texture->width() / 2 / 2;

    for (int y = -r; y <= r; y++) {
      for (int x = -r; x <= r; x++) {
        if ((x * x) + (y * y) > (r * r)) {
          continue;
        }
        if (x + (int)pad_water_pos.x > WATER_W - 1 || x + (int)pad_water_pos.x < 0) continue;
        if (y + (int)pad_water_pos.y > WATER_H - 1 || y + (int)pad_water_pos.y < 0) continue;
        cur[x + (int)pad_water_pos.x][y + (int)pad_water_pos.y] *= 0.90f;
      }
    }
  }
}

void WaterEffects::drawLilyStems(LGFX_Sprite &canvas) {
  for (int i = 0; i < NUM_LILYPADS; i++) {
    LilyPad &pad = lilypads[i];
    canvas.drawWideLine(pad.homePosition.x, pad.homePosition.y, pad.position.x, pad.position.y, 1,
                        lgfx::color565(35, 144, 99));
  }
}

void WaterEffects::dropPellets() {
  for (Pellet &pellet : pellets) {
    if (pellet.active) continue;
    // find first inactive pellet slot
    while (!pellet.active) {
      pellet.active = true;

      // keep trying to get a position until it doesnt overlap any pad
      pellet.position = {(int)random(2, CANVAS_W - 3), (int)random(2, CANVAS_H - 3)};
      for (LilyPad pad : lilypads) {
        if (!isPointInCircle(pellet.position, pad.position, pad.texture->width() / 2)) continue;
        pellet.active = false;
        pellet.velocity = Vec2{0, 0};
      }
    }
    startRippleAt(pellet.position.x, pellet.position.y, 120);
    return;
  }
}

void WaterEffects::drawPellets(LGFX_Sprite &canvas) {
  for (Pellet pellet : pellets) {
    if (pellet.active) pellet.draw(canvas);
  }
}

void WaterEffects::markLilyPadAndPelletOn(LGFX_Sprite &canvas, int offX, int offY, float scale) {
  for (int i = 0; i < NUM_LILYPADS; i++) {
    int pad_x = lilypads[i].position.x + offX;
    int pad_y = lilypads[i].position.y + offY;
    markDepth(*lilypads[i].texture, canvas, pad_x, pad_y, scale);
  }

  for (const Pellet &pellet : pellets) {
    if (pellet.active) canvas.fillRect((int)pellet.position.x + offX, (int)pellet.position.y + offY, 2, 2, 0);
  }
}

void WaterEffects::markLilyPadStemOn(LGFX_Sprite &canvas, int offX, int offY) {
  for (int i = 0; i < NUM_LILYPADS; i++) {
    float x0 = lilypads[i].homePosition.x;
    float y0 = lilypads[i].homePosition.y;
    float x1 = lilypads[i].position.x + offX;
    float y1 = lilypads[i].position.y + offY;

    float dx = x1 - x0;
    float dy = y1 - y0;
    int steps = std::max(1, (int)ceilf(std::max(fabsf(dx), fabsf(dy))));

    for (int step = 0; step <= steps; step++) {
      float s = (float)step / steps;
      int x = lroundf(x0 + dx * s);
      int y = lroundf(y0 + dy * s);
      uint8_t depth = (uint8_t)lroundf((1.0f - s) * MAX_POND_DEPTH);
      canvas.drawPixel(x, y, depth);
      canvas.drawPixel(x + 1, y, depth);
      canvas.drawPixel(x, y + 1, depth);
    }
  }
}

void WaterEffects::drawLilyPads(LGFX_Sprite &canvas, float t, float dt) {
  for (int i = 0; i < NUM_LILYPADS; i++) {
    int pad_x = lilypads[i].position.x;
    int pad_y = lilypads[i].position.y;
    drawLilyPadTexture(*lilypads[i].texture, canvas, pad_x, pad_y);
  }
}

void WaterEffects::drawLilyPadTexture(const SpriteLoader &texture, LGFX_Sprite &canvas, int16_t offset_x,
                                      int16_t offset_y) {
  Vec2 centre = {texture.width() / 2, texture.height() / 2};
  for (int row = 0; row < texture.height(); row++) {
    for (int column = 0; column < texture.width(); column++) {
      if (!texture.isOpaque(row, column)) continue;
      if (texture.colourAt(row, column) == BLACKLIST_COLOUR) {
        uint16_t under = canvas.readPixel(column + offset_x - centre.x, row + offset_y - centre.y);
        canvas.drawPixel(column + offset_x - centre.x, row + offset_y - centre.y, lerp565(under, LIGHT_POND_COLOUR, 0.5f));
        continue;
      } else {
        canvas.drawPixel(column + offset_x - centre.x, row + offset_y - centre.y, texture.colourAt(row, column));
      }
    }
  }
}

void WaterEffects::markDepth(const SpriteLoader &texture, LGFX_Sprite &canvas, int16_t offset_x, int16_t offset_y, float scale) {
  float centreX = texture.width() * 0.5f;
  float centreY = texture.height() * 0.5f;

  PondPixel currPixel{};
  currPixel.depth = 0;
  currPixel.shadowed = 0;
  uint8_t pixelByte = currPixel.toByte();

  for (int row = 0; row < texture.height(); row++) {
    int16_t dstY = offset_y + (int16_t)lroundf((row - centreY) * scale);
    for (int column = 0; column < texture.width(); column++) {
      if (!texture.isOpaque(row, column)) continue;
      int16_t dstX = offset_x + (int16_t)lroundf((column - centreX) * scale);
      canvas.drawPixel(dstX, dstY, pixelByte);
    }
  }
}

// =============================================================================
// Surface
// =============================================================================

void WaterEffects::drawSurface(LGFX_Sprite &underwater, LGFX_Sprite &screen,  LGFX_Sprite &depths) {
  int16_t (*cur)[WATER_H] = water[now];
 PondPixel *shadow_mask_buffer = (PondPixel *)depths.getBuffer();
  memcpy(screen.getBuffer(), underwater.getBuffer(), CANVAS_W * CANVAS_H * 2); // 2 bytes per pixel

  uint16_t *src = (uint16_t *)underwater.getBuffer();
  uint16_t *dst = (uint16_t *)screen.getBuffer();

  for (int y = 0; y < WATER_H; y++) {
    for (int x = 0; x < WATER_W; x++) {
      int slopeX, slopeY;
      slopeAt(x, y, slopeX, slopeY);

      if (slopeX == slopeY && slopeX == 0) continue;

      int facing = (slopeX + slopeY);
      uint16_t target = (facing > 0) ? BRIGHT_CAUSTIC_COLOUR : POND_SHADOW_COLOUR;
      uint8_t alpha = std::min(std::abs(facing) * 3, 102);



      for (int py = 0; py < 2; py++) {
        for (int px = 0; px < 2; px++) {
          int sx = x * 2 + px, sy = y * 2 + py;
          int currDepth = shadow_mask_buffer[sy * CANVAS_W + sx].depth;

          // warp based on depth
          int dx = slopeX * currDepth >> 9;
          int dy = slopeY * currDepth >> 9;

          int srcIdx = std::clamp(sy + dy, 0, CANVAS_H - 1) * CANVAS_W + std::clamp(sx + dx, 0, CANVAS_W - 1);
          uint16_t colour = read565(src, srcIdx);
          write565(dst, sy * CANVAS_W + sx, lerp565fast(colour, target, alpha));
        }
      }
    }
  }
}
