# Handoff: VFD Cyberdeck — 253×63 Laptop System Monitor

## Overview
A desktop status device that displays live laptop telemetry on a **monochrome cyan VFD panel, 253×63 pixels, with grayscale (per-pixel brightness) support**. Because the panel is tiny, the UI is deliberate pixel-art: two hand-built bitmap fonts, segmented bars, a 4×4 thread grid, and scrolling oscilloscope graphs. This is the **final single layout** (the earlier 3-variant exploration is gone).

## About the Design Files
`VFD Dashboard.dc.html` in this bundle is a **design reference created in HTML/Canvas** — a working prototype of the intended look and live behavior, not code to ship. The target is an **embedded C++ implementation** that draws into the panel's framebuffer. The HTML's logic class (`class Component`) is a **pixel-exact reference renderer**: every coordinate, both font tables, the grayscale mapping, and the drawing primitives translate 1:1 to C++. Recreate those primitives against your display driver / framebuffer API; do not run the HTML on-device.

## Fidelity
**High-fidelity.** All coordinates, glyphs, and brightness levels are final and exact. The prototype renders at true 253×63; the on-screen 4× view is only magnification for review.

---

## Display model

- Resolution **253 × 63**, origin top-left, x∈[0,252], y∈[0,62].
- **Monochrome cyan with grayscale.** Only *brightness* is physical. In the prototype a normalized `level` ∈ [0,1] maps to cyan RGB for preview: `r=78·level, g=255·level, b=224·level`. **On the real panel ignore color: brightness = round(level × MAX)**, where `MAX` is your panel's grayscale range (255 for 8-bit, 15 for 4-bit — quantize `level` to the available steps).
- Pixels with `level ≤ 0.02` are OFF (not drawn).
- **Layout runs edge-to-edge — zero screen margin.** Content deliberately touches x=0, x=252 and y=0; the reclaimed space is spent on internal padding between elements.
- Brightness tiers in use:
  - **1.0** — all text, all scope traces, lit meter ticks.
  - **0.3** — thread-cell outlines.
  - **0.28 / 0.22** — header rule / column dividers.
  - **0.12** — unlit meter-track ticks.
  - **0.14** — scope fill under the trace.
  - thread-cell fill is analog: **0.25 + load·0.75** (brighter = busier).

### Suggested C++ core
```cpp
// panel: setPixel(x, y, brightness0to255)
inline void px(int x, int y, float level){
    if (level <= 0.02f || x<0||x>=253||y<0||y>=63) return;
    panel.setPixel(x, y, (uint8_t)roundf(level * 255.0f)); // quantize as needed
}
void fillRect(int x,int y,int w,int h,float level){
    for(int j=0;j<h;j++) for(int i=0;i<w;i++) px(x+i,y+j,level);
}
```

---

## Two fonts

### 1. Body font — 5×7, variable width, drawn at 1× (used for every value/label)
Glyphs are up to 5 cols × 7 rows; `#`=lit, `.`=off. Per-char advance = `width + 1` (1px letter-spacing). Widths: **default 5**, `:`=2, `space`=2, `.`=2, `/`=3, `-`=4.

```
0 .###. #...# #..## #.#.# ##..# #...# .###.
1 ..#.. .##.. .#.#. ..#.. ..#.. ..#.. .###.    (note: this 5x7 '1' — see file for exact rows)
```
The complete 5×7 table (digits, A–Z, `% + ° ↑ ↓ : . / -`) is in `buildFont()` in the HTML — copy it verbatim; each entry is 7 strings top→bottom. `↑`/`↓` are 5-wide arrow glyphs used in the net rate line; `°` is the temperature degree mark; `%` for percentages.

### 2. Header font — 7×9, native resolution, drawn at 1× (used ONLY for the header row: clock, weekday+date, charge rate)
This is a **separate, larger, hand-drawn face** — NOT the 5×7 upscaled. It renders at its true 7×9 size for crisp, un-stepped strokes, upright (no italic). Signature detail: a **slashed zero** (terminal look). Per-char advance = `width + 1`. Widths: **default 7**, `:`=3, `space`=4.

Glyph coverage is only what the header needs: digits `0–9`, the weekday letters `A C D E F H I M N O R S T U W Y` (enough for SUNDAY…SATURDAY), plus `:` `/` `space` `↑` `↓` `W`. Full table is in `buildHeaderFont()` — copy verbatim (each entry = 9 strings top→bottom).

> If you localize weekdays or need more letters, extend the 7×9 table with the same 7-wide/9-tall cell.

---

## Drawing primitives (all in the reference class)
- **`hbar(x,y,w,h,val)`** — segmented horizontal meter. `n=floor(w/2)` ticks at 2px pitch; first `round(val·n)` lit at **1.0**, rest at **0.12**.
- **`frame / hline / vline`** — 1px outline / horizontal / vertical rule.
- **`scope(history[], x,y,w,h, level, fill)`** — oscilloscope. Plots the last `w` samples (each ∈[0,1]), one column per pixel: `py = y + h-1 - round(v·(h-1))`. Connects consecutive samples with a vertical run at `level`, and if `fill`, shades below the trace at **0.14**. Scrolls by appending a sample and dropping the oldest.
- **`threadGrid(x,y,cell,gap)`** — 4×4 grid, 16 CPU threads. Cell `i` at `(x+(i%4)(cell+gap), y+floor(i/4)(cell+gap))`; 1px frame at 0.3, inner `(cell-2)²` fill at `0.25 + load·0.75`. Draw only as many cells as real threads (up to 16).

