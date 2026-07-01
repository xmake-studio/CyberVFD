#pragma once

#include <Arduino.h>
#include "graphics/base/renderer_manager.h"

// Brightness levels (0 = off .. 255 = full). With GRAY_SUBFRAMES sub-frames the
// panel resolves these to round(level * GRAY_SUBFRAMES / 255) distinct shades.
const uint8_t accent_color = 255;  // full white
const uint8_t grid_color   = 96;   // dim
const uint8_t text_color   = 255;
const uint8_t text_dim     = 140;
