// renderer_manager.cpp
#include "renderer_manager.h"
#include <cstring>
#include <algorithm>
#if defined(ESP32)
#include "esp_timer.h"
static inline uint64_t nowUs() { return esp_timer_get_time(); }
#else
static inline uint64_t nowUs() { return time_us_64(); }
#endif

// Default no-op implementations for the Renderer base.
Rect Renderer::getRenderRect() { return RendererManager::getInstance().screenRect; }
void Renderer::onStartFrame() {}
void Renderer::onEndFrame() {}

RendererManager& RendererManager::getInstance() {
    static RendererManager instance;
    return instance;
}

void RendererManager::begin() {
    drawBuffer = (uint8_t*)malloc(DISPLAY_WIDTH * DISPLAY_HEIGHT);
    memset(drawBuffer, 0, DISPLAY_WIDTH * DISPLAY_HEIGHT);
}

void RendererManager::addRenderer(std::shared_ptr<Renderer> renderer) {
    renderers_.push_back(renderer);
    std::sort(renderers_.begin(), renderers_.end(),
        [](const std::shared_ptr<Renderer>& a, const std::shared_ptr<Renderer>& b) {
            return a->getPriority() < b->getPriority();
        });
}

void RendererManager::removeRenderer(std::shared_ptr<Renderer> renderer) {
    renderers_.erase(std::remove(renderers_.begin(), renderers_.end(), renderer),
                     renderers_.end());
}

void RendererManager::removeAllRenderers() {
    renderers_.clear();
}

uint32_t RendererManager::renderFrame() {
    // Freeze time for the whole frame.
    float now = (nowUs() / 1000.0F); // ms
    deltaTime_ = (lastFrameTime_ == 0) ? 0.1F : (now - lastFrameTime_);
    currentTime_ = now;
    lastFrameTime_ = now;

    const auto renderers = renderers_;

    for (auto& r : renderers) r->onStartFrame();

    memset(drawBuffer, 0, DISPLAY_WIDTH * DISPLAY_HEIGHT);

    for (auto& r : renderers) {
        Rect rect = r->getRenderRect();
        if (!rect.intersects(screenRect)) continue;

        // Whole-frame path (e.g. GFX text layout).
        r->render_area(drawBuffer, screenRect);

        // Per-scanline path, clipped to the screen.
        int y0 = max<int>(0, rect.y);
        int y1 = min<int>(DISPLAY_HEIGHT, rect.y + rect.h);
        for (int y = y0; y < y1; y++) {
            r->render(drawBuffer + y * DISPLAY_WIDTH + rect.x, y);
        }
    }

    for (auto& r : renderers) r->onEndFrame();

    // Hand the finished brightness frame to the grayscale/INT-sync driver.
    DisplayDriver::getInstance().present(drawBuffer);

    return deltaTime_;
}
