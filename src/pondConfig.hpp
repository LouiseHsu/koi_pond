#pragma once

// Sizes shared by every part of the pond. Include this wherever you need them.

// --- Canvas ---
// The sprite everything is drawn into. It's pushed to the 240x320 screen at 2x.
constexpr int CANVAS_W = 120;
constexpr int CANVAS_H = 160;

constexpr uint8_t MAX_POND_DEPTH = 15;
