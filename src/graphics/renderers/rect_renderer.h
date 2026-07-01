#include <Arduino.h>
#include "graphics/base/renderer_manager.h"
#include <cmath>

#pragma once
// Ported from ProjectVaporwave: identical geometry, color is now an 8-bit
// brightness instead of a packed RGB565 value.
class RectRenderer : public Renderer {
private:
    Rect rect;
    Rect rectWithThickness;
    Rect roundRect;
    Rect smallRoundRect;
    int8_t radiusExt;
    int8_t radiusInt;
public:
    uint8_t color;
    int8_t thickness;
    int priority;

    RectRenderer(uint8_t _color, int8_t _thickness, Rect _rect, int8_t _radius, int _priority = 0)
        : radiusExt(_radius), color(_color), thickness(_thickness), priority(_priority), rect(_rect) {
        setRect(rect);
    }

    void setRect(Rect _rect) {
        rect = _rect;
        roundRect = rect.applyPadding(radiusExt);
        radiusInt = max(0, radiusExt - thickness);
        smallRoundRect = rect.applyPadding(thickness + radiusInt);
        rectWithThickness = rect.applyPadding(thickness);
    }

    void render(uint8_t* buffer, uint16_t y) override {
        int ww = rect.w / 2 + 1;
        int buffer_min_ind = max(0, -rect.x);
        int buffer_max_ind = rect.w - max(0, (rect.w + rect.x) - DISPLAY_WIDTH);

        if (radiusExt <= 0) {
            int dy = y - rect.y;
            int dy2 = rect.y + rect.h - y - 1;
            if (thickness < 0 || dy < thickness || dy2 < thickness) {
                for (int x = 0; x < ww; x++) {
                    if (x >= buffer_min_ind && x < buffer_max_ind) buffer[x] = color;
                    int ind = rect.w - x - 1;
                    if (ind >= buffer_min_ind && ind < buffer_max_ind) buffer[ind] = color;
                }
            } else {
                for (int x = 0; x < thickness; x++) {
                    if (x >= buffer_min_ind && x < buffer_max_ind) buffer[x] = color;
                    int ind = rect.w - x - 1;
                    if (ind >= buffer_min_ind && ind < buffer_max_ind) buffer[ind] = color;
                }
            }
        } else {
            int dy = y - rect.y;
            int dy2 = rect.y + rect.h - y - 1;
            int tr = thickness + radiusInt;
            if (thickness < 0 || dy < tr || dy2 < tr) {
                for (int x = 0; x < ww; x++)
                    if (sampleRoundRect(x + rect.x, y)) {
                        if (x >= buffer_min_ind && x < buffer_max_ind) buffer[x] = color;
                        int ind = rect.w - x - 1;
                        if (ind >= buffer_min_ind && ind < buffer_max_ind) buffer[ind] = color;
                    }
            } else {
                for (int x = 0; x < tr; x++) {
                    if (sampleRoundRect(x + rect.x, y)) {
                        if (x >= buffer_min_ind && x < buffer_max_ind) buffer[x] = color;
                        int ind = rect.w - x - 1;
                        if (ind >= buffer_min_ind && ind < buffer_max_ind) buffer[ind] = color;
                    }
                }
            }
        }
    }

    bool sampleRoundRect(uint16_t x, uint16_t y) {
        return thickness < 0
            ? (smallRoundRect.contains(x, y) || roundRect.containsWithInRoundBoundry(x, y, radiusExt))
            : (!(smallRoundRect.contains(x, y) || smallRoundRect.containsWithInRoundBoundry(x, y, radiusInt)) &&
               roundRect.containsWithInRoundBoundry(x, y, radiusExt));
    }

    int getPriority() const override { return priority; }
    Rect getRenderRect() override { return rect; }
};
