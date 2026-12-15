#include "koi.hpp"
#include "colours.hpp"
#include "shadow.hpp"
#include "waterEffects.hpp"

// The orange painted in the TGA files. Texels this colour get swapped for
// each koi's own mainColour when drawn.
static const uint16_t PLACEHOLDER_ORANGE = lgfx::color565(251, 107, 29);

// Oranges a fish can be. Each fish gets a special one in begin().
static const uint16_t mainColourChoices[] = {0xfb44, 0xe1e7};
static const int NUM_MAIN_COLOURS = sizeof(mainColourChoices) / sizeof(mainColourChoices[0]);

// =============================================================================
// Setup / per-frame
// =============================================================================

void Koi::begin(SpriteLoader &texture, float pondWidth, float pondHeight) {
  this->texture = &texture;
  depthf = random(5, MAX_POND_DEPTH);
  depth = lroundf(depthf);
  basePatternBodyColour = mainColourChoices[random(0, NUM_MAIN_COLOURS)];

  W = pondWidth;
  H = pondHeight;

  baseTexelLength = segmentLength * NUM_SEG / texture.height();
  baseTexelWidth = baseTexelLength; // base is a square

  texelLength = baseTexelLength;
  texelWidth = baseTexelWidth;

  wanderPos = Vec2{(float)random(0, W), (float)random(0, H)};
  wanderDepth = depth;

  targetPos = wanderPos;
  coastTimer = random(0, 300) * 0.01f; // set the initial timer so the fish dont all beat at the same time
  initSpine();
}

void Koi::think(PondContext context) {
  float scores[INTENT_COUNT] = {};
  Vec2 &head = joints[0];

  if (length(wanderPos - head) < 20.0f) {
    wanderPos = Vec2{(float)random(0, W), (float)random(0, H)};
  }

  std::span<Pellet> pellets = context.pellets;
  Pellet* closestPellet = nullptr;
  float closestDist = __FLT_MAX__;
  for (Pellet &pellet : pellets) {
    if (pellet.active) {
      if (length(pellet.position - head) < closestDist) {
        closestPellet = &pellet;
        closestDist = length(pellet.position - head);
      }
    }
  }

  // if close to a pellet, eat it.

  // maybe just make this an intent
  float edibleDist = 5.0f;
  if (closestPellet != nullptr && closestDist < edibleDist && depth == 2) {
    closestPellet->active = false;
    context.water.startRippleAt(closestPellet->position.x, closestPellet->position.y, 100);
    closestPellet = nullptr;
    scores[EAT_PELLET] = 1.0f;
  } 

  scores[WANDER]     = 0.2f;
  scores[CHASE_PELLET] = (closestPellet != nullptr) ? 0.8f : 0.0f;

  int best = 0;
  for (int i = 1; i < INTENT_COUNT; i++) {
    if (scores[i] > scores[best]) best = i;
  }
  intent = (Intent)best;

  switch (intent) {
    case CHASE_PELLET:
      targetPos = closestPellet->position;
      urgency = 0.6f;
      targetDepth = 2;
      break;
    case EAT_PELLET:
    case WANDER:
    default:
      targetPos = wanderPos;
      urgency = 0.2f;
      targetDepth = wanderDepth;
      break;
  }
}

void Koi::update(float dt, float t, PondContext context) {
  think(context);
  moveHead(dt, t);
  moveBody();


  if (depth != targetDepth) {
    if (depth < targetDepth) depthf += 2.0f * dt; 
    if (depth > targetDepth) depthf -= 2.0f * dt; 
    depthf = std::clamp(depthf, 2.0f, (float)MAX_POND_DEPTH - 1);
  }

  
  depth = lroundf(depthf);

  texelLength = baseTexelLength * (1 - (depthScale * depthf));
  texelWidth = baseTexelWidth * (1 - (depthScale * depthf)) * CHUB_FACTOR;

  box.minX = INT16_MAX;
  box.minY = INT16_MAX;
  box.maxX = INT16_MIN;
  box.maxY = INT16_MIN;

  for (int row = 0; row <= texture->height(); row++) {
    RowValues values = spriteToFishRow(row);
    for (int column = 0; column <= texture->width(); column++) {
      Vec2 screenPoint = spriteToFishCol((float)column, values);
      cornerScreenX[row][column] = (int16_t)lroundf(screenPoint.x);
      cornerScreenY[row][column] = (int16_t)lroundf(screenPoint.y);

      if (cornerScreenX[row][column] < box.minX) box.minX = cornerScreenX[row][column];
      if (cornerScreenX[row][column] > box.maxX) box.maxX = cornerScreenX[row][column];
      if (cornerScreenY[row][column] < box.minY) box.minY = cornerScreenY[row][column];
      if (cornerScreenY[row][column] > box.maxY) box.maxY = cornerScreenY[row][column];
    }
  }
}

// =============================================================================
// Spine
// =============================================================================

