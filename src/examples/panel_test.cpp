// Standalone GP1247AI test. No desktop agent or graphics library required.
#include <Arduino.h>
#include "graphics/base/display_driver.h"

static uint8_t frame[DISPLAY_HEIGHT][DISPLAY_WIDTH];
static bool running = false;
static uint32_t started, sampledAt, pulses;
static constexpr uint32_t durationMs = 30000;

static void drawPattern(uint32_t elapsed) {
    const int marker = (elapsed / 25) % VISIBLE_WIDTH;
    for (int y = 0; y < VISIBLE_HEIGHT; ++y) {
        for (int x = 0; x < VISIBLE_WIDTH; ++x) {
            const bool edge = x == 0 || y == 0 ||
                              x == VISIBLE_WIDTH - 1 || y == VISIBLE_HEIGHT - 1;
            uint8_t value = 0;
            if (y >= 12 && y < 34) value = 85 * (4 * x / VISIBLE_WIDTH);
            if (y >= 38 && y < 49) value = 255 * x / (VISIBLE_WIDTH - 1);
            if (edge || (x == marker && y >= 52)) value = 255;
            frame[y][x] = value;
        }
    }
    DisplayDriver::getInstance().present(&frame[0][0]);
}

void setup() {
    pinMode(PIN_HV_EN, OUTPUT);
    digitalWrite(PIN_HV_EN, LOW);
#if HAS_BACKLIGHT
    const uint8_t pins[] = BACKLIGHT_PINS;
    for (uint8_t pin : pins) {
        pinMode(pin, OUTPUT);
        digitalWrite(pin, BACKLIGHT_ACTIVE_LOW ? HIGH : LOW);
    }
#endif
    Serial.begin(115200);
    DisplayDriver::getInstance().begin();
}

void loop() {
    auto& panel = DisplayDriver::getInstance();
    const uint32_t now = millis();
    const int cmd = Serial.read();
    if (cmd == 't' && !running) {
        drawPattern(0);
        digitalWrite(PIN_HV_EN, HIGH);
        started = now;
        sampledAt = now;
        pulses = panel.getIntCount();
        running = true;
    }
    if (running && (cmd == 's' || now - started >= durationMs)) {
        digitalWrite(PIN_HV_EN, LOW);
        memset(frame, 0, sizeof(frame));
        panel.present(&frame[0][0]);
        running = false;
    }
    if (running) drawPattern(now - started);
    if (now - sampledAt >= 1000) {
        const uint32_t count = panel.getIntCount();
        Serial.print(running ? "HV_EN=1 (s: stop)" : "HV_EN=0 (t: test for 30 s)");
        Serial.print("  INT Hz: ");
        Serial.print((count - pulses) * 1000.0f / (now - sampledAt), 1);
        Serial.print("  sender Hz: ");
        Serial.println(panel.getRefreshHz(), 1);
        pulses = count;
        sampledAt = now;
    }
    delay(20);
}
