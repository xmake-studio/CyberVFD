// board_config.h
//
// Per-board wiring. The board is picked by a -D BOARD_* flag set in the
// PlatformIO environment (see platformio.ini); the MCU family (ESP32 / RP2040)
// is detected from the toolchain and selects the display-driver backend.
//
// To add a board: add a BOARD_* block below and a matching [env:...] section.
#pragma once

#if defined(BOARD_CYBERVFD_C3)
    // Original CyberVFD: ESP32-C3 (QT Py) + LED backlight.
    #define PIN_VFD_CLK     1
    #define PIN_VFD_DIO     3   // MOSI
    #define PIN_VFD_CS      2
    #define PIN_VFD_RST     4
    #define PIN_VFD_INT     8   // frame-sync (vsync) output FROM the VFD
    #define PIN_HV_EN       0   // HV/filament DC-DC enable, active-high

    // LED backlight relay (all pins toggled together), active-LOW.
    #define HAS_BACKLIGHT           1
    #define BACKLIGHT_PINS          { 20, 21, 10 }
    #define BACKLIGHT_ACTIVE_LOW    1

#elif defined(BOARD_VFD_RP2040)
    // RP2040 build, same GP1247AI panel, no backlight.
    #define PIN_VFD_RST     9
    #define PIN_VFD_DIO     10  // MOSI
    #define PIN_VFD_CS      11
    #define PIN_VFD_CLK     12
    #define PIN_VFD_INT     13  // frame-sync (vsync) output FROM the VFD
    #define PIN_HV_EN       14  // HV/filament DC-DC enable, active-high

    #define HAS_BACKLIGHT   0

#else
    #error "No board selected: build with -D BOARD_CYBERVFD_C3 or -D BOARD_VFD_RP2040 (see platformio.ini)"
#endif

#if !defined(ESP32) && !defined(ARDUINO_ARCH_RP2040)
    #error "Unsupported MCU: the display driver has ESP32 and RP2040 backends only"
#endif
