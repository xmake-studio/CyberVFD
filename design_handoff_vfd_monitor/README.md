# Handoff: VFD Cyberdeck — 253×63 Laptop System Monitor

## Overview
A desktop status device that displays live laptop telemetry on a **monochrome cyan VFD panel, 253×63 pixels, with grayscale (per-pixel brightness) support**. Because the panel is tiny, the UI is deliberate pixel-art: a hand-built 3×5 bitmap font, 7-segment digits, segmented bars, a 4×4 thread grid, and scrolling oscilloscope graphs. Three interchangeable layouts are provided; ship one (or a mix).

## About the Design Files
`VFD Dashboard.dc.html` in this bundle is a **design reference created in HTML/Canvas** — a working prototype of the intended look and live behavior, not code to ship. The target is an **embedded C++ implementation** that draws into the panel's framebuffer. The HTML's logic class (`class Component`) is effectively a **pixel-exact reference renderer**: every coordinate, the font bitmap, the grayscale mapping, and the drawing primitives translate 1:1 to C++. Recreate those primitives against your display driver / framebuffer API; do not attempt to run the HTML on-device.

## Fidelity
**High-fidelity.** All coordinates, glyphs, and brightness levels are final and exact. The prototype renders at true 253×63; the on-screen 4× view is only magnification for review.

---

## Display model

- Resolution **253 × 63**, origin top-left, x∈[0,252], y∈[0,62].
- **Monochrome cyan with grayscale.** Only *brightness* is physical. In the prototype a normalized `level` ∈ [0,1] is mapped to cyan RGB for screen preview:
  `r = 78·level, g = 255·level, b = 224·level`.
  On the real panel, ignore color: **pixel brightness = round(level × MAX)**, where `MAX` is your panel's grayscale range (e.g. 255 for 8-bit, or 15 for 4-bit — quantize `level` to the available steps).
- Pixels with `level ≤ 0.02` are treated as OFF (not drawn).
- Recommended brightness tiers used throughout: full **1.0**, primary values **0.9–1.0**, secondary **0.7–0.85**, labels **0.55–0.7**, dim frames/gridlines **0.2–0.3**, unlit 7-seg segments **0.09** (gives the "ghost segment" instrument look).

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

## Bitmap font (3×5, monospace)

Each glyph is 5 rows × 3 columns; `#` = lit, `.` = off. Advance per character = `3·scale + spacing·scale` (default spacing = 1). Scale 1 → 3px wide glyph, 4px advance; scale 2 → 6px wide, 8px advance (used for the Grid clock). `text()` draws top-left aligned; `rtext()` right-aligns to a given x.

Full table (row order = top→bottom):

```
0 ### #.# #.# #.# ###      1 .#. ##. .#. .#. ###
2 ##. ..# .#. #.. ###      3 ### ..# .## ..# ###
4 #.# #.# ### ..# ..#      5 ### #.. ##. ..# ##.
6 .## #.. ##. #.# .#.      7 ### ..# .#. .#. .#.
8 .#. #.# .#. #.# .#.      9 .#. #.# .## ..# ##.
A .#. #.# ### #.# #.#      B ##. #.# ##. #.# ##.
C .## #.. #.. #.. .##      D ##. #.# #.# #.# ##.
E ### #.. ##. #.. ###      F ### #.. ##. #.. #..
G .## #.. #.# #.# .##      H #.# #.# ### #.# #.#
I ### .#. .#. .#. ###      J ..# ..# ..# #.# .#.
K #.# #.# ##. #.# #.#      L #.. #.. #.. #.. ###
M #.# ### ### #.# #.#      N #.# ##. ### .## #.#
O .#. #.# #.# #.# .#.      P ##. #.# ##. #.. #..
Q .#. #.# #.# ##. .##      R ##. #.# ##. #.# #.#
S .## #.. .#. ..# ##.      T ### .#. .#. .#. .#.
U #.# #.# #.# #.# .##      V #.# #.# #.# .#. .#.
W #.# #.# ### ### #.#      X #.# #.# .#. #.# #.#
Y #.# #.# .#. .#. .#.      Z ### ..# .#. #.. ###
(space) all off
: ... .#. ... .#. ...      . ... ... ... ... .#.
/ ..# ..# .#. #.. #..      % #.# ..# .#. #.. #.#
- ... ... ### ... ...      + ... .#. ### .#. ...
° .#. #.# .#. ... ...      ↑ .#. ### #.# .#. .#.
↓ .#. .#. #.# ### .#.
```
(The prototype also defines `* [ ] > ( ) ~`; not needed for the monitor UI. Text is uppercased before drawing.)

