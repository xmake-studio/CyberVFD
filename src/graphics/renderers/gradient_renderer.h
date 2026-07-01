#pragma once
#include <Arduino.h>
#include "graphics/base/renderer_manager.h"

// Fills its rect with a horizontal brightness ramp (0..255 across the width).
// `animate` scrolls the ramp over time so the grayscale is obvious in motion.
// This is the simplest visual proof that temporal-PWM grayscale is working.
class GradientRenderer : public Renderer {
    Rect rect;
    int priority;
    bool animate;
public:
    GradientRenderer(Rect _rect, bool _animate = false, int _priority = 0)
        : rect(_rect), priority(_priority), animate(_animate) {}

    void render(uint8_t* buffer, uint16_t y) override {
        int x0 = max(0, -rect.x);
        int x1 = rect.w - max(0, (rect.w + rect.x) - DISPLAY_WIDTH);
        // Quantize to the actual number of shades so the demo shows equal-width
        // bands (one per level), rather than half-width bands at the extremes that
        // round-to-nearest brightness mapping would produce.
        int levels = DisplayDriver::getInstance().getGrayLevels();
        float phase = animate ? RendererManager::getInstance().getCurrentTime() * 0.05f : 0.0f;
        for (int x = x0; x < x1; x++) {
            float t = (float)x / rect.w + phase;
            t -= floorf(t);                       // wrap into [0,1)
            int level = (int)(t * levels);         // 0..levels-1
            if (level > levels - 1) level = levels - 1;
            buffer[x] = (uint8_t)(level * 255 / (levels - 1));
        }
    }

    int getPriority() const override { return priority; }
    Rect getRenderRect() override { return rect; }
};
