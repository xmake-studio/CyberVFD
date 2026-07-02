// display_driver.h
//
// Driver for the Futaba GP1247AI VFD (253x63, 1-color) on ESP32-C3.
//
// The panel itself is purely 1-bit (a pixel is either lit or dark). This driver
// fakes N-bit grayscale by *temporal PWM*: every hardware frame it pushes a
// different 1-bit sub-frame, and a pixel of brightness B is lit in
// round(B * GRAY_SUBFRAMES / 255) out of GRAY_SUBFRAMES sub-frames, spread evenly
// across the cycle. Averaged by the eye (and the phosphor) this looks like gray.
//
// Sub-frames are pushed in lock-step with the panel's own scan using the INT
// (frame-sync / vsync) output, wired to PIN_NUM_INT. The init sequence enables
// that output (command 0x08), a GPIO interrupt fires once per hardware frame,
// and a dedicated FreeRTOS task streams the next sub-frame over hardware SPI.
//
#ifndef DISPLAY_DRIVER_H
#define DISPLAY_DRIVER_H

#include <stdint.h>
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"

// ---- GP1247AI wiring (identical to the original u8g2 setup) ----
#define LCD_HOST        SPI2_HOST
#define PIN_NUM_CLK     1
#define PIN_NUM_MOSI    3   // DIO
#define PIN_NUM_CS      2
#define PIN_NUM_RST     4
#define PIN_NUM_INT     8   // frame-sync (vsync) output FROM the VFD

// GRAM is 256x64; the visible area is 253x63. We render/address the full GRAM
// (matches the original u8g2 driver); the extra columns/rows are simply off-screen.
#define DISPLAY_WIDTH   256
#define DISPLAY_HEIGHT  64
#define VISIBLE_WIDTH   253
#define VISIBLE_HEIGHT  63

#define GRAM_PAGES      (DISPLAY_HEIGHT / 8)              // 8 vertical bytes per column
#define GRAM_DATA_BYTES (DISPLAY_WIDTH * GRAM_PAGES)      // 256 * 8 = 2048

// Grayscale via temporal PWM: a pixel of level L (0..LEVELS-1) is lit in L of the
// (LEVELS-1) sub-frames per cycle, spread evenly (Bresenham). One sub-frame is shown
// per displayed step (clean page-flip, constant global brightness), so:
//   perceived cycle = vsync / ((LEVELS-1) * VFD_VSYNC_DIV).
// At ~198Hz: 2 levels=198Hz, 4 levels=66Hz, 8 levels=28Hz.
// (Per-frame dimming-register weighting was tried to pack more levels into fewer
// frames, but the panel's dimming curve is concave -> non-monotonic brightness, so
// plain temporal PWM with a constant dimming is what we use. 4 levels @66Hz is the
// practical sweet spot: monotonic, steady whites, minimal flicker on real content.)
#ifndef VFD_GRAY_LEVELS
#define VFD_GRAY_LEVELS  4
#endif

// Hold each sub-frame for this many vsync periods before advancing (1 = every frame).
#ifndef VFD_VSYNC_DIV
#define VFD_VSYNC_DIV  1
#endif

// Ordered (Bayer 4x4) spatial dithering. Adds ~ (levels-1)*16 apparent shades on
// top of the temporal levels by spatially alternating neighbouring levels -- more
// tonal depth on gradients/images with NO extra flicker (temporal depth unchanged).
// 1 = on, 0 = off (plain rounding).
#ifndef VFD_DITHER
#define VFD_DITHER  1
#endif

class DisplayDriver {
public:
    static DisplayDriver& getInstance();

    void begin();

    // Hand a freshly rendered 8-bit (brightness 0..255) full-frame buffer to the
    // driver. Buffer is DISPLAY_WIDTH*DISPLAY_HEIGHT bytes, row-major.
    // Returns immediately; the INT-synced task streams the sub-frames.
    void present(const uint8_t* frame);

