#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <ranges>
#include <vector>
#include "pondConfig.hpp"
#include "colours.hpp"
#include "spriteLoader.hpp"
#include "koi.hpp"
#include "koi_patterns.h"
#include "waterEffects.hpp"
#include "frameStream.hpp"
#include "shadow.hpp"



// =============================================================================
// Display hardware (ST7789 over SPI)
// =============================================================================

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789 _panel;
  lgfx::Bus_SPI      _bus;

public:
  LGFX() {
    {
      auto cfg = _bus.config();
      cfg.spi_host   = SPI2_HOST;
      cfg.spi_mode   = 0;
      cfg.freq_write = 80000000; // Lowered to 20MHz for breadboard stability
      cfg.pin_sclk   = 2;  // CLK
      cfg.pin_mosi   = 1;  // DIN
      cfg.pin_miso   = -1;
      cfg.pin_dc     = 4;  // DC
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }

    {
      auto cfg = _panel.config();
      cfg.pin_cs       = 3;  // CS
      cfg.pin_rst      = 5;  // RST
      cfg.panel_width  = 240;
      cfg.panel_height = 320;
      cfg.invert       = true;
      _panel.config(cfg);
    }

    setPanel(&_panel);
  }
};

// =============================================================================
// Globals / state
// =============================================================================

// --- Display ---
LGFX        tft;
LGFX_Sprite underwater(&tft);
LGFX_Sprite screen(&tft);

// --- Pond ---
const int NUM_KOI = 5;
SpriteLoader patternTextures[NUM_KOI_PATTERNS];
WaterEffects water;
Koi          kois[NUM_KOI];
Koi         *drawOrder[std::size(kois)];

// --- Shadows ---
Shadow shadow;

static float nextPoke = random(0.0f, 3.0f);

// --- Timing ---
uint32_t lastTime = 0;
float    pondTime = 0;  // seconds of pond time + follows real time, except while recording

// =============================================================================
// Timing
// =============================================================================

float updateDeltaTime() {
  uint32_t currTime = millis();
  float dt = (currTime - lastTime) / 1000.0f;  // float division, in seconds
  lastTime = currTime;
  if (dt > 0.1f) dt = 0.1f;  // avoid a huge jump on the first frame
  return dt;
}

// =============================================================================
// Frame timing (debug)
// =============================================================================

struct FrameTimes {
  uint32_t simulate = 0;
  uint32_t mark     = 0;
  uint32_t render   = 0;
  uint32_t surface  = 0;
  uint32_t frames   = 0;

  // TEMP: render broken down
  uint32_t rFill = 0, rCausticsBottom = 0, rFish = 0, rStems = 0, rShadows = 0, rCausticsTop = 0;
};
FrameTimes frameTimes;
uint32_t   lastReport = 0;

void reportFrameTimes() {
  if (millis() - lastReport < 1000) return;
  lastReport = millis();

  uint32_t n = frameTimes.frames;
  if (n == 0) return;
  uint32_t total = (frameTimes.simulate + frameTimes.mark + frameTimes.render + frameTimes.surface) / n;

  Serial.printf("simulate %5lu us | mark %5lu us | render %5lu us | surface %5lu us | total %5lu us (%.1f fps)\n",
                frameTimes.simulate / n, frameTimes.mark / n, frameTimes.render / n, frameTimes.surface / n,
                total, 1e6f / total);
  Serial.printf("  render: fill %5lu | caustics bottom %5lu | fish %5lu | stems %5lu | shadows %5lu | caustics top %5lu\n",
                frameTimes.rFill / n, frameTimes.rCausticsBottom / n, frameTimes.rFish / n,
                frameTimes.rStems / n, frameTimes.rShadows / n, frameTimes.rCausticsTop / n);

  frameTimes = FrameTimes();  // reset for da next second
}

// =============================================================================
// Arduino entry points
// =============================================================================

void setup() {
  pinMode(7, INPUT_PULLUP);

  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
  randomSeed(esp_random());

  // --- Screen ---
  tft.init();
  tft.setRotation(0);
  tft.fillScreen(TFT_BLACK);

  // --- Canvas ---
  underwater.setColorDepth(16);
  underwater.createSprite(CANVAS_W, CANVAS_H);

  screen.setColorDepth(16);
  screen.createSprite(CANVAS_W, CANVAS_H);

  // --- Koi ---
  // todo - hide this in koi class
  for (int i = 0; i < NUM_KOI_PATTERNS; i++) {
    const char *err;
    if (!patternTextures[i].loadTga(KOI_PATTERNS[i].data, KOI_PATTERNS[i].length, err)) {
      Serial.printf("%s: %s\n", KOI_PATTERNS[i].name, err);
    }
  }

  for (Koi &koi : kois) {
    koi.begin(patternTextures[random(NUM_KOI_PATTERNS)], CANVAS_W, CANVAS_H);
  }

  for (size_t i = 0; i < std::size(kois); i++) drawOrder[i] = &kois[i];
  std::sort(std::begin(drawOrder), std::end(drawOrder),
            [](const Koi *a, const Koi *b) { return a->depth > b->depth; });

  // --- Water ---
  water.begin();

  // --- Shadow ---
  shadow.begin();
}