## 7-segment digits (Seg layout)
Drawn in a `w × h` box, segment thickness `t = 1`, middle row at `mid = floor((h-t)/2)`. Segment map (letters = which segments are lit):
```
0:abcdef  1:bc  2:abged  3:abgcd  4:fgbc  5:afgcd  6:afgecd  7:abc  8:abcdefg  9:abcfgd  -:g
```
Segment rectangles within the box (a=top, g=middle, d=bottom horizontals; f/b=upper-left/right, e/c=lower-left/right verticals):
```
a: (t, 0,        w-2t, t)
g: (t, mid,      w-2t, t)
d: (t, h-t,      w-2t, t)
f: (0, t,        t,    mid-t)
b: (w-t, t,      t,    mid-t)
e: (0, mid+t,    t,    h-mid-2t)
c: (w-t, mid+t,  t,    h-mid-2t)
```
Lit segments = `level`, **unlit segments = 0.09** (ghost). Digit advance = `w + gap` (gap=2). A `.` draws a single dot at box baseline.

## Drawing primitives (all in the reference class)
- **`hbar(x,y,w,h,val)`** — segmented horizontal meter. `n = floor(w/2)` ticks spaced 2px; first `round(val·n)` ticks lit at brightness `0.5 + val·0.5`, rest at `0.12`.
- **`vbar(x,y,w,h,val)`** — same, vertical, fills from the bottom up (`n = floor(h/2)`, 2px spacing).
- **`frame / hline / vline`** — 1px outline / horizontal / vertical rule.
- **`scope(history[], x,y,w,h, level, fill)`** — oscilloscope. Plots the last `w` samples (each ∈[0,1]) one column per pixel: `py = y + h-1 - round(v·(h-1))`. Connects consecutive samples with a vertical run at brightness `level·0.8`; if `fill`, shades the column below the trace at `0.14`. Scrolls by appending a new sample each tick and dropping the oldest.
- **`threadGrid(x,y,cell,gap)`** — 4×4 grid of CPU threads. Each cell: 1px frame at `0.3`, inner fill `(cell-2)²` at brightness `0.25 + load·0.75` (brighter = busier). Cell `i` at `(x + (i%4)(cell+gap), y + floor(i/4)(cell+gap))`.

---

## Data model
One struct, refreshed from the host. In the prototype it's random-walked; on-device wire it to real sensors.

| Field | Meaning | Example / range |
|---|---|---|
| `threads[16]` | per-thread load, 0..1 (support up to 16; draw only the real core count) | 0.02–1.0 |
| `cpu` (derived) | mean of active threads | 0..1 |
| `temp` | CPU temp °C | 38–92 |
| `freqAvg`, `freqMax` | avg / max core clock GHz | 1.2–5.1 |
| `cpuW` | CPU package power W | 12–95 |
| `ramUsed`, `ramTotal` | GB (free = total−used) | /32 |
| `swap` | page-file / swap GB | 0–6 |
| `gpu` | GPU load 0..1 | |
| `vramUsed`, `vramTotal` | GB | /12 |
| `netDown`, `netUp` | KB/s | 0–950 / 0–400 |
| `dRead`, `dWrite` | disk KB/s | 0–550 / 0–480 |
| `battW` | charge (+) / discharge (−) power W | −65..65 |
| `battPct` | charge % | 0–100 |

**Histories** (for scopes): ring buffers, one push per ~100 ms, length = graph width (≤200). Store **normalized** values: `netDown/950`, `netUp/400`, `dRead/550`, `dWrite/480`, `(temp−30)/65`, cpu & gpu already 0..1.

**Rate formatting** (`fmtRate`): `≥1000 → (kb/1000).toFixed(1)+"M"`, else `round(kb)+"K"`; UI appends `B` (e.g. `↓240KB`, `↑1.2MB`). Time = `HH:MM:SS` zero-padded; date = `DDD DD/MM` (e.g. `WED 01/07`).

**Refresh cadence** in the prototype: numeric values step every ~550 ms, histories every ~100 ms, repaint every frame. Match roughly on-device (a 5–10 Hz repaint is plenty for a VFD).

---

## Layouts (three concepts — pick one)

Coordinates below are exact panel pixels. See the matching `render*` method in the HTML for the authoritative source.

