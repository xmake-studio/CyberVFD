#include <Arduino.h>
#include "graphics/base/renderer_manager.h"
#include <cmath>
#include "Adafruit_GFX.h"
#include "graphics/base/TextRenderUtils.h"

#pragma once
// Ported from ProjectVaporwave. Draws Adafruit-GFX text straight into the
// brightness frame buffer by pointing a GFXcanvas8 at it (8-bit = grayscale,
// where `color` is the glyph brightness 0..255). `outline` draws a dark halo
// first for legibility on busy backgrounds.
class TextRenderer : public Renderer {
    uint8_t color;
    Rect rect;
    int priority;
    int8_t alx, aly;
    int8_t fontSize;
    bool boldFont;
    String text;
    Rect renderRect;
    int outline;
public:

    TextRenderer(uint8_t _color, Rect _rect, int8_t _fontSize, bool _boldFont,
                 int8_t _alx = ALIG_CENTER, int8_t _aly = ALIG_CENTER, String _text = "",
                 int _priority = 0, int outline = 0)
        : color(_color), rect(_rect), priority(_priority), alx(_alx), aly(_aly),
          fontSize(_fontSize), boldFont(_boldFont), text(_text), outline(outline) {
        renderRect = _rect;
    }

    Rect setText(String txt) {
        text = txt;
        renderRect = rect;
        return renderRect;
    }

    void reAlignText(Rect inRect, float a_x, float a_y) {
        const auto old_rect = rect;
        rect = inRect.cropSizeAndAlignF(rect.w, rect.h, a_x, a_y);
        renderRect.move(rect.x - old_rect.x, rect.y - old_rect.y);
    }

    void render_area(uint8_t* buffer, Rect clip) override {
        auto canvas = new GrayCanvas(clip.w, clip.h, false);
        canvas->attach(buffer);
        setTextHeight(canvas, fontSize, boldFont);

        if (outline > 0) {
            canvas->setTextColor(0);
            drawTextInRect(canvas, text, Rect(rect.x - outline, rect.y - clip.y - outline, rect.w, rect.h), alx, aly);
            drawTextInRect(canvas, text, Rect(rect.x - outline, rect.y - clip.y + outline, rect.w, rect.h), alx, aly);
            drawTextInRect(canvas, text, Rect(rect.x + outline, rect.y - clip.y - outline, rect.w, rect.h), alx, aly);
            drawTextInRect(canvas, text, Rect(rect.x + outline, rect.y - clip.y + outline, rect.w, rect.h), alx, aly);
        }

        canvas->setTextColor(color);
        drawTextInRect(canvas, text, Rect(rect.x, rect.y - clip.y, rect.w, rect.h), alx, aly);

        delete canvas;
    }

    int getPriority() const override { return priority; }
    Rect getRenderRect() override { return renderRect; }
};
