#include <Arduino.h>

#include "graphics/base/display_driver.h"
#include "graphics/base/renderer_manager.h"
#include "graphics/renderers/text_renderer.h"
#include "graphics/renderers/rect_renderer.h"
#include "graphics/renderers/bitmap_renderer.h"
#include "graphics/renderers/gradient_renderer.h"
#include "graphics/renderers/solid_renderer.h"
#include "graphics/renderers/vfd_monitor_renderer.h"
#include "render_defines.h"
#include "board_config.h"
#include "serial_ingest.h"
#include "device_control.h"
#include "logo.h"

static std::shared_ptr<VfdMonitorRenderer> g_monitor;
static SerialIngest g_ingest;
static DeviceControl g_ctrl;

#if HAS_BACKLIGHT
static const uint8_t kBacklightPins[] = BACKLIGHT_PINS;
static void setBacklight(bool on) {
    for (uint8_t p : kBacklightPins) digitalWrite(p, (on != BACKLIGHT_ACTIVE_LOW) ? HIGH : LOW);
}
#endif

// Apply panel power to the hardware. HV/filament DC-DC (PIN_HV_EN) is active-high.
// The backlight (boards that have one) only lights when the panel is on AND the
// user has it enabled.
static void setPanelPower(bool on, bool backlight) {
    digitalWrite(PIN_HV_EN, on ? HIGH : LOW);
#if HAS_BACKLIGHT
    setBacklight(on && backlight);
#else
    (void)backlight;
#endif
}

// ---------------------------------------------------------------------------
// CyberVFD graphics demo.
//
// Pipeline ported from ProjectVaporwave (Adafruit-GFX based, scanline renderers)
// and re-targeted at the Futaba GP1247AI VFD with N-bit grayscale via temporal
// PWM. The renderers draw 8-bit brightness into a full-frame buffer; the driver
// (display_driver.cpp) pushes one 1-bit sub-frame per hardware vsync (INT pin).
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

    // High-voltage / filament DC-DC enable, off until the PC agent connects.
    pinMode(PIN_HV_EN, OUTPUT);
    digitalWrite(PIN_HV_EN, LOW);

#if HAS_BACKLIGHT
    for (uint8_t p : kBacklightPins) pinMode(p, OUTPUT);
    setBacklight(false);
#endif

    Serial.println("[boot] DisplayDriver.begin()");
    DisplayDriver::getInstance().begin();
    Serial.println("[boot] RendererManager.begin()");
    RendererManager& rm = RendererManager::getInstance();
    rm.begin();

    // --- Splash: full-screen logo for ~1.5s ---
    /*
    Serial.println("[boot] splash");
    auto logo = std::make_shared<BitmapRenderer>(Rect(0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT), 0);
    logo->setMono(untitled_256x64, 256, 64, accent_color);
    rm.addRenderer(logo);
    uint32_t t0 = millis();
    while (millis() - t0 < 1500) rm.renderFrame();
    rm.removeAllRenderers();
    Serial.println("[boot] splash done, building monitor scene");
    */

    // --- VFD system monitor (design_handoff_vfd_monitor, layout 1a / GRID) ---
    // Fed live from the PC agent over serial; panel powers down when idle.
    g_monitor = std::make_shared<VfdMonitorRenderer>(0);
    rm.addRenderer(g_monitor);
    Serial.println("[boot] setup() done");
}

void loop() {
    RendererManager& rm = RendererManager::getInstance();

    // Drain any incoming metrics/handshake/control from the PC agent (non-blocking).
    if (g_monitor) g_ingest.pump(*g_monitor, g_ctrl);

    // Panel is on when live data is flowing AND the user hasn't forced it off.
    // (setPanelPower's digitalWrites are idempotent, so re-applying each loop is
    //  cheap and keeps the backlight state in sync with g_ctrl.)
    bool live = g_monitor && g_monitor->isLive();
    bool wantOn = live && g_ctrl.masterOn;
    setPanelPower(wantOn, g_ctrl.backlight);

    static bool powered = true;  // panel is on after the boot splash
    if (wantOn != powered) {
        powered = wantOn;
        if (wantOn) g_ctrl.setBrightness(g_ctrl.brightness); // re-assert dim after power-on
        Serial.println(wantOn ? "[panel] ON" : "[panel] OFF");
    }

    if (powered) {
        rm.renderFrame();
        // Cap UI rendering to ~60 fps. The sub-frame sender runs independently off
        // the VFD vsync; spinning renderFrame() flat-out just wastes CPU and adds
        // jitter to the sender's timing (what makes halftones "skip").
        delay(16);
    } else {
        delay(50);  // idle: keep polling serial for the PC agent to reconnect
    }
}
