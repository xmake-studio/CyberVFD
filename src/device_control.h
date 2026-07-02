#pragma once
#include <Arduino.h>
#include "graphics/base/display_driver.h"

// ---------------------------------------------------------------------------
// User-controllable device state, driven by control commands from the PC tray
// app (see serial_ingest.h). main.cpp reads these each loop to decide panel
// power and backlight; brightness is pushed straight to the display driver.
// ---------------------------------------------------------------------------

class DeviceControl {
public:
    bool    masterOn   = true;   // false = user forced the whole device off
    bool    backlight  = true;   // LED backlight relay (applied only while panel on)
    uint8_t brightness = 255;    // 0..255 -> panel dimming register

    void setBrightness(uint8_t b) {
        brightness = b;
        DisplayDriver::getInstance().setDimming(b);
    }
};
