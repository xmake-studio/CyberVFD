// renderer_manager.h
//
// Ported from ProjectVaporwave's RGB565 pipeline to the GP1247AI's grayscale
// pipeline. The only structural change: the frame buffer is a single full-frame
// 8-bit (brightness 0..255) buffer instead of a chunked RGB565 buffer. Renderers
// write brightness bytes; DisplayDriver turns them into temporally-PWM'd 1-bit
// sub-frames (see display_driver.h).
//
#ifndef RENDERER_MANAGER_H
#define RENDERER_MANAGER_H

#include <vector>
#include <memory>
#include <stdint.h>
#include "display_driver.h"
#include "Arduino.h"

struct Rect {
    int16_t x, y, w, h;
    Rect(int16_t x = 0, int16_t y = 0, int16_t w = 0, int16_t h = 0)
        : x(x), y(y), w(w), h(h) {}

    static Rect fromFloatsRound(float x, float y, float w, float h) {
        return Rect(round(x), round(y), round(w), round(h));
    }

    bool intersects(const Rect& other) const {
        return x < other.x + other.w && other.x < x + w &&
               y < other.y + other.h && other.y < y + h;
    }

    bool contains(int16_t px, int16_t py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }

    bool contains(int16_t px, int16_t py, uint8_t roundness) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }

    void closestPointInside(int16_t px, int16_t py, int16_t* opx, int16_t* opy) const {
        *opx = constrain(px, x, x + w - 1);
        *opy = constrain(py, y, y + h - 1);
    }

    void closestPointOnBoundry(int16_t px, int16_t py, int16_t* opx, int16_t* opy) const {
        if (!contains(px, py)) {
            closestPointInside(px, py, opx, opy);
        } else {
            int16_t nxd = px - x;
            int16_t pxd = x + w - px - 1;
            int16_t nyd = py - y;
            int16_t pyd = y + h - py - 1;
            int16_t md = min(nxd, min(pxd, min(nyd, pyd)));
            *opx = px;
            *opy = py;
            if (nxd == md)      *opx = x;
            else if (pxd == md) *opx = x + w - 1;
            else if (nyd == md) *opy = y;
            else                *opy = y + h - 1;
        }
    }

    bool containsWithIn(int16_t px, int16_t py, int16_t within) const {
        int16_t cpx, cpy;
        closestPointInside(px, py, &cpx, &cpy);
        int16_t dist = max(abs(cpx - px), abs(cpy - py));
        return dist <= within;
    }

    bool containsWithInBoundry(int16_t px, int16_t py, int16_t within) const {
        int16_t cpx, cpy;
        closestPointOnBoundry(px, py, &cpx, &cpy);
        int16_t dist = max(abs(cpx - px), abs(cpy - py));
        return dist <= within;
    }

    bool containsWithInRoundBoundry(int16_t px, int16_t py, int16_t within) const {
        int16_t cpx, cpy;
        closestPointOnBoundry(px, py, &cpx, &cpy);
        int16_t dx = cpx - px;
        int16_t dy = cpy - py;
        int16_t dist = dx * dx + dy * dy;
        return dist <= within * within;
    }

    bool containsWithinInsideBoundry(int16_t px, int16_t py, int16_t within) const {
        return contains(px, py) && containsWithInBoundry(px, py, within);
    }

    Rect intersection(const Rect& other) const {
        int16_t x1 = (x > other.x) ? x : other.x;
        int16_t y1 = (y > other.y) ? y : other.y;
        int16_t x2 = (x + w < other.x + other.w) ? x + w : other.x + other.w;
        int16_t y2 = (y + h < other.y + other.h) ? y + h : other.y + other.h;
        if (x2 > x1 && y2 > y1) return Rect(x1, y1, x2 - x1, y2 - y1);
        return Rect();
    }

    static bool isEmpty(const Rect& r) {
        return r.x == 0 && r.y == 0 && r.w == 0 && r.h == 0;
    }

    Rect encapsulate(const Rect& o) const {
        if (isEmpty(o)) return Rect(x, y, w, h);
        if (isEmpty(*this)) return o;
        auto nx = min(x, o.x);
        auto ny = min(y, o.y);
        auto mpx = max(x + w, o.x + o.w);
        auto mpy = max(y + h, o.y + o.h);
        return Rect(nx, ny, mpx - nx, mpy - ny);
    }

    Rect applyPadding(int16_t p) const { return applyPadding(p, p, p, p); }
    Rect applyPadding(int16_t x, int16_t y) const { return applyPadding(x, x, y, y); }
    Rect applyPadding(int16_t left, int16_t right, int16_t top, int16_t bottom) const {
        return Rect(x + left, y + top, w - left - right, h - top - bottom);
    }

    Rect move(int16_t ox, int16_t oy) const { return Rect(x + ox, y + oy, w, h); }

    Rect lerpTo(const Rect& o, float p) {
        float p2 = 1.0F - p;
        return fromFloatsRound(x * p2 + o.x * p, y * p2 + o.y * p, w * p2 + o.w * p, h * p2 + o.h * p);
    }

    Rect fromCenterSize(uint16_t cx, uint16_t cy, uint16_t w, uint16_t h) {
        Rect rect;
        rect.x = cx + w / 2;
        rect.y = cy + h / 2;
        rect.w = w;
        rect.h = h;
        return rect;
    }

    Rect cropSizeAndAlign(int16_t nw, int16_t nh, int8_t a_x, int8_t a_y) const {
        int16_t nx, ny;
        nw = min(nw, w);
        nh = min(nh, h);
        switch (a_x) {
            case -1: nx = x; break;
            case 0:  nx = x + (w - nw) / 2; break;
            case 1:  nx = x + w - nw; break;
        }
        switch (a_y) {
            case -1: ny = y; break;
            case 0:  ny = y + (h - nh) / 2; break;
            case 1:  ny = y + h - nh; break;
        }
        return Rect(nx, ny, nw, nh);
    }

    Rect cropSizeAndAlignF(int16_t nw, int16_t nh, float a_x, float a_y) const {
        int16_t nx, ny;
        nw = min(nw, w);
        nh = min(nh, h);
        nx = x + round((w - nw) * a_x);
        ny = y + round((h - nh) * a_y);
        return Rect(nx, ny, nw, nh);
    }

    bool isEmpty() const { return w <= 0 || h <= 0; }
};

