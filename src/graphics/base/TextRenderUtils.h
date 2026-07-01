#pragma once

#include <Arduino.h>
#include "Adafruit_GFX.h"
#include "renderer_manager.h"

#include "FontsRus/FreeMono6.h"
#include "FontsRus/FreeSans6.h"
#include "FontsRus/FreeSans7.h"
#include "FontsRus/FreeSans8.h"
#include "FontsRus/FreeSans9.h"
#include "FontsRus/FreeSans10.h"
#include "FontsRus/FreeSans12.h"
#include "FontsRus/FreeSans14.h"
#include "FontsRus/FreeSans16.h"
#include "FontsRus/FreeSans18.h"

#include "FontsRus/FreeMonoBold6.h"
#include "FontsRus/FreeSansBold6.h"
#include "FontsRus/FreeSansBold7.h"
#include "FontsRus/FreeSansBold8.h"
#include "FontsRus/FreeSansBold9.h"
#include "FontsRus/FreeSansBold10.h"
#include "FontsRus/FreeSansBold12.h"
#include "FontsRus/FreeSansBold14.h"
#include "FontsRus/FreeSansBold16.h"
#include "FontsRus/FreeSansBold18.h"

//these two doesn't support Russian
//#include "Fonts/FreeSans24pt7b.h"
//#include "Fonts/FreeSansBold24pt7b.h" 

const GFXfont FreeSansFonts[] = {
    FreeMono6pt8b,
    FreeSans6pt8b,
    FreeSans7pt8b,
    FreeSans8pt8b,
    FreeSans9pt8b,
    FreeSans10pt8b,
    FreeSans12pt8b,
    FreeSans14pt8b,
    FreeSans16pt8b,
    FreeSans18pt8b,
    //FreeSans24pt7b,
};

const GFXfont FreeSansBoldFonts[] = {
    FreeMonoBold6pt8b,
    FreeSansBold6pt8b,
    FreeSansBold7pt8b,
    FreeSansBold8pt8b,
    FreeSansBold9pt8b,
    FreeSansBold10pt8b,
    FreeSansBold12pt8b,
    FreeSansBold14pt8b,
    FreeSansBold16pt8b,
    FreeSansBold18pt8b,
    //FreeSansBold24pt7b,
};

const uint8_t fontSizes[] = {7, 8, 9, 10, 11, 13, 15, 18, 21, 25 };
const uint8_t fontCount = sizeof(fontSizes) / sizeof(fontSizes[0]);

#define ALIG_MIN -1
#define ALIG_MAX 1
#define ALIG_CENTER 0

//для упрощения и читаемости
#define ALIG_LEFT ALIG_MIN
#define ALIG_RIGHT ALIG_MAX
#define ALIG_TOP ALIG_MIN
#define ALIG_BOTTOM ALIG_MAX

// 8-bit (grayscale) GFX canvas that also exposes the few protected members the
// text layout code needs. `attach()` points the canvas at an externally-owned
// frame buffer (no allocation / no free in the destructor).
class GrayCanvas : public GFXcanvas8 {
public:
    GrayCanvas(uint16_t w, uint16_t h, bool allocate = true) : GFXcanvas8(w, h, allocate) {}
    void     attach(uint8_t* buf) { buffer = buf; }
    GFXfont* font()  const { return gfxFont; }
    uint8_t  tsy()   const { return textsize_y; }
    uint16_t bg()    const { return textbgcolor; }
    bool     wrapFlag() const { return wrap; }
};

void setTextHeight(GrayCanvas* gfx, int8_t desiredHeight, bool isBold);
Rect applyPadding(struct Rect rect, int16_t x, int16_t y);
Rect applyPadding(struct Rect rect, int16_t left, int16_t right, int16_t top, int16_t bottom);
Rect applyOffset(struct Rect rect, int16_t x, int16_t y);
Rect fromCenterSize(uint16_t cx, uint16_t cy, uint16_t w, uint16_t h);
Rect getScreenRect(GrayCanvas* gfx);
Rect drawTextInRect(GrayCanvas* gfx, String text, Rect rect, int8_t aligmentX, int8_t aligmentY, bool fillBg = false, int lineSpacing = 0, const char* delimiters = " \t\n\r.,!?;:-)]}");
Rect drawTextInRect(GrayCanvas* gfx, String text, Rect rect, int8_t aligmentX, int8_t aligmentY, uint16_t symbolIndex, int16_t* cursorPosX, int16_t* cursorPosY,
    bool renderText = true, bool fillBg = false, int lineSpacing = 0, const char* delimiters = " \t\n\r.,!?;:-)]}");