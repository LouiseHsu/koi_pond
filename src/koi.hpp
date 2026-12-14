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
  static constexpr float SWIM_SPEED = 25.0f; // world units per second
  static constexpr float MAX_TURN_SPEED = 1.2f;
  static constexpr float TURN_MULTI = 1.0f;
  static constexpr float EDGE_TURN_MULTI = 2.5f;
  static constexpr float MAX_BEND_ANGLE = 0.3f;
  static constexpr float HEAD_WIGGLE_AMPLITUDE = 0.7f; // how far the head swings side to side (radians)
  static constexpr float HEAD_WIGGLE_FREQUENCY = 4.0f; // how fast the head swings (radians per second)

  // --- Body wave (for drawing only) ---
  static constexpr float BODY_WAVE_SPEED = 5.0f; // how fast the wave travels down the body (radians per second)
  static constexpr float BODY_WAVE_LAG = 0.7f;   // how far each segment trails the one in front (radians per segment)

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
  void updatePhase(float dt);
  void moveHead(float dt, float t);
  void moveBody();

  // --- Drawing ---
  Vec2 spriteToFish(float textureX, float textureY);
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
