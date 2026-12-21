// display_driver.cpp
//
// MCU-independent part of the GP1247AI driver: init sequence, grayscale
// quantization/packing and the vsync-locked sender loop. The SPI/IRQ/task
// plumbing is in display_driver_esp32.cpp / display_driver_rp2040.cpp.
#include "display_driver.h"
#include <Arduino.h>
#include <cstring>
#include <cstdlib>

// ----------------------------------------------------------------------------
// GP1247AI init sequence.
//
// The panel is LSB-first; both transports shift LSB-first, so here we use the
// *logical* command bytes directly
// (no manual bit-swap like the old u8g2 driver had to do).
//
// Each entry is one CS-framed transfer: { length, byte0, byte1, ... }.
// A length of 0 marks the end; a negative length means "delay |len| ms".
// ----------------------------------------------------------------------------
typedef struct {
    int8_t len;            // >0: bytes to send; <0: delay -len ms; 0: end
    uint8_t data[10];
} vfd_cmd_t;

static const vfd_cmd_t gp1247ai_init[] = {
    { 1, { 0xAA } },                                  // Software reset
    { -2, { 0 } },                                    // wait >1ms
    { 2, { 0x78, 0x08 } },                            // Oscillation setting
    { 3, { 0xCC, 0x05, 0x00 } },                      // VFD mode setting
    { 8, { 0xE0, 0xFC, 0x3E, 0x00, 0x20, 0x80, 0x80, 0x80 } }, // Display area setting
    { 5, { 0xB1, 0x20, 0x3F, 0x00, 0x01 } },          // Internal speed setting (stock)
    { 3, { 0xA0, 0xFF, 0xFF } },                      // Project startup value (spec lists 0x03FF)
    { 1, { 0x55 } },                                  // Clear GRAM
    { -15, { 0 } },                                   // wait for clear
    { 3, { 0xC0, 0x00, 0x00 } },                      // Display position offset (DW1)
    { 3, { 0xD0, 0x00, 0x40 } },                      // DW2 position
    { 2, { 0x08, 0x03 } },                            // Frame-sync: ACT=1,INT=1 -> INT HIGH active (vsync out)
    { 2, { 0x80, 0x80 } },                            // Display mode setting
    { 1, { 0x6D } },                                  // Exit standby (start scanning)
    { -1, { 0 } },                                    // wait for OSC
    { 2, { 0x80, 0x80 } },                            // Display mode (clears SC after standby)
    { 0, { 0 } }
};

DisplayDriver& DisplayDriver::getInstance() {
    static DisplayDriver instance;
    return instance;
}

void DisplayDriver::initVfd() {
    pinMode(PIN_VFD_RST, OUTPUT);

    // Hardware reset (Trw >= 1ms, Trth >= 1ms).
    digitalWrite(PIN_VFD_RST, LOW);
    delay(2);
    digitalWrite(PIN_VFD_RST, HIGH);
    delay(2);

    for (const vfd_cmd_t* c = gp1247ai_init; c->len != 0; c++) {
        if (c->len < 0) {
            delay(-c->len + 1);
        } else {
            sendCmd(c->data, c->len);
        }
    }
}

void DisplayDriver::buildPattern() {
    const uint8_t S = subframes_;

    // Ordered-dither bias per 2x2 position (added to v*S before dividing by 255).
    // With dither off, use a constant 128 -> plain round-to-nearest.
    static const uint8_t bayer2[4] = {
        0, 2,
        3, 1 };
    for (int i = 0; i < 4; i++) {
        bayerBias_[i] = VFD_DITHER ? (uint16_t)((2 * bayer2[i] + 1) * 255 / 8) : 128;
    }

    // Precompute brightness -> level per dither position, so computeLevels() is pure
    // table lookups (no per-pixel divide, which was ~3.6ms/frame and jittered timing).
    for (int bi = 0; bi < 4; bi++) {
        for (int v = 0; v < 256; v++) {
            int level = (v * S + bayerBias_[bi]) / 255;
            ditherLut_[bi][v] = (level > S) ? (uint8_t)S : (uint8_t)level;
        }
    }

    // pattern_[s][level]: is a pixel of `level` lit during sub-frame `s`?
    // Bresenham spread: lights exactly `level` of the S sub-frames, evenly (which
    // maximises the flicker frequency for that level).
    free(pattern_);
    pattern_ = (uint8_t*)malloc((size_t)S * (S + 1));
    for (uint8_t s = 0; s < S; s++) {
        uint8_t* row = pattern_ + (size_t)s * (S + 1);
        for (int level = 0; level <= S; level++) {
            row[level] = (uint8_t)(((s + 1) * level) / S - (s * level) / S);
        }
    }
}