void Koi::initSpine() {
  Vec2 placement = {(float)random(0, W), (float)random(0, H)};
  for (int i = 0; i < NUM_JOINT; i++) {
    joints[i] = placement;
    placement.x -= segmentLength * 0.7071f;
    placement.y -= segmentLength * 0.7071f;
  }
}

void Koi::updateSpineAngles() {
  for (int i = 0; i < NUM_JOINT; i++) {
    Vec2 directionFromPrevious = (i > 0) ? normalize(joints[i] - joints[i - 1]) : Vec2{0, 0};
    Vec2 directionToNext = (i < NUM_SEG) ? normalize(joints[i + 1] - joints[i]) : Vec2{0, 0};
    jointAngles[i] = normalize(directionFromPrevious + directionToNext);
  }
}

// =============================================================================
// Movement
// =============================================================================

void Koi::moveHead(float dt, float t) {
  Vec2 &head = joints[0];

  // 1. For pellets, steady consistent swimming. For wandering, the fish will beat, and then coast.
  // urgency is HOW FAST DO I WANNA GET THERE
  // effort is how much is the fish body actually working rn
  // higher urgency, faster
  // higher effort, more beats

  // when chasing, fish go all out, thus consistent swimming/waves
  if (intent == CHASE_PELLET) {
    float desiredEffort = CHASE_EFFORT_BASE + (1.0f - CHASE_EFFORT_BASE) * urgency;
    // ramp effort smoothly to transition nicely from wanter to chase
    effort += (desiredEffort - effort) * std::min(1.0f, CHASE_EFFORT_RAMP * dt);
    speed += (CHASE_SPEED - speed) * std::min(1.0f, CHASE_SPEED_RAMP * dt);
    burstTimer = 0.0f;
    coastTimer = POST_CHASE_COAST;
  } else {
    // we r chilling. bursting and coasting.
    if (burstTimer > 0.0f) {
        effort += (1.0f - effort) * std::min(1.0f, BURST_RAMP_RATE * dt);
        speed  += (BURST_SPEED / BURST_DURATION) * effort * dt;
        burstTimer -= dt;
    } else {
      effort = EFFORT_MIN + (effort - EFFORT_MIN) * expf(-EFFORT_DECAY * dt);
    }

    // drag is actually exponential. did u know that.
    speed *= expf(-WATER_DRAG * dt);

    coastTimer -= dt;
    if (coastTimer <= 0.0f && speed < GLIDE_THRESHOLD) {
    //   speed += BURST_SPEED;
      burstTimer = BURST_DURATION;
      coastTimer = COAST_MIN_TIME + random(0, (int)(COAST_EXTRA_TIME * 100.0f)) * 0.01f;
    }
  }

  // 2. Now add the phase so the wave moves through the body
  float omega = BASE_OMEGA + (BURST_OMEGA - BASE_OMEGA) * effort;
  phase += omega * dt;
  if (phase > TWO_PI) phase -= TWO_PI;

  // 3. Add cute wiggle
  Vec2 headToTarget = targetPos - head;
  float wanderOffset = (0.5f * sinf(t * 0.55f) + 0.3f * sinf(t * 1.37f + 1.0f)) * (1.0f - urgency);
  float desiredHeading = atan2f(headToTarget.y, headToTarget.x) + wanderOffset;

  float turnNeeded = wrapAngle(desiredHeading - headingAngle);
  float maxTurnThisFrame = MAX_TURN_SPEED * (GLIDE_TURN_FLOOR + BURST_TURN_BOOST * effort) * dt;
  turnNeeded = constrain(turnNeeded, -maxTurnThisFrame, maxTurnThisFrame);
  headingAngle = wrapAngle(headingAngle + turnNeeded);

  headingAngleWithWiggle = headingAngle + HEAD_WIGGLE_AMPLITUDE * effort * sinf(phase);
  head = head + directionFromAngle(headingAngleWithWiggle) * (speed * dt);
}

void Koi::moveBody() {
  float lastAngle = headingAngleWithWiggle + PI;
  for (int i = 1; i < NUM_JOINT; i++) {
    float angle = atan2f(joints[i].y - joints[i - 1].y, joints[i].x - joints[i - 1].x);
    float bendAngle = wrapAngle(angle - lastAngle);
    bendAngle = constrain(bendAngle, -MAX_BEND_ANGLE, MAX_BEND_ANGLE);
    angle = lastAngle + bendAngle;

    joints[i] = joints[i - 1] + directionFromAngle(angle) * segmentLength;
    lastAngle = angle;
  }

  updateSpineAngles();
}

// =============================================================================
// Drawing
// =============================================================================