### 1a — GRID (`renderGrid`) · bars + 4×4 thread grid
- **Header** y0–13: clock `HH:MM:SS` at (2,1) **scale 2** (big); date right-aligned to x251 y2; battery `±NNW` at (188,9). Rule at y13. Column dividers (vline, level 0.22) at x92 and x170, y15→63.
- **CPU col (x2–91):** `CPU` label + `NN%` (right-aligned x66) y16; hbar load y23 w64 h3; `TMP NN°C` y29; `PWR NNW` y36; `CLK a.a/m.m` y43; `THREADS` y51; **threadGrid at (52,29), cell 7, gap 2**.
- **MEM/GPU col (x95–168):** `RAM used/total` y16 + hbar y23 w72; `SWP n.nG` + `FRE n.nG` y29; rule y36; `GPU NN%` y39 + hbar y46; `VRAM used/total` y52.
- **NET/DISK col (x173–251):** `↓<rate>B` y15 with scope at (210,14) w41 h6 fill; `↑<rate>B` y22 with scope (210,23) w41 h5; rule y30; `R<rate>B` y33 + scope (210,32) w41 h6 fill; `W<rate>B` y40 + scope (210,41) w41 h5; rule y48; `BAT NN%` y52.

### 1b — SCOPE (`renderScope`) · oscilloscope-led
- **Header** y0–8 (scale-1 clock): time (2,1), date (50,1), `±NNW NN%` right x251. Rule y8.
- **Big CPU scope:** `CPU NN%  NN°  NNW` y11; framed box (2,18,120,22); filled scope inside (3,19) w118 h20.
- **GPU scope:** `GPU NN%  VRAM u/t` y43; framed box (2,50,120,12); filled scope (3,51) w118 h10.
- **Right stack (x128–251):** vline at x125. `16T  CLK a.a` y11; **threadGrid (128,18) cell 5 gap 1**; to its right `RAM u/t` y18 + hbar y24, `SWP n.n` y29; rule y42; net mini-scopes: `↓rate` (128,45) + `↑rate` (180,45), overlaid scopes at (128,52) w60 h10 (down solid, up dim); disk `Rrate`(194,45) `Wrate`(194,52).

### 1c — SEG (`renderSeg`) · instrument panel
- **Header:** 7-seg clock — `HH` at (2,1) box 9×15, colon dots at x26 (y5,y11), `MM` at (30,1); seconds `:SS` small at (56,10); date right x251 y2; `BAT ±NNW NN%` at (150,11). Rule y18.
- **CPU (x2–65):** `CPU NN%` y21; **big 7-seg temp** at (2,28) box 11×17; `°C` at (50,38); `PWR NNW` y49; `CLK a.a-m.m` y56.
- **Threads (x67–132):** vline x66. `16 THREADS` y21; **16 vertical bars** `vbar(70 + i·4, 28, 3, 34, load)`.
- **RIGHT (x137–251):** vline x136. `RAM u/tG` y21 + hbar y27; `FRE n.n` + `SWP n.n` y32; `GPU NN%` + `VR u/t` y39 + hbar y45; rule y50; `↓rate ↑rate` y52; `R rate W rate` y58.

## Interactions & Behavior
No touch input. The device just renders live data. Suggested motion: continuous scope scrolling, smooth value updates, optional subtle panel flicker (the prototype fades opacity ~4% occasionally for CRT/VFD feel — purely cosmetic, skip on-device). The `↑/↓/R/W` and load values animate simply by redrawing each frame.

## Design Tokens
- Panel: 253×63, grayscale.
- Brightness levels: 1.0 / 0.85 / 0.7 / 0.55 / 0.3 / 0.22 / 0.12 / 0.09 (ghost) / off ≤0.02.
- Font: 3×5 bitmap, advance 4px (scale 1) / 8px (scale 2).
- 7-seg boxes: clock 9×15, temp 11×17, thickness 1.
- Bars: 2px tick pitch; lit `0.5+val·0.5`, track `0.12`.
- Grid cells: 7px (1a) / 5px (1b); vbars 3px wide, 4px pitch.

## Assets
None — everything is procedurally drawn from the font table and primitives above. No external images or fonts.

## Files
- `VFD Dashboard.dc.html` — reference renderer + all three layouts + data simulation. Read the `class Component` block: `col()` (grayscale map), `buildFont()` (font table), `seg()/segStr()` (7-seg), `hbar/vbar/scope/threadGrid` (primitives), `renderGrid/renderScope/renderSeg` (layouts), `initData/stepData/pushHistory` (data model).
