#pragma once
#include <LovyanGFX.hpp>
#include "spriteLoader.hpp"
#include "pondConfig.hpp"
#include "vec2.hpp"
#include "lilypads.h"
#include "pellet.hpp"
#include <ranges>

class Koi;

struct LilyPad {
  SpriteLoader *texture = nullptr;
  Vec2 position;
  Vec2 homePosition;
  Vec2 velocity = {0, 0};
  float wanderSpeedX;
  float wanderSpeedY;
  bool firedRipple = false;
};

class WaterEffects {
public:
  // --- Caustic drift (pixels per second) ---
  static constexpr float SHEET_A_SPEED_X =  3.0f;
  static constexpr float SHEET_A_SPEED_Y =  1.0f;
  static constexpr float SHEET_B_SPEED_X = -1.0f;
  static constexpr float SHEET_B_SPEED_Y =  2.0f;

  // How far each caustic colour is from pond (0) to lighter pond colour (1).
  static constexpr float SOFT_CAUSTIC_AMOUNT   = 0.3f;  // one sheet has a line here
  static constexpr float BRIGHT_CAUSTIC_AMOUNT = 0.7f;  // both sheets have a line here

  // --- Ripple grid ---
  static constexpr int WATER_W = CANVAS_W / 2;
  static constexpr int WATER_H = CANVAS_H / 2;

  void begin();

  // --- Ripples ---
  void startRippleAt(int canvas_x, int canvas_y, int16_t strength);
  void updateRipples();
  void dampUnderLilypads();

  // --- Caustics ---
  // Call once per frame. t = seconds since boot.
  void updateCausticsBottom(LGFX_Sprite &canvas, LGFX_Sprite &shadows, float t);
  void updateCausticsTop(LGFX_Sprite &canvas, LGFX_Sprite &shadows, float t);

  // --- Lily pads ---
  void updateLilyPads(float dt, std::span<Koi> kois);
  void markLilyPadAndPelletOn(LGFX_Sprite &canvas, int offX = 0, int offY = 0, float scale = 1.0f);
  void markLilyPadStemShadows(LGFX_Sprite &canvas, int offX, int offY);
  void markLilyPadStemOn(LGFX_Sprite &canvas, int offX, int offY);
  void drawLilyPads(LGFX_Sprite &canvas, float t, float dt);
  void drawLilyStems(LGFX_Sprite &canvas);
  float stemLength = 7.0f;
  // --- Pellets ---
  void dropPellets();
  void drawPellets(LGFX_Sprite &canvas);
  void updatePellets(float dt);
  void markPelletDepth(LGFX_Sprite &canvas, int offX, int offY);
  std::span<Pellet> getPellets() { return pellets; }

  // --- Surface ---
  void drawSurface(LGFX_Sprite &underwater, LGFX_Sprite &screen,  LGFX_Sprite &depths);

private:
  // --- Setup helpers ---
  void beginLilyPads();
  void copyTextureToSprite(const SpriteLoader &texture, LGFX_Sprite &target);

  // --- Ripple helpers ---
  void slopeAt(int x, int y, int &slopeX, int &slopeY);
  Vec2 waterPushAt(Vec2 pos, float dt, float maxPush, float gain);

  // --- Caustic helpers ---
  bool isLight(int row, int column);

  // --- Lily pad helpers ---
  void updatePhase(float dt);
  void drawLilyPadTexture(const SpriteLoader &texture, LGFX_Sprite &canvas, int16_t offset_x, int16_t offset_y);
  void markDepth(const SpriteLoader &texture, LGFX_Sprite &canvas, int16_t offset_x, int16_t offset_y, float scale = 1.0f);

  // --- Ripples ---
  int16_t water[2][WATER_W][WATER_H];
  int now = 1;

  // --- Caustics ---
  SpriteLoader causticTexture;
  LGFX_Sprite  tile;

  // --- Lily pads ---
  LilyPad      lilypads[NUM_LILYPADS];
  SpriteLoader lilypadsTextures[NUM_LILYPADS];
  float phase;

  // --- Pellets ---
  static const int NUM_PELLETS = 6;
  Pellet pellets[NUM_PELLETS];

  
};