Koi::RowValues Koi::spriteToFishRow(float y) {
  // --- Find the point on the spine for this texture row ---
  float distanceDownSpine = y * texelLength;
  int segmentIndex = (int)(distanceDownSpine / segmentLength);
  segmentIndex = constrain(segmentIndex, 0, NUM_SEG - 1);
  float segmentFraction = (distanceDownSpine - (segmentIndex * segmentLength)) / segmentLength;
  float spinePosition = segmentIndex + segmentFraction;

  Vec2 segmentStart = joints[segmentIndex];
  Vec2 segmentEnd = joints[segmentIndex + 1];
  Vec2 spinePoint = segmentStart + (segmentEnd - segmentStart) * segmentFraction;

  Vec2 startDirection = jointAngles[segmentIndex];
  Vec2 endDirection = jointAngles[segmentIndex + 1];
  Vec2 spineDirection = normalize(startDirection + (endDirection - startDirection) * segmentFraction);

  Vec2 perpendicularVector = Vec2{spineDirection.y, -spineDirection.x};

  // Now, body wave
  float waveAmp = WAVE_HEAD_AMP + (spinePosition / NUM_SEG) * (WAVE_TAIL_AMP - WAVE_HEAD_AMP);
  float offset = waveAmp * effort * sinf(phase - spinePosition * BODY_WAVE_LAG);

  return RowValues(spinePoint, perpendicularVector, offset);
}

Vec2 Koi::spriteToFishCol(float x, RowValues val) {
  float sidewaysDistance = (x - texture->width() * 0.5f) * texelWidth;
  Vec2 worldPoint = val.spinePoint + val.perpendicularVector * (sidewaysDistance + val.offset);
  return worldPoint;
}

void Koi::markDepth(LGFX_Sprite &sprite, int offX, int offY, float scale) {
  PondPixel currPixel{};
  currPixel.depth = depth;
  currPixel.shadowed = 0;
  uint8_t pixelByte = currPixel.toByte();

  float centreX = joints[NUM_SEG / 2].x;
  float centreY = joints[NUM_SEG / 2].y;
  float baseX = centreX * (1.0f - scale) + offX;
  float baseY = centreY * (1.0f - scale) + offY;

  auto scaleX = [&](int16_t x) -> int16_t { return (int16_t)lroundf(x * scale + baseX); };
  auto scaleY = [&](int16_t y) -> int16_t { return (int16_t)lroundf(y * scale + baseY); };

  for (int row = 0; row < texture->height(); row++) {
    int startRun = 0;
    for (int column = 0; column <= texture->width(); column++) {
      if (column < texture->width() && texture->isOpaque(row, column)) continue;

      int endRun = column;
      if (endRun > startRun) {
        int16_t topLeftX     = scaleX(cornerScreenX[row][startRun]),     topLeftY     = scaleY(cornerScreenY[row][startRun]);
        int16_t topRightX    = scaleX(cornerScreenX[row][endRun]),       topRightY    = scaleY(cornerScreenY[row][endRun]);
        int16_t bottomLeftX  = scaleX(cornerScreenX[row + 1][startRun]), bottomLeftY  = scaleY(cornerScreenY[row + 1][startRun]);
        int16_t bottomRightX = scaleX(cornerScreenX[row + 1][endRun]),   bottomRightY = scaleY(cornerScreenY[row + 1][endRun]);

        sprite.fillTriangle(topLeftX, topLeftY, topRightX, topRightY, bottomRightX, bottomRightY, pixelByte);
        sprite.fillTriangle(topLeftX, topLeftY, bottomRightX, bottomRightY, bottomLeftX, bottomLeftY, pixelByte);
      }
      startRun = column + 1;
    }
  }
}

void Koi::drawFish(LGFX_Sprite &sprite) {
  uint8_t fogAlpha = (uint8_t)std::clamp((int)(depthf * 0.035f * 255.0f), 0, 255);

  for (int row = 0; row < texture->height(); row++) {
    int startRun = -1; // -1 denotes transparent section.
    uint16_t runColour = 0;

    for (int column = 0; column <= texture->width(); column++) {
      bool opaque = (column < texture->width()) && texture->isOpaque(row, column);
      uint16_t colour = opaque ? texture->colourAt(row, column) : 0;

      if (startRun != -1 && opaque && colour == runColour) continue;

      if (startRun != -1) {
        uint16_t drawColour = (runColour == PLACEHOLDER_ORANGE) ? basePatternBodyColour : runColour;
        drawColour = lerp565fast(drawColour, POND_COLOUR, fogAlpha);

        int16_t topLeftX     = cornerScreenX[row][startRun],     topLeftY     = cornerScreenY[row][startRun];
        int16_t topRightX    = cornerScreenX[row][column],       topRightY    = cornerScreenY[row][column];
        int16_t bottomLeftX  = cornerScreenX[row + 1][startRun], bottomLeftY  = cornerScreenY[row + 1][startRun];
        int16_t bottomRightX = cornerScreenX[row + 1][column],   bottomRightY = cornerScreenY[row + 1][column];

        sprite.fillTriangle(topLeftX, topLeftY, topRightX, topRightY, bottomRightX, bottomRightY, drawColour);
        sprite.fillTriangle(topLeftX, topLeftY, bottomRightX, bottomRightY, bottomLeftX, bottomLeftY, drawColour);
      }

      // Start a new run if opaque, otherwise reset.
      if (opaque) {
        startRun = column;
        runColour = colour;
      } else {
        startRun = -1;
      }
    }
  }
}