    // Measured sender (sub-frame send) rate and the resulting perceived
    // grayscale-cycle frequency (= sender rate / number of bit-planes).
    float getRefreshHz() const { return refreshHz_; }
    // Frames per full grayscale cycle = sub-frames * vsync-hold.
    uint16_t getCycleFrames() const { return (uint16_t)subframes_ * VFD_VSYNC_DIV; }
    float getPerceivedFps() const { return refreshHz_ / (float)getCycleFrames(); }
    // True vsync/INT pulse count (incremented in the ISR), independent of how fast
    // we can actually send sub-frames. Use to measure the real panel frame rate.
    uint32_t getIntCount() const { return intCount_; }

    // Grayscale depth in levels (2..). Sub-frames per cycle = levels-1.
    void setGrayLevels(uint16_t n);
    uint16_t getGrayLevels() const { return (uint16_t)subframes_ + 1; }

    // 180-degree rotation (the panel is typically mounted upside-down; the old
    // u8g2 sketch used U8G2_R2). Defaults to true to match that mounting.
    void setRotate180(bool on) { rotate180_ = on; }

    // Global hardware brightness via the panel's dimming register (0xA0). 0 = dimmest,
    // 255 = full. Applied by the sender task in the vsync gap (SPI-bus safe); the call
    // itself is non-blocking. This is a single global dim, not per-plane weighting, so
    // the panel's concave dimming curve is not a problem here.
    void setDimming(uint8_t level) { dimValue_ = level; dimPending_ = true; }
    uint8_t getDimming() const { return dimValue_; }

private:
    DisplayDriver() = default;
    ~DisplayDriver() = default;
    DisplayDriver(const DisplayDriver&) = delete;
    DisplayDriver& operator=(const DisplayDriver&) = delete;

    void initSpi();
    void initVfd();
    void initSync();
    void sendCmd(const uint8_t* bytes, size_t len);  // one CS-framed command transfer
    void buildPattern();
    void computeLevels();                            // bufFront_ (+dither) -> levelFrame_, once per cycle
    void renderSubframe(uint8_t s, uint8_t yoff, uint8_t* buf); // levelFrame_ sub-frame -> packed GRAM bytes
    void flipTo(uint8_t yoff);                       // atomically show GRAM page at row yoff

    static void IRAM_ATTR intIsr(void* arg);
    static void senderTaskEntry(void* arg);
    void senderTask();

    spi_device_handle_t spi_ = nullptr;

    // Triple-buffered 8-bit source frames (brightness). present() writes bufWrite_,
    // the sender reads bufFront_, bufReady_ is the handoff. Only pointers are
    // swapped (under frameMux_), so the buffer being written is never the one being
    // read -> no tearing from the present()/sender race.
    uint8_t* bufFront_ = nullptr;     // sender reads this
    uint8_t* bufReady_ = nullptr;     // latest complete frame, waiting to be shown
    uint8_t* bufWrite_ = nullptr;     // present() rotates/copies into this
    volatile bool haveNewFrame_ = false;
    portMUX_TYPE frameMux_ = portMUX_INITIALIZER_UNLOCKED;

    // Two DMA scratch buffers (4 header bytes 0xF0,X,Y,C + 2048 GRAM data bytes each)
    // so we can render sub-frame N+1 while sub-frame N is still streaming out by DMA.
    uint8_t* gramA_ = nullptr;
    uint8_t* gramB_ = nullptr;

    uint8_t subframes_ = VFD_GRAY_LEVELS - 1;  // PWM sub-frames per cycle; levels = subframes_+1
    bool rotate180_ = true;

    // Runtime dimming (0xA0). setDimming() flags a pending value; the sender task
    // issues the command in the bus-idle vsync gap. Init sets the register to max.
    volatile uint8_t dimValue_ = 0xFF;
    volatile bool dimPending_ = false;

    uint8_t* pattern_ = nullptr;      // [subframe * (subframes_+1) + level] -> 0/1 (Bresenham spread)
    uint8_t* levelFrame_ = nullptr;   // per-pixel dithered level 0..subframes_ (recomputed per cycle)
    uint16_t bayerBias_[4];           // 2x2 ordered-dither bias added before quantizing to a level
    uint8_t ditherLut_[4][256];       // [ditherPos][brightness] -> level, precomputed (no per-pixel divide)

    SemaphoreHandle_t frameSem_ = nullptr;
    volatile uint32_t intCount_ = 0;
    float refreshHz_ = 0;
};

#endif // DISPLAY_DRIVER_H
