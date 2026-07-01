#include <Arduino.h>

#include "graphics/base/display_driver.h"
#include "graphics/base/renderer_manager.h"
#include "graphics/renderers/text_renderer.h"
#include "graphics/renderers/rect_renderer.h"
#include "graphics/renderers/bitmap_renderer.h"
#include "graphics/renderers/gradient_renderer.h"
#include "graphics/renderers/solid_renderer.h"
#include "render_defines.h"
#include "logo.h"

// Full-screen tone cycler for diagnosing level-specific flicker / edge bands.
static std::shared_ptr<SolidRenderer> g_tone;
static std::shared_ptr<TextRenderer> g_toneLabel;

// ---------------------------------------------------------------------------
// CyberVFD graphics demo.
//
// Pipeline ported from ProjectVaporwave (Adafruit-GFX based, scanline renderers)
// and re-targeted at the Futaba GP1247AI VFD with N-bit grayscale via temporal
// PWM. The renderers draw 8-bit brightness into a full-frame buffer; the driver
// (display_driver.cpp) pushes one 1-bit sub-frame per hardware vsync (INT/GPIO8).
//
// Grayscale depth is set by GRAY_SUBFRAMES (display_driver.h) or at runtime via
// DisplayDriver::setGraySubframes(). Watch the serial monitor for the measured
// VFD refresh and the resulting perceived FPS; if a depth flickers, lower it.
// ---------------------------------------------------------------------------

void setup() {
    Serial.begin(115200);
    uint32_t tboot = millis();
    while (!Serial && millis() - tboot < 2000) {}  // wait briefly for USB CDC
    delay(300);
    Serial.println("\n[boot] setup() start");

    // High-voltage / filament DC-DC enable (kept from the original sketch).
    pinMode(0, OUTPUT);
    digitalWrite(0, 1);

    // LED relay enable (all three toggled together).
    pinMode(20, OUTPUT);
    pinMode(21, OUTPUT);
    pinMode(10, OUTPUT);
    digitalWrite(20, 0);
    digitalWrite(21, 0);
    digitalWrite(10, 0);

    Serial.println("[boot] DisplayDriver.begin()");
    DisplayDriver::getInstance().begin();
    Serial.println("[boot] RendererManager.begin()");
    RendererManager& rm = RendererManager::getInstance();
    rm.begin();

    // --- Splash: full-screen logo for ~1.5s ---
    Serial.println("[boot] splash");
    auto logo = std::make_shared<BitmapRenderer>(Rect(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT), 0);
    logo->setMono(untitled_256x64, 256, 64, accent_color);
    rm.addRenderer(logo);
    uint32_t t0 = millis();
    while (millis() - t0 < 1500) rm.renderFrame();
    rm.removeAllRenderers();
    Serial.println("[boot] splash done, building demo scene");

    // --- Tone-cycle diagnostic scene ---
    // Full-screen solid tone (background) that loop() cycles through every level.
    g_tone = std::make_shared<SolidRenderer>(Rect(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT), 0);
    rm.addRenderer(g_tone);
    // A label (full brightness, so it never flickers) showing the current level.
    g_toneLabel = std::make_shared<TextRenderer>(
        accent_color, Rect(0, 0, VISIBLE_WIDTH, VISIBLE_HEIGHT), 12, true,
        ALIG_CENTER, ALIG_CENTER, "", 1, 1 /*outline for contrast on any tone*/);
    rm.addRenderer(g_toneLabel);
    Serial.println("[boot] setup() done");
}

void loop() {
    RendererManager& rm = RendererManager::getInstance();
    DisplayDriver& d = DisplayDriver::getInstance();

    // Step the full-screen tone through the apparent shades, holding each ~2s so it's
    // easy to tell a steady (dithered) gray from actual flicker. With 4 temporal
    // levels + 2x2 dither there are (4-1)*4+1 = 13 apparent shades.
    const int SHADES = 13;
    static int shownShade = -1;
    int shade = (int)((millis() / 2000) % (uint32_t)SHADES);
    if (shade != shownShade) {
        shownShade = shade;
        uint8_t v = (uint8_t)(shade * 255 / (SHADES - 1));
        g_tone->brightness = v;
        g_toneLabel->setText("shade " + String(shade) + "/" + String(SHADES - 1) + "  v" + String(v));
    }

    rm.renderFrame();
    // Cap UI rendering to ~60 fps. The sub-frame sender runs independently off the
    // VFD vsync; spinning renderFrame() flat-out just wastes CPU and adds jitter to
    // the sender's timing (which is what causes halftones to "skip").
    delay(16);

    static uint32_t last = 0;
    static uint32_t lastInt = 0;
    if (millis() - last > 1000) {
        uint32_t now = millis();
        uint32_t ic = d.getIntCount();
        float trueHz = (ic - lastInt) * 1000.0f / (now - last);   // real vsync rate
        lastInt = ic;
        last = now;
        Serial.printf("INT(true vsync)=%.1f Hz  perceived=%.1f fps  levels=%u  heap=%u\n",
                      trueHz, trueHz / d.getCycleFrames(),
                      d.getGrayLevels(), esp_get_free_heap_size());
    }
}
