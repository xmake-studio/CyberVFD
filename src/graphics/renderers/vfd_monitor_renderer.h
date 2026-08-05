#pragma once
#include <Arduino.h>
#include <cmath>
#include <cstring>
#include "graphics/base/renderer_manager.h"
#include "graphics/base/display_driver.h"

// ---------------------------------------------------------------------------
// VFD system-monitor UI — single final "GRID" layout from
// design_handoff_vfd_monitor (revised: edge-to-edge, two-font, NET+DISK /
// CPU / RAM+GPU columns). Ported 1:1 from the HTML/Canvas reference
// (VFD Dashboard.dc.html, class Component: buildFont/buildHeaderFont,
// text/rtext, textHeader/rtextHeader, hbar/scope/threadGrid, renderGrid)
// onto the brightness (0..255) frame buffer.
//
// Data is fed live from the Windows PC agent (see serial_ingest.h /
// applyPacket); history advances one step per received frame. There is no
// demo/stub mode -- when no frame arrives for LINK_TIMEOUT_MS the renderer
// goes stale (isLive()==false) and main.cpp powers the panel down.
//
// Non-ASCII glyphs from the reference (down arrow, up arrow, degree sign)
// are mapped to control bytes so they can live in a plain Arduino String:
//   '\x01' = down arrow (net down)   '\x02' = up arrow (net up)
//   '\x03' = degree sign
// ---------------------------------------------------------------------------

#define VFD_HIST_LEN 78

struct VfdMonitorData {
    float threads[16];
    float temp = 54, freqAvg = 3.4f, freqMax = 4.8f, cpuW = 28;
    float ramUsed = 18.4f, ramTotal = 32, swap = 1.2f;
    float gpu = 0.34f, gpuTemp = 48, gpuW = 12, vramUsed = 4.1f, vramTotal = 12;
    float netDown = 240, netUp = 55;
    // Per-drive active time, 0..1. disk1 < 0 means "no second drive present".
    float disk0 = 0.12f, disk1 = 0.04f;
    String disk1Label = "D:"; // drive letter of the second drive, from the agent
    float battW = 42; // charge (+) / discharge (-); shown in the header with an arrow
    // Live clock strings (from the PC agent). Empty => use the demo fallback.
    String timeStr, dateStr;
};

class VfdMonitorRenderer : public Renderer {
public:
    explicit VfdMonitorRenderer(int _priority = 0) : priority(_priority) {
        initData();
    }

    void onStartFrame() override {
        // A data frame within LINK_TIMEOUT_MS keeps us "live". History is advanced
        // one step per received frame (in applyPacket), not on a timer, so the
        // scope traces move only when the PC sends a new value.
        if (live_ && (millis() - lastPacketMs_ > LINK_TIMEOUT_MS)) live_ = false;

        // Ease displayed bar/square values toward the latest targets (rendered
        // ~60 fps vs. ~1 Hz data) so they glide rather than jump.
        const float k = 0.12f;
        for (int i = 0; i < 16; i++) sThreads_[i] += (d.threads[i] - sThreads_[i]) * k;
        sCpu_ += (cpuLoad() - sCpu_) * k;
        float ramRatio = d.ramTotal > 0 ? d.ramUsed / d.ramTotal : 0.0f;
        sRamRatio_ += (ramRatio - sRamRatio_) * k;
        sGpu_ += (d.gpu - sGpu_) * k;
    }

    void render_area(uint8_t* buffer, Rect clip) override { renderGrid(buffer); }

    int getPriority() const override { return priority; }
    Rect getRenderRect() override { return Rect(0, 0, VISIBLE_WIDTH, VISIBLE_HEIGHT); }

    bool isLive() const { return live_; }

