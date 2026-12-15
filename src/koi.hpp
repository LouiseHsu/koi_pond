#pragma once
#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <ranges>
#include "spriteLoader.hpp"
#include "vec2.hpp"
#include "pellet.hpp"
class WaterEffects;

struct PondContext {
  std::span<Pellet> pellets;
  WaterEffects &water;
};

class Koi {

public:
  // --- Fish Spawn ---
  int depth = 0;
  float depthf = 0.0f;
  static constexpr float depthScale = 0.027f;

  // --- Fish body ---
  static constexpr int NUM_SEG = 8;
  static constexpr int NUM_JOINT = NUM_SEG + 1;
  static constexpr float segmentLength = 5.0f;
  static constexpr float CHUB_FACTOR = 1.0f;

  // --- Fish movement ---
  static constexpr float MAX_TURN_SPEED = 1.3f;
  static constexpr float GLIDE_TURN_FLOOR = 0.35f; // min turn-rate multiplier while gliding
  static constexpr float BURST_TURN_BOOST = 0.85f; // extra turn-rate multiplier at full effort
  static constexpr float MAX_BEND_ANGLE = 0.3f;
  static constexpr float HEAD_WIGGLE_AMPLITUDE = 1.0f;

  // --- Consistent swimming (pellets) ---
  static constexpr float CHASE_SPEED = 28.0f;
  static constexpr float CHASE_EFFORT_BASE = 0.65f; // min effort while chasing
  static constexpr float CHASE_EFFORT_RAMP = 8.0f; // how fast effort eases into chase mode
  static constexpr float CHASE_SPEED_RAMP = 6.0f; // how fast speed eases toward CHASE_SPEED
  static constexpr float POST_CHASE_COAST = 0.3f; // how long to coast after finishing a chase (aka ate the pellet)
  // --- Burst n coast (wandering) ---
  static constexpr float BURST_SPEED = 50.0f; // speed boost on a burst (px/s)
  static constexpr float BURST_DURATION = 0.70f; // seconds to hold a burst before decaying
  static constexpr float BURST_RAMP_RATE = 6.0f; // how fast effort swells into a burst
  static constexpr float WATER_DRAG = 0.5f; 
  static constexpr float EFFORT_MIN = 0.10f; 
  static constexpr float EFFORT_DECAY = 1.2f; // how fast the wiggle fades after a burst
  static constexpr float GLIDE_THRESHOLD = 10.0f; 
  static constexpr float COAST_MIN_TIME = 3.2f; // minimum seconds between wander bursts
  static constexpr float COAST_EXTRA_TIME = 2.0f; // random extra seconds added to coast timer

  // --- Body wave ---
  static constexpr float BASE_OMEGA = 2.5f; // rad/s while gliding
  static constexpr float BURST_OMEGA = 6.0f; // rad/s during a burst
  static constexpr float BODY_WAVE_LAG = 0.7f;
  static constexpr float WAVE_HEAD_AMP = 0.3f; // lateral wave amplitude at head (px)
  static constexpr float WAVE_TAIL_AMP = 4.0f;  // lateral wave amplitude at tail tip (px)

  BoundingBox box;

  void begin(SpriteLoader &texture, float pondWidth, float pondHeight);

  void update(float dt, float t, PondContext context);
  void drawFish(LGFX_Sprite &canvas);
  void markDepth(LGFX_Sprite &canvas, int offX = 0, int offY = 0, float scale = 1.0f);
  void think(PondContext context);

  // Helpers
  Vec2 headingDir() const { return jointAngles[0]; }
  Vec2 headPos() const { return joints[0]; }

private:
  struct RowValues {
    Vec2 spinePoint;          // where this row crosses the spine
    Vec2 perpendicularVector; // which way is "sideways" here
    float offset;             // body-wave swing for this row
  };


  // Screen position of every texel corner. One more than the texture size in
  // each direction, because 16 texels across have 17 edges between them.
  int16_t cornerScreenX[SpriteLoader::MAX_TEXTURE_HEIGHT + 1][SpriteLoader::MAX_TEXTURE_WIDTH + 1];
  int16_t cornerScreenY[SpriteLoader::MAX_TEXTURE_HEIGHT + 1][SpriteLoader::MAX_TEXTURE_WIDTH + 1];

  // --- Spine ---
  void initSpine();
  void updateSpineAngles();

  // --- Movement ---
  void moveHead(float dt, float t);
  void moveBody();

  // --- Drawing ---
  RowValues spriteToFishRow(float textureY);
  Vec2 spriteToFishCol(float textureX, Koi::RowValues val);

  // --- Pond ---
  float W = 0, H = 0; // pond size

  // --- Texture ---
  const SpriteLoader *texture = nullptr;
  float baseTexelLength = 0.0f;
  float baseTexelWidth = 0.0f;
  float texelLength = 0.0f;
  float texelWidth = 0.0f;
  uint16_t basePatternBodyColour = 0;

  // --- Spine ---
  Vec2 joints[NUM_JOINT];
  Vec2 jointAngles[NUM_JOINT]; // direction of each joint from head to tail

  // --- Movement ---
  Vec2 targetPos = {0, 0};
  int targetDepth = 0;

  Vec2 wanderPos = targetPos;
  int wanderDepth = 0;

  float speed = 10.0f;
  float effort = EFFORT_MIN; // [EFFORT_MIN .. 1.0] unified effort envelope E(t)
  float burstTimer = 0.0f;   // > 0 during active burst swell
  float coastTimer = 0.0f;   // countdown between wander bursts

  float headingAngle = 0.0f;
  float headingAngleWithWiggle = 0.0f;
  float phase = 0.0f;

    enum Intent {
        WANDER,
        CHASE_PELLET,
        EAT_PELLET,
        INTENT_COUNT
    };

   float urgency = 0.2f;

  Intent intent = WANDER;
};