void loop() {
  uint32_t frameStart = micros();

  // --- Pond clock ---
  float dt = updateDeltaTime();
  if (frameStreamIsRecording()) dt = 1.0f / RECORD_FPS;
  pondTime += dt;
  float t = pondTime;

  // --- 1. Simulate ---
  water.updateRipples();
  water.updateLilyPads(dt, kois);
  water.updatePellets(dt);
  water.dampUnderLilypads();

  static int lastSW = HIGH;
  int sw = digitalRead(7);
  if (sw == LOW && lastSW == HIGH) {
    Serial.println("BUTTON PRESSED!");
    water.dropPellets();
  }
  lastSW = sw;

  PondContext context{ water.getPellets(), water };

  for (Koi *koi : drawOrder) {
    koi->update(dt, t, context);
  }
  std::sort(std::begin(drawOrder), std::end(drawOrder),
          [](const Koi *a, const Koi *b) { return a->depth > b->depth; });
  uint32_t afterSimulate = micros();

  // --- 2. Mark ---
  shadow.clearSceneDepths();
  for (Koi *koi : drawOrder) {
    koi->markDepth(shadow.scene_depth);
  }
  water.markLilyPadStemOn(shadow.scene_depth, 0, 0);
  water.markLilyPadAndPelletOn(shadow.scene_depth);
  uint32_t afterMark = micros();

  // --- 3. Render ---
  underwater.fillScreen(POND_COLOUR);
  uint32_t r0 = micros();
  uint32_t r1 = micros();
  for (Koi *koi : drawOrder) {
    koi->drawFish(underwater);
  }
  uint32_t r2 = micros();
  water.drawLilyStems(underwater);
  uint32_t r3 = micros();
  shadow.clearShadows();

  // do the lily pads first, since they never get shadows
  auto [padOffX, padOffY] = shadow.shiftFromSun[0];
  water.markLilyPadStemOn(shadow.shadow_map, padOffX, padOffY);
  water.markLilyPadAndPelletOn(shadow.shadow_map, padOffX, padOffY, 1.0f - Koi::depthScale * MAX_POND_DEPTH);


  int koi_index = NUM_KOI - 1;
  while (koi_index >= 0) {
    int curr_depth = drawOrder[koi_index]->depth;
    int start_index = koi_index;

    while (koi_index >=0 && drawOrder[koi_index]->depth == curr_depth) {
      koi_index--;
    } 
    int end_index = koi_index + 1; // end of same depth group

    for (int k = start_index; k >= end_index; k--) {
      // draw shadows from pads, fish above on current depth fish
      shadow.shadeFish(underwater, drawOrder[k]->box, curr_depth);
    }

    auto [fishOffX, fishOffY] = shadow.shiftFromSun[curr_depth];
    for (int k = start_index; k >= end_index; k--) {
      // mark the depth/shadows of the curr group fish for deeper fish
      drawOrder[k]->markDepth(shadow.shadow_map, fishOffX, fishOffY, (1 - drawOrder[k]->depthScale * MAX_POND_DEPTH) / (1 - drawOrder[k]->depthScale * drawOrder[k]->depthf));
    }
  }

  shadow.shadeFloor(underwater);
  water.updateCausticsBottom(underwater, shadow.scene_depth, t);



  uint32_t r4 = micros();
  water.updateCausticsTop(underwater, shadow.scene_depth, t);
  uint32_t afterRender = micros();

  frameTimes.rFill           += r0 - afterMark;
  frameTimes.rCausticsBottom += r1 - r0;
  frameTimes.rFish           += r2 - r1;
  frameTimes.rStems          += r3 - r2;
  frameTimes.rShadows        += r4 - r3;
  frameTimes.rCausticsTop    += afterRender - r4;

  // --- 4. Surface/caustics ---
  water.drawSurface(underwater, screen, shadow.scene_depth);
  water.drawPellets(screen);
  water.drawLilyPads(screen, t, dt);
  screen.pushRotateZoom(&tft, 120, 160, 0, 2, 2);
  uint32_t afterSurface = micros();

  // --- Frame timing ---
  frameTimes.simulate += afterSimulate - frameStart;
  frameTimes.mark     += afterMark     - afterSimulate;
  frameTimes.render   += afterRender   - afterMark;
  frameTimes.surface  += afterSurface  - afterRender;
  frameTimes.frames++;
  reportFrameTimes();

  // --- PC viewer (tools/viewer.py) ---
  // Not counted in the frame timing above, so the fps it prints is the
  // display's fps without the viewer.
  streamFrameIfRequested(screen);
}