    // Parse & apply one "D|..."-tagged metrics frame from the PC agent. See the
    // field order documented in applyPacket()'s body. Unparseable frames are
    // ignored (last-good data is retained).
    void applyPacket(const String& line) {
        // Field layout (0-based, '|'-separated):
        //  0:"D" 1:time 2:date 3:temp 4:freqAvg 5:freqMax 6:cpuW 7:ramUsed
        //  8:ramTotal 9:swap 10:gpu(0..1) 11:gpuTemp 12:gpuW 13:vramUsed
        //  14:vramTotal 15:netDown 16:netUp 17:disk0(0..1) 18:disk1(0..1, <0 absent)
        //  19:disk1Label 20:battW 21:threads(csv 0..1)
        // The field count is part of the contract: an agent speaking an older
        // layout yields fewer tokens and is dropped rather than misread.
        String f[22];
        int n = split(line, '|', f, 22);
        if (n < 22) return;

        d.timeStr   = f[1];
        d.dateStr   = f[2];
        d.temp      = f[3].toFloat();
        d.freqAvg   = f[4].toFloat();
        d.freqMax   = f[5].toFloat();
        d.cpuW      = f[6].toFloat();
        d.ramUsed   = f[7].toFloat();
        d.ramTotal  = f[8].toFloat();
        d.swap      = f[9].toFloat();
        d.gpu       = f[10].toFloat();
        d.gpuTemp   = f[11].toFloat();
        d.gpuW      = f[12].toFloat();
        d.vramUsed  = f[13].toFloat();
        d.vramTotal = f[14].toFloat();
        d.netDown   = f[15].toFloat();
        d.netUp     = f[16].toFloat();
        d.disk0     = constrain(f[17].toFloat(), 0.0f, 1.0f);
        // Negative = drive absent; keep the sentinel, otherwise clamp to 0..1.
        float d1    = f[18].toFloat();
        d.disk1     = d1 < 0 ? -1.0f : constrain(d1, 0.0f, 1.0f);
        d.disk1Label = f[19];
        d.battW     = f[20].toFloat();

        String th[16];
        int tn = split(f[21], ',', th, 16);
        for (int i = 0; i < 16; i++)
            d.threads[i] = (i < tn) ? constrain(th[i].toFloat(), 0.0f, 1.0f) : 0.0f;

        lastPacketMs_ = millis();
        live_ = true;
        pushHistory(); // advance the scope traces once per received frame
    }

private:
    // Grace period before powering the panel down: the PC may stall briefly under
    // heavy load and pause the stream, so don't blank the display too eagerly.
    static const uint32_t LINK_TIMEOUT_MS = 5000;

    int priority;
    VfdMonitorData d;
    float histCpu[VFD_HIST_LEN], histGpu[VFD_HIST_LEN];
    float histNetTotal[VFD_HIST_LEN], histDiskLoad[VFD_HIST_LEN];
    bool live_ = false;
    uint32_t lastPacketMs_ = 0;

    // Smoothed (eased) values driving the progress bars and per-core squares, so
    // they glide toward each 1 Hz update instead of snapping. Text stays instant.
    float sThreads_[16];
    float sCpu_ = 0, sRamRatio_ = 0, sGpu_ = 0;

    // Split `s` on `sep` into out[] (max `maxOut` tokens). Returns token count.
    static int split(const String& s, char sep, String* out, int maxOut) {
        int count = 0, start = 0;
        for (int i = 0; i <= (int)s.length() && count < maxOut; i++) {
            if (i == (int)s.length() || s[i] == sep) {
                out[count++] = s.substring(start, i);
                start = i + 1;
            }
        }
        return count;
    }

    void initData() {
        for (int i = 0; i < 16; i++) { d.threads[i] = 0; sThreads_[i] = 0; }
        for (int i = 0; i < VFD_HIST_LEN; i++) {
            histCpu[i] = 0; histGpu[i] = 0;
            histNetTotal[i] = 0; histDiskLoad[i] = 0;
        }
        sCpu_ = 0; sRamRatio_ = 0; sGpu_ = 0;
    }

    float cpuLoad() const {
        float s = 0;
        for (int i = 0; i < 16; i++) s += d.threads[i];
        return s / 16.0f;
    }

    static void pushArr(float* arr, int len, float v) {
        memmove(arr, arr + 1, (len - 1) * sizeof(float));
        arr[len - 1] = v;
    }