void DisplayDriver::setGrayLevels(uint16_t n) {
    if (n < 2) n = 2;
    if (n > 256) n = 256;
    subframes_ = (uint8_t)(n - 1);
    buildPattern();
}

void DisplayDriver::begin() {
    bufFront_ = (uint8_t*)calloc(1, DISPLAY_WIDTH * DISPLAY_HEIGHT);
    bufReady_ = (uint8_t*)calloc(1, DISPLAY_WIDTH * DISPLAY_HEIGHT);
    bufWrite_ = (uint8_t*)calloc(1, DISPLAY_WIDTH * DISPLAY_HEIGHT);
    levelFrame_ = (uint8_t*)calloc(1, DISPLAY_WIDTH * DISPLAY_HEIGHT);
    gramA_      = halAllocDma(GRAM_DATA_BYTES + 4);
    gramB_      = halAllocDma(GRAM_DATA_BYTES + 4);
    // GRAM write header: 0xF0, X=0, Y=(page), C=0x3F (return length 64 = full column).
    uint8_t* grams[2] = { gramA_, gramB_ };
    for (int i = 0; i < 2; i++) {
        grams[i][0] = 0xF0; grams[i][1] = 0x00; grams[i][2] = 0x00; grams[i][3] = 0x3F;
    }

    buildPattern();

    halInitSpi();
    initVfd();
    halStart();
}

void DisplayDriver::present(const uint8_t* frame) {
    if (rotate180_) {
        // Rotate the visible 253x63 area 180 degrees (same result as u8g2 R2).
        memset(bufWrite_, 0, DISPLAY_WIDTH * DISPLAY_HEIGHT);
        for (int y = 0; y < VISIBLE_HEIGHT; y++) {
            const uint8_t* srow = frame + y * DISPLAY_WIDTH;
            uint8_t* drow = bufWrite_ + (VISIBLE_HEIGHT - 1 - y) * DISPLAY_WIDTH + (VISIBLE_WIDTH - 1);
            for (int x = 0; x < VISIBLE_WIDTH; x++) drow[-x] = srow[x];
        }
    } else {
        memcpy(bufWrite_, frame, DISPLAY_WIDTH * DISPLAY_HEIGHT);
    }
    // Publish: hand the just-finished frame to bufReady_ (pointer swap only).
    halLockFrame();
    uint8_t* tmp = bufWrite_;
    bufWrite_ = bufReady_;
    bufReady_ = tmp;
    haveNewFrame_ = true;
    halUnlockFrame();
}

// Issue the Display-Position-Offset command (0xC0) to atomically show the GRAM
// page whose top row is `yoff` (0 or DISPLAY_HEIGHT). This is the double-buffer
// page flip: a few bytes, completes between scans, so no tearing.
void DisplayDriver::flipTo(uint8_t yoff) {
    uint8_t cmd[3] = { 0xC0, 0x00, yoff };
    sendCmd(cmd, sizeof(cmd));
}

// Quantize the active 8-bit brightness frame (bufFront_) into per-pixel levels
// (0..subframes_) with 2x2 ordered dithering, once per grayscale cycle. Doing the
// (relatively costly) multiply/divide here -- once per frame instead of once per
// sub-frame -- keeps the per-sub-frame packing a cheap table/compare.
void VFD_FAST_FUNC DisplayDriver::computeLevels() {
    const uint8_t* src = bufFront_;
    for (int y = 0; y < DISPLAY_HEIGHT; y++) {
        const uint8_t* lut0 = ditherLut_[(y & 1) * 2];       // 2x2 dither, this row's two LUTs
        const uint8_t* lut1 = ditherLut_[(y & 1) * 2 + 1];
        const uint8_t* srow = src + y * DISPLAY_WIDTH;
        uint8_t* lrow = levelFrame_ + y * DISPLAY_WIDTH;
        for (int x = 0; x < DISPLAY_WIDTH; x++) {
            lrow[x] = (x & 1) ? lut1[srow[x]] : lut0[srow[x]];
        }
    }
}

