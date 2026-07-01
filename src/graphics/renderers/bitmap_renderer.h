#pragma once
#include <Arduino.h>
#include "graphics/base/renderer_manager.h"

// Draws either:
//   * a 1-bit packed bitmap (MSB-first, row-major, like u8g2/Adafruit drawBitmap)
//     at a single brightness, or
//   * an 8-bit grayscale bitmap (1 byte/pixel = brightness 0..255).
// Set via setMono() / setGray(). PROGMEM-safe via pgm_read_byte.
class BitmapRenderer : public Renderer {
    const uint8_t* image = nullptr;
    uint16_t imgW = 0, imgH = 0;
    Rect rect;
    int priority = 0;
    bool mono = true;
    uint8_t fg = 255;   // brightness for set bits in mono mode
public:
    BitmapRenderer(Rect _rect, int _priority = 0) : rect(_rect), priority(_priority) {}

    void setMono(const uint8_t* img, uint16_t w, uint16_t h, uint8_t brightness = 255) {
        image = img; imgW = w; imgH = h; mono = true; fg = brightness;
    }
    void setGray(const uint8_t* img, uint16_t w, uint16_t h) {
        image = img; imgW = w; imgH = h; mono = false;
    }
    void setRect(Rect _rect) { rect = _rect; }

    void render(uint8_t* buffer, uint16_t y) override {
        if (!image) return;
        int imgY = y - rect.y;
        if (imgY < 0 || imgY >= imgH) return;

        int x0 = max(0, -rect.x);
        int x1 = min((int)imgW, DISPLAY_WIDTH - rect.x);

        if (mono) {
            const uint8_t rowBytes = (imgW + 7) >> 3;
            const uint8_t* row = image + imgY * rowBytes;
            for (int x = x0; x < x1; x++) {
                if (pgm_read_byte(row + (x >> 3)) & (0x80 >> (x & 7)))
                    buffer[x] = fg;
            }
        } else {
            const uint8_t* row = image + imgY * imgW;
            for (int x = x0; x < x1; x++) {
                uint8_t v = pgm_read_byte(row + x);
                if (v) buffer[x] = v;   // 0 = transparent, otherwise blit brightness
            }
        }
    }

    int getPriority() const override { return priority; }
    Rect getRenderRect() override { return rect; }
};