---

## Data model
One struct, refreshed from the host (random-walked in the prototype; wire to real sensors on-device).

| Field | Meaning | Range |
|---|---|---|
| `threads[16]` | per-thread load 0..1 (draw only the real core count) | 0.02–1.0 |
| `cpu` (derived) | mean of threads | 0..1 |
| `temp` | CPU temp °C | 38–92 |
| `freqAvg` / `freqMax` | avg / max core clock GHz | 1.2–5.1 |
| `cpuW` | CPU package power W | 12–95 |
| `ramUsed` / `ramTotal` | GB | /32 |
| `swap` | swap / page-file GB | 0–6 |
| `gpu` | GPU load 0..1 | |
| `vramUsed` / `vramTotal` | GB | /12 |
| `netDown` / `netUp` | KB/s | 0–950 / 0–400 |
| `dRead` / `dWrite` | disk KB/s | 0–550 / 0–480 |
| `battW` | charge (+) / discharge (−) power W | −65..65 |

> `battPct` is no longer displayed — the header shows charge **wattage** with a direction arrow (`↑` charging / `↓` discharging).

**Histories** (ring buffers, one push per ~100 ms, length = graph width). The two graphs are **combined totals**, stored normalized:
- `netTotal = min(1, (netDown + netUp) / 1350)`
- `diskTotal = min(1, (dRead + dWrite) / 1030)`

**Formatting:** `fmtRate(kb)` → `≥1000 ? (kb/1000).toFixed(1)+"M" : round(kb)+"K"`. Clock = `HH:MM` (seconds omitted from the hero). Date = `WEEKDAY DD/MM` (full weekday name).

**Cadence:** numeric values step every ~550 ms, histories every ~100 ms, one repaint per frame (plus one immediate paint on init so the panel never waits on the first vsync). 5–10 Hz is plenty on-device.

---

## Layout — exact pixel coordinates
Columns run left→right: **NET+DISK · CPU · RAM+GPU**. Everything below is exact panel pixels; the authoritative source is `renderGrid()`.

### Header (full width, 7×9 font, y0)
- Clock `HH:MM` — left, at **(0, 0)**.
- Charge rate `↑NNW` / `↓NNW` — **centered**, left edge = `round(89 − textWidth/2)`, at y0.
- Weekday + date `WEEKDAY DD/MM` — right-aligned to **x252**, at y0.
- Rule: `hline(0, 11, 253, 0.28)`.
- Column dividers: `vline(80, 13, 49, 0.22)` and `vline(170, 13, 49, 0.22)`.

### NET/DISK column — x0…78 (leftmost)
- `↓<down> ↑<up>` at **(0, 14)**
- net scope (combined total): `scope(netTotal, 0, 23, 76, 12, 1.0, fill)`
- `R<read> W<write>` at **(0, 40)**
- disk scope (combined total): `scope(diskTotal, 0, 49, 76, 12, 1.0, fill)`

### CPU column — x84…168 (middle)
- `CPU NN%` at **(84, 14)**
- load bar: `hbar(84, 23, 45, 3, cpu)`
- `TMP NN°C` at **(84, 29)**
- `PWR NNW` at **(84, 38)**
- `CLK a.a` at **(84, 47)** — average clock only
- `MAX m.m` at **(84, 56)** — max clock
- thread grid: `threadGrid(132, 22, 7, 2)` → 4×4, cell 7, gap 2 (spans x132…166)

### RAM/GPU column — x174…252 (rightmost)
Two visually distinct groups (RAM+SWAP, then a gap, then GPU+VRAM):
- `RAM u/tG` at **(174, 14)**
- RAM bar: `hbar(174, 23, 78, 3, ramUsed/ramTotal)`
- `SWAP n.nG` at **(174, 28)**  ← tight under RAM
- `GPU NN%` at **(174, 40)**  ← gap above signals a new group
- GPU bar: `hbar(174, 49, 78, 3, gpu)`
- `VRAM u/tG` at **(174, 54)**

## Interactions & Behavior
No input — the device only renders live data. Motion: continuous scope scrolling, smooth value updates. Optional cosmetic panel flicker exists in the prototype (skip on-device).

## Assets
None — everything is procedurally drawn from the two font tables and primitives. No external images or fonts.

## Files
- `VFD Dashboard.dc.html` — reference renderer. Key methods: `col()` (grayscale), `buildFont()` (5×7 table) + `buildHeaderFont()` (7×9 table), `text()/rtext()` and `textHeader()/rtextHeader()`, `hbar/scope/threadGrid`, `renderGrid()` (layout), `initData/stepData/pushHistory` (data model).
- `preview.png` — current design, 4× magnified.
