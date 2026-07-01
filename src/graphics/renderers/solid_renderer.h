#pragma once
#include <Arduino.h>
#include "graphics/base/renderer_manager.h"

// Fills its rect with a single, settable brightness. Used as a full-screen tone
// test: cycle `brightness` through all levels to make any level-specific flicker
// obvious and uniform across the whole panel.
class SolidRenderer : public Renderer {
    Rect rect;
    int priority;
public:
    uint8_t brightness = 0;

    SolidRenderer(Rect _rect, int _priority = 0) : rect(_rect), priority(_priority) {}

    void render(uint8_t* buffer, uint16_t y) override {
        int x0 = max(0, -rect.x);
        int x1 = rect.w - max(0, (rect.w + rect.x) - DISPLAY_WIDTH);
        for (int x = x0; x < x1; x++) buffer[x] = brightness;
    }

    int getPriority() const override { return priority; }
    Rect getRenderRect() override { return rect; }
};