    // The net history stores RAW combined throughput (KB/s) and is auto-ranged at
    // draw time. CPU/GPU/disk stay normalized 0..1; the disk trace is the busiest
    // of the two drives and is drawn on a fixed 0..100% scale.
    void pushHistory() {
        pushArr(histCpu, VFD_HIST_LEN, cpuLoad());
        pushArr(histGpu, VFD_HIST_LEN, d.gpu);
        pushArr(histNetTotal, VFD_HIST_LEN, d.netDown + d.netUp);
        pushArr(histDiskLoad, VFD_HIST_LEN, maxf(d.disk0, d.disk1));
    }

    static float maxf(float a, float b) { return a > b ? a : b; }

    // ---------------- pixel-exact drawing primitives (ported from reference) ----------------
    static inline void px(uint8_t* buf, int x, int y, float level) {
        if (level <= 0.02f || x < 0 || x >= VISIBLE_WIDTH || y < 0 || y >= VISIBLE_HEIGHT) return;
        float l = constrain(level, 0.0f, 1.0f);
        buf[y * DISPLAY_WIDTH + x] = (uint8_t)roundf(l * 255.0f);
    }
    static inline void fillRect(uint8_t* buf, int x, int y, int w, int h, float level) {
        for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) px(buf, x + i, y + j, level);
    }
    static void hlineP(uint8_t* buf, int x, int y, int w, float level) { fillRect(buf, x, y, w, 1, level); }
    static void vlineP(uint8_t* buf, int x, int y, int h, float level) { fillRect(buf, x, y, 1, h, level); }
    static void frameRect(uint8_t* buf, int x, int y, int w, int h, float level) {
        fillRect(buf, x, y, w, 1, level);
        fillRect(buf, x, y + h - 1, w, 1, level);
        fillRect(buf, x, y, 1, h, level);
        fillRect(buf, x + w - 1, y, 1, h, level);
    }
    // Solid meter: a dim full-width track (0.12) with a solid full-brightness fill
    // over the lit portion. Solid fill reads more clearly than vertical ticks.
    static void hbar(uint8_t* buf, int x, int y, int w, int h, float val) {
        int lit = (int)roundf(constrain(val, 0.0f, 1.0f) * w);
        fillRect(buf, x, y, w, h, 0.12f);
        if (lit > 0) fillRect(buf, x, y, lit, h, 1.0f);
    }
    // fixedMax > 0 pins the vertical scale (so e.g. a 0..1 load trace keeps an
    // absolute meaning); otherwise the window auto-ranges to its own peak.
    static void scope(uint8_t* buf, const float* arr, int n, int x, int y, int w, int h,
                      float level, bool fill, float fixedMax = 0.0f) {
        float mx = fixedMax;
        if (mx <= 0) {
            for (int i = 0; i < w; i++) {
                int idx = n - w + i;
                if (idx >= 0 && arr[idx] > mx) mx = arr[idx];
            }
        }
        float inv = mx > 0 ? 1.0f / mx : 0.0f;
        for (int i = 0; i < w; i++) {
            int idx = n - w + i;
            if (idx < 0) continue;
            float v = constrain(arr[idx] * inv, 0.0f, 1.0f);
            int py = y + h - 1 - (int)roundf(v * (h - 1));
            if (fill) for (int yy = py; yy < y + h; yy++) px(buf, x + i, yy, 0.14f);
            if (i > 0 && idx > 0) {
                float pv = constrain(arr[idx - 1] * inv, 0.0f, 1.0f);
                int ppy = y + h - 1 - (int)roundf(pv * (h - 1));
                int a = min(py, ppy), b = max(py, ppy);
                for (int yy = a; yy <= b; yy++) px(buf, x + i, yy, level);
            }
            px(buf, x + i, py, level);
        }
    }
    void threadGrid(uint8_t* buf, int x, int y, int cell, int gap) {
        for (int i = 0; i < 16; i++) {
            int r = i / 4, c = i % 4;
            int gx = x + c * (cell + gap), gy = y + r * (cell + gap);
            float v = sThreads_[i];
            frameRect(buf, gx, gy, cell, cell, 0.3f);
            int inW = cell - 2;
            // Fill brightness tracks load directly: idle cores read (near) black
            // inside their dim outline; a busy core is full white.
            fillRect(buf, gx + 1, gy + 1, inW, inW, v);
        }
    }

    // ---------------- body font: 5x7, variable glyph width ----------------
    struct Glyph5x7 { char ch; uint8_t w; const char* rows[7]; };

    static const Glyph5x7* findGlyph5x7(char ch) {
        static const Glyph5x7 GLYPHS[] = {
            {'0', 5, {".###.", "#...#", "#..##", "#.#.#", "##..#", "#...#", ".###."}},
            {'1', 5, {"..#..", ".##..", "..#..", "..#..", "..#..", "..#..", ".###."}},
            {'2', 5, {".###.", "#...#", "....#", "...#.", "..#..", ".#...", "#####"}},
            {'3', 5, {".###.", "#...#", "....#", "..##.", "....#", "#...#", ".###."}},
            {'4', 5, {"...#.", "..##.", ".#.#.", "#..#.", "#####", "...#.", "...#."}},
            {'5', 5, {"#####", "#....", "####.", "....#", "....#", "#...#", ".###."}},
            {'6', 5, {"..##.", ".#...", "#....", "####.", "#...#", "#...#", ".###."}},
            {'7', 5, {"#####", "....#", "...#.", "..#..", ".#...", ".#...", ".#..."}},
            {'8', 5, {".###.", "#...#", "#...#", ".###.", "#...#", "#...#", ".###."}},
            {'9', 5, {".###.", "#...#", "#...#", ".####", "....#", "...#.", ".##.."}},
            {'A', 5, {"..#..", ".#.#.", "#...#", "#...#", "#####", "#...#", "#...#"}},
            {'B', 5, {"####.", "#...#", "#...#", "####.", "#...#", "#...#", "####."}},
            {'C', 5, {".###.", "#...#", "#....", "#....", "#....", "#...#", ".###."}},
            {'D', 5, {"####.", "#...#", "#...#", "#...#", "#...#", "#...#", "####."}},
            {'E', 5, {"#####", "#....", "#....", "####.", "#....", "#....", "#####"}},
            {'F', 5, {"#####", "#....", "#....", "####.", "#....", "#....", "#...."}},
            {'G', 5, {".###.", "#...#", "#....", "#.###", "#...#", "#...#", ".###."}},
            {'H', 5, {"#...#", "#...#", "#...#", "#####", "#...#", "#...#", "#...#"}},
            {'I', 5, {".###.", "..#..", "..#..", "..#..", "..#..", "..#..", ".###."}},
            {'J', 5, {"...##", "....#", "....#", "....#", "#...#", "#...#", ".###."}},
            {'K', 5, {"#...#", "#..#.", "#.#..", "##...", "#.#..", "#..#.", "#...#"}},
            {'L', 5, {"#....", "#....", "#....", "#....", "#....", "#....", "#####"}},
            {'M', 5, {"#...#", "##.##", "#.#.#", "#...#", "#...#", "#...#", "#...#"}},
            {'N', 5, {"#...#", "##..#", "#.#.#", "#..##", "#...#", "#...#", "#...#"}},
            {'O', 5, {".###.", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
            {'P', 5, {"####.", "#...#", "#...#", "####.", "#....", "#....", "#...."}},
            {'Q', 5, {".###.", "#...#", "#...#", "#...#", "#.#.#", "#..#.", ".##.#"}},
            {'R', 5, {"####.", "#...#", "#...#", "####.", "#.#..", "#..#.", "#...#"}},
            {'S', 5, {".####", "#....", "#....", ".###.", "....#", "....#", "####."}},
            {'T', 5, {"#####", "..#..", "..#..", "..#..", "..#..", "..#..", "..#.."}},
            {'U', 5, {"#...#", "#...#", "#...#", "#...#", "#...#", "#...#", ".###."}},
            {'V', 5, {"#...#", "#...#", "#...#", "#...#", "#...#", ".#.#.", "..#.."}},
            {'W', 5, {"#...#", "#...#", "#...#", "#.#.#", "#.#.#", "#.#.#", ".#.#."}},
            {'X', 5, {"#...#", "#...#", ".#.#.", "..#..", ".#.#.", "#...#", "#...#"}},
            {'Y', 5, {"#...#", "#...#", ".#.#.", "..#..", "..#..", "..#..", "..#.."}},
            {'Z', 5, {"#####", "....#", "...#.", "..#..", ".#...", "#....", "#####"}},
            {'%', 5, {"#...#", "#..#.", "...#.", "..#..", ".#...", ".#.#.", "#...#"}},
            {'+', 5, {".....", "..#..", "..#..", "#####", "..#..", "..#..", "....."}},
            {'\x03', 5, {".##..", "#..#.", "#..#.", ".##..", ".....", ".....", "....."}}, // degree
            {'\x02', 5, {"..#..", ".###.", "#.#.#", "..#..", "..#..", "..#..", "..#.."}}, // up arrow
            {'\x01', 5, {"..#..", "..#..", "..#..", "..#..", "#.#.#", ".###.", "..#.."}}, // down arrow
            {':', 2, {"..", ".#", ".#", "..", ".#", ".#", ".."}},
            {' ', 2, {"..", "..", "..", "..", "..", "..", ".."}},
            {'.', 2, {"..", "..", "..", "..", "..", "..", ".#"}},
            {'/', 3, {"..#", "..#", ".#.", ".#.", "#..", "#..", "..."}},
            {'-', 4, {"....", "....", "....", "####", "....", "....", "...."}},
        };
        static const int COUNT = sizeof(GLYPHS) / sizeof(GLYPHS[0]);
        for (int i = 0; i < COUNT; i++) if (GLYPHS[i].ch == ch) return &GLYPHS[i];
        return &GLYPHS[41]; // space
    }

    static int textW(const String& str, int scale = 1, int spacing = 1) {
        int w = 0;
        for (unsigned int i = 0; i < str.length(); i++) w += findGlyph5x7(str[i])->w * scale + spacing * scale;
        return w;
    }
    void text(uint8_t* buf, const String& strIn, int x, int y, float level, int scale = 1, int spacing = 1) {
        String str = strIn;
        str.toUpperCase();
        int cur = x;
        for (unsigned int k = 0; k < str.length(); k++) {
            const Glyph5x7* g = findGlyph5x7(str[k]);
            for (int r = 0; r < 7; r++)
                for (int c = 0; c < g->w; c++)
                    if (g->rows[r][c] == '#')
                        fillRect(buf, cur + c * scale, y + r * scale, scale, scale, level);
            cur += g->w * scale + spacing * scale;
        }
    }
    void rtext(uint8_t* buf, const String& str, int xr, int y, float level, int scale = 1, int spacing = 1) {
        text(buf, str, xr - textW(str, scale, spacing) + spacing * scale, y, level, scale, spacing);
    }

    // ---------------- header font: native 7x9, used only for the hero row ----------------
    struct Glyph7x9 { char ch; uint8_t w; const char* rows[9]; };

    static const Glyph7x9* findGlyph7x9(char ch) {
        static const Glyph7x9 GLYPHS[] = {
            {'0', 7, {".#####.", "#.....#", "#....##", "#...#.#", "#..#..#", "#.#...#", "##....#", "#.....#", ".#####."}},
            {'1', 7, {"...#...", "..##...", ".#.#...", "...#...", "...#...", "...#...", "...#...", "...#...", ".#####."}},
            {'2', 7, {".#####.", "#.....#", "......#", ".....#.", "....#..", "...#...", "..#....", ".#.....", "#######"}},
            {'3', 7, {".#####.", "#.....#", "......#", "...###.", "......#", "......#", "......#", "#.....#", ".#####."}},
            {'4', 7, {"....#..", "...##..", "..#.#..", ".#..#..", "#...#..", "#######", "....#..", "....#..", "....#.."}},
            {'5', 7, {"#######", "#......", "#......", "######.", "......#", "......#", "......#", "#.....#", ".#####."}},
            {'6', 7, {"..####.", ".#.....", "#......", "#####..", "#....#.", "#.....#", "#.....#", "#.....#", ".#####."}},
            {'7', 7, {"#######", "......#", ".....#.", "....#..", "...#...", "..#....", "..#....", "..#....", "..#...."}},
            {'8', 7, {".#####.", "#.....#", "#.....#", ".#####.", "#.....#", "#.....#", "#.....#", "#.....#", ".#####."}},
            {'9', 7, {".#####.", "#.....#", "#.....#", "#.....#", ".######", "......#", "......#", ".....#.", ".####.."}},
            {'S', 7, {".######", "#......", "#......", ".#####.", "......#", "......#", "......#", "......#", "######."}},
            {'U', 7, {"#.....#", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#", ".#####."}},
            {'N', 7, {"#.....#", "##....#", "#.#...#", "#..#..#", "#...#.#", "#....##", "#.....#", "#.....#", "#.....#"}},
            {'D', 7, {"######.", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#", "######."}},
            {'A', 7, {"..###..", ".#...#.", "#.....#", "#.....#", "#######", "#.....#", "#.....#", "#.....#", "#.....#"}},
            {'Y', 7, {"#.....#", "#.....#", ".#...#.", "..#.#..", "...#...", "...#...", "...#...", "...#...", "...#..."}},
            {'M', 7, {"#.....#", "##...##", "#.#.#.#", "#..#..#", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#"}},
            {'O', 7, {".#####.", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#", "#.....#", ".#####."}},
            {'T', 7, {"#######", "...#...", "...#...", "...#...", "...#...", "...#...", "...#...", "...#...", "...#..."}},
            {'E', 7, {"#######", "#......", "#......", "#####..", "#......", "#......", "#......", "#......", "#######"}},
            {'W', 7, {"#.....#", "#.....#", "#.....#", "#.....#", "#..#..#", "#.#.#.#", "##...##", "#.....#", "#.....#"}},
            {'H', 7, {"#.....#", "#.....#", "#.....#", "#.....#", "#######", "#.....#", "#.....#", "#.....#", "#.....#"}},
            {'R', 7, {"######.", "#.....#", "#.....#", "#.....#", "######.", "#...#..", "#....#.", "#.....#", "#.....#"}},
            {'F', 7, {"#######", "#......", "#......", "#......", "#####..", "#......", "#......", "#......", "#......"}},
            {'I', 7, {".#####.", "...#...", "...#...", "...#...", "...#...", "...#...", "...#...", "...#...", ".#####."}},
            {'/', 7, {".....#.", ".....#.", "....#..", "....#..", "...#...", "...#...", "..#....", "..#....", ".#....."}},
            {'\x02', 7, {"...#...", "..###..", ".#.#.#.", "#..#..#", "...#...", "...#...", "...#...", "...#...", "...#..."}}, // up arrow
            {'\x01', 7, {"...#...", "...#...", "...#...", "...#...", "#..#..#", ".#.#.#.", "..###..", "...#...", "...#..."}}, // down arrow
            {':', 3, {"...", "...", ".#.", ".#.", "...", "...", ".#.", ".#.", "..."}},
            {' ', 4, {"....", "....", "....", "....", "....", "....", "....", "....", "...."}},
        };
        static const int COUNT = sizeof(GLYPHS) / sizeof(GLYPHS[0]);
        for (int i = 0; i < COUNT; i++) if (GLYPHS[i].ch == ch) return &GLYPHS[i];
        return &GLYPHS[COUNT - 1]; // space
    }

    static int textHeaderW(const String& str) {
        int w = 0;
        for (unsigned int i = 0; i < str.length(); i++) w += findGlyph7x9(str[i])->w + 1;
        return w;
    }
    void textHeader(uint8_t* buf, const String& strIn, int x, int y, float level) {
        String str = strIn;
        str.toUpperCase();
        int cur = x;
        for (unsigned int k = 0; k < str.length(); k++) {
            const Glyph7x9* g = findGlyph7x9(str[k]);
            for (int r = 0; r < 9; r++)
                for (int c = 0; c < g->w; c++)
                    if (g->rows[r][c] == '#')
                        px(buf, cur + c, y + r, level);
            cur += g->w + 1;
        }
    }
    void rtextHeader(uint8_t* buf, const String& str, int xr, int y, float level) {
        textHeader(buf, str, xr - textHeaderW(str) + 1, y, level);
    }

    // ---------------- formatting helpers ----------------
    static String fmtRate(float kb) {
        if (kb >= 1000) return String(kb / 1000.0f, 1) + "M";
        return String((int)roundf(kb)) + "K";
    }
    // Wall-clock time/date come from the PC agent. (Only rendered while live.)
    String fmtTime() const { return d.timeStr; }
    String fmtDateFull() const { return d.dateStr; }

    // ---------------- GRID layout ----------------
    void renderGrid(uint8_t* buf) {
        float cpu = cpuLoad();

        // hero header: native 7x9 face, upright, flush to edges; charge rate lives here.
        textHeader(buf, fmtTime(), 0, 0, 1.0f);
        rtextHeader(buf, fmtDateFull(), 252, 0, 1.0f);
        String batt = String(d.battW >= 0 ? "\x02" : "\x01") + String((int)roundf(fabsf(d.battW))) + "W";
        textHeader(buf, batt, (int)roundf(89 - textHeaderW(batt) / 2.0f), 0, 1.0f);
        hlineP(buf, 0, 11, 253, 0.28f);
        vlineP(buf, 80, 13, 49, 0.22f);
        vlineP(buf, 170, 13, 49, 0.22f);

        // --- NET/DISK column (x0..78), leftmost ---
        int nx = 0;
        text(buf, String("\x01") + fmtRate(d.netDown) + " \x02" + fmtRate(d.netUp), nx, 14, 1.0f);
        scope(buf, histNetTotal, VFD_HIST_LEN, nx, 23, 78, 12, 1.0f, true);
        // Per-drive active time: system drive on the left, second drive (if any)
        // right-aligned to the column edge. The trace is the busier of the two,
        // pinned to a 0..100% scale.
        text(buf, "C: " + String((int)roundf(d.disk0 * 100)) + "%", nx, 40, 1.0f);
        if (d.disk1 >= 0)
            rtext(buf, d.disk1Label + " " + String((int)roundf(d.disk1 * 100)) + "%",
                  nx + 78, 40, 1.0f);
        scope(buf, histDiskLoad, VFD_HIST_LEN, nx, 49, 78, 12, 1.0f, true, 1.0f);

        // --- CPU column (x84..168), middle ---
        int cx = 84;
        text(buf, "CPU " + String((int)roundf(cpu * 100)) + "%", cx, 14, 1.0f);
        hbar(buf, cx, 23, 45, 3, sCpu_);
        text(buf, "TMP " + String((int)roundf(d.temp)) + "\x03" "C", cx, 29, 1.0f);
        text(buf, "PWR " + String((int)roundf(d.cpuW)) + "W", cx, 38, 1.0f);
        text(buf, "CLK " + String(d.freqAvg, 1), cx, 47, 1.0f);
        text(buf, "MAX " + String(d.freqMax, 1), cx, 56, 1.0f);
        threadGrid(buf, 132, 22, 7, 2);

        // --- RAM/GPU column (x174..252), rightmost -- grouped RAM+SWAP / GPU+VRAM ---
        int mx = 174;
        text(buf, "RAM " + String(d.ramUsed, 1) + " / " + String((int)roundf(d.ramTotal)) + "G", mx, 14, 1.0f);
        hbar(buf, mx, 23, 78, 3, sRamRatio_);
        text(buf, "SWAP " + String(d.swap, 1) + "G", mx, 28, 1.0f);
        text(buf, "GPU " + String((int)roundf(d.gpu * 100)) + "%", mx, 40, 1.0f);
        rtext(buf, String((int)roundf(d.gpuTemp)) + "\x03" "C", 252, 40, 1.0f); // GPU temp, right edge
        hbar(buf, mx, 49, 78, 3, sGpu_);
        // VRAM used/total on the left (label dropped to make room), GPU power right.
        text(buf, String(d.vramUsed, 1) + " / " + String((int)roundf(d.vramTotal)) + "G", mx, 54, 1.0f);
        rtext(buf, String((int)roundf(d.gpuW)) + "W", 252, 54, 1.0f);
    }
};