// Pack sub-frame `s` from the precomputed level frame into the 1-bit GRAM data, for
// the hidden GRAM page starting at row `yoff`. A pixel is lit iff the Bresenham
// pattern says its level is on during sub-frame s.
// GRAM layout: column-major, 8 vertical pixels per byte, bit b = pixel (x, page*8+b),
// LSB (b=0) = topmost pixel. Sent LSB-first, so bit b is shifted out as D(b).
void VFD_FAST_FUNC DisplayDriver::renderSubframe(uint8_t s, uint8_t yoff, uint8_t* buf) {
    const uint8_t* src = levelFrame_;
    const uint8_t* pat = pattern_ + (size_t)s * (subframes_ + 1);
    buf[2] = yoff;             // GRAM write start Y = hidden page
    uint8_t* data = buf + 4;

    for (int x = 0; x < DISPLAY_WIDTH; x++) {
        uint8_t* out = data + x * GRAM_PAGES;
        for (int page = 0; page < GRAM_PAGES; page++) {
            const uint8_t* col = src + (page * 8) * DISPLAY_WIDTH + x;
            uint8_t byte = 0;
            for (int bit = 0; bit < 8; bit++) {
                if (pat[*col]) byte |= (1u << bit);
                col += DISPLAY_WIDTH;
            }
            out[page] = byte;
        }
    }
    // The actual SPI send is queued asynchronously by the sender task (pipelined).
}

void DisplayDriver::senderTask() {
    uint32_t lastTickUs = micros();
    uint32_t framesSinceMeasure = 0;

    // Pipeline so the CPU packs sub-frame N+1 *while* sub-frame N is streaming out by
    // DMA. The only thing serialized against the DMA is get_trans_result; the pack
    // (renderSubframe, ~0.8ms) overlaps the ~4ms transfer, so we keep up with the full
    // ~198Hz vsync (one clean page-flip per frame).
    //
    // Write only the 253 visible columns: GRAM X wraps after column 252, so writing
    // all 256 would wrap columns 253..255 back onto 0..2 (corrupting the left edge).
    const size_t dataLen = VISIBLE_WIDTH * GRAM_PAGES + 4;

    // Pre-pack sub-frame 0 into page 0.
    computeLevels();
    renderSubframe(0, 0, gramA_);
    uint8_t* toSend = gramA_;     // packed, ready to stream out this iteration
    uint8_t* freeBuf = gramB_;    // scratch to pack the next sub-frame into
    uint8_t toSendOff = 0;
    uint8_t showOff = 0;                  // page to flip-show at the next step
    uint8_t nextSub = (subframes_ > 1) ? 1 : 0;
    bool primed = false;
    uint8_t hold = 0;                     // vsync periods left to keep the current page shown

    for (;;) {
        // Wait for the VFD's frame-sync. Fall back to free-running if the INT line
        // never pulses, so the panel still updates even if it's miswired.
        halWaitVsync(8);

        if (++framesSinceMeasure >= 120) {   // sender loop rate, including timeouts
            uint32_t now = micros();
            refreshHz_ = framesSinceMeasure * 1e6f / (now - lastTickUs);
            lastTickUs = now;
            framesSinceMeasure = 0;
        }

        // Hold the current page for VFD_VSYNC_DIV vsync periods before advancing.
        if (hold > 0) { hold--; continue; }
        hold = VFD_VSYNC_DIV - 1;

        // FLIP FIRST, at the very start of the frame (in the vsync gap), so the page
        // switch lands before the active scan rather than mid-scan. The page we show
        // was fully written AND reaped at the END of the previous iteration, so the
        // SPI bus is idle here and a blocking transmit is conflict-free.
        if (primed) flipTo(showOff);

        // Apply a pending brightness change here, in the same bus-idle gap as the
        // flip (blocking 3-byte command, completes before we queue the frame DMA).
        if (dimPending_) {
            // Repeat the byte for compatibility. See docs/GP1247AI.md for the 10-bit spec.
            uint8_t dim[3] = { 0xA0, dimValue_, dimValue_ };
            sendCmd(dim, sizeof(dim));
            dimPending_ = false;
        }

        // Stream the already-packed sub-frame to its (hidden) page asynchronously.
        halQueueData(toSend, dataLen);
        showOff = toSendOff;          // ...this is what we'll show next step
        primed = true;

        // While that DMA runs, pack the NEXT sub-frame into the free buffer.
        uint8_t nextOff = toSendOff ^ DISPLAY_HEIGHT;
        if (nextSub == 0 && haveNewFrame_) {  // adopt the latest frame at cycle start
            halLockFrame();
            uint8_t* tmp = bufFront_;
            bufFront_ = bufReady_;
            bufReady_ = tmp;
            haveNewFrame_ = false;
            halUnlockFrame();
            computeLevels();                  // re-quantize+dither the new frame once
        }
        renderSubframe(nextSub, nextOff, freeBuf);

        // Reap the data DMA now (at the END of the iteration): the render overlapped
        // most of it, this waits out the rest. This leaves the SPI bus idle so the
        // next iteration's flip-first transmit is conflict-free.
        halWaitData();

        // Rotate buffers: next iteration sends what we just packed.
        uint8_t* tmp = toSend; toSend = freeBuf; freeBuf = tmp;
        toSendOff = nextOff;
        if (++nextSub >= subframes_) nextSub = 0;
    }
}