// A Renderer draws into the 8-bit (brightness) frame buffer. Two paths, exactly
// as in the source pipeline:
//   render(rowPtr, y)      - called once per scanline of the renderer's rect;
//                            rowPtr already points at (rect.x, y).
//   render_area(buf, clip) - called once with the whole frame buffer + clip rect
//                            (used by the GFX text renderer, which needs the full
//                            canvas to lay out glyphs).
class Renderer {
public:
    virtual ~Renderer() = default;
    virtual void render(uint8_t* buffer, uint16_t y) {}
    virtual void render_area(uint8_t* buffer, Rect clip) {}
    virtual int getPriority() const = 0;
    virtual Rect getRenderRect();
    virtual void onStartFrame();
    virtual void onEndFrame();
};

class RendererManager {
public:
    static RendererManager& getInstance();

    const Rect screenRect = Rect(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT);

    void begin();
    uint32_t renderFrame();

    void addRenderer(std::shared_ptr<Renderer> renderer);
    void removeRenderer(std::shared_ptr<Renderer> renderer);
    void removeAllRenderers();

    // Time API (stable during a frame).
    float getCurrentTime() const { return currentTime_; }
    float getDeltaTime() const { return deltaTime_; }

    void setEncoderData(int delta, bool press) { encDelta = delta; encPress = press; }
    int getEncoderDelta() const { return encDelta; }
    bool getEncoderPress() const { return encPress; }

    // Convenience: clamp/identity for a brightness value (kept for parity with the
    // RGB pipeline's color helpers; brightness is already a 0..255 byte).
    static inline uint8_t gray(uint8_t v) { return v; }

    uint8_t* drawBuffer = nullptr;

private:
    RendererManager() = default;
    ~RendererManager() = default;
    RendererManager(const RendererManager&) = delete;
    RendererManager& operator=(const RendererManager&) = delete;

    std::vector<std::shared_ptr<Renderer>> renderers_;

    float currentTime_ = 0;
    float deltaTime_ = 0;
    float lastFrameTime_ = 0;

    int encDelta = 0;
    bool encPress = false;
};

#endif // RENDERER_MANAGER_H
