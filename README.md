# CyberVFD · Futaba GP1247AI

[Русский](README.ru.md) · [Pinout and driver notes](docs/GP1247AI.md) · [Panel test](src/examples/panel_test.cpp) · [Windows agent](pc_agent/README.md)

Drive a **253 × 63 vacuum fluorescent display** from an ESP32-C3 or RP2040.
CyberVFD uses the panel's frame interrupt to switch between two pages of display
memory. Three consecutive scans produce four brightness levels on a 1-bit panel.

![Dashboard showing network and disk history, CPU threads, memory and GPU readings](docs/dashboard.svg)

*Firmware renderer output with sample data, before dithering. The physical panel is monochrome.*

## First light

You can run the test without a PC monitoring app. It draws a border, four
brightness bands, a ramp and a moving marker. The serial output reports the
panel interrupt rate separately from the firmware sender rate.

> **High voltage.** The bare panel requires separate filament, grid and anode
> supplies, including **75 V nominal** on VHP. USB alone cannot drive it.
> Read the [wiring and power notes](docs/GP1247AI.md#power) before connecting it.
> This repository contains firmware, not a power supply design.

1. Install [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/index.html)
   and Git. Run commands from the repository root.
2. Match your board to [the pin map](src/board_config.h). Check the active-high
   converter enable and the INT connection. The Pico configuration uses a 200 MHz overclock.
3. Choose one environment from the table. To build only, omit `-t upload`.

| Board | Standalone test | Dashboard |
| --- | --- | --- |
| Adafruit QT Py ESP32-C3 | `test_esp32c3` | `esp32c3` |
| Raspberry Pi Pico (RP2040) | `test_rp2040` | `rp2040` |

```sh
pio run -e test_esp32c3 -t upload
pio device monitor -b 115200
```

Replace `test_esp32c3` with `test_rp2040` for the Pico. Select the serial port
with `-p PORT` if needed. Send lowercase **t** to enable the converter for
30 seconds or **s** to stop early. The test starts with HV_EN low.
If the panel stays dark or INT reads zero, see [diagnostics](docs/GP1247AI.md#diagnostics).

## Use the dashboard

Flash `pio run -e esp32c3 -t upload` or `pio run -e rp2040 -t upload`.
Close the serial monitor before starting the [Windows tray agent](pc_agent/README.md).
It probes serial ports and streams readings once per second. Disconnect unrelated
devices that may react to a serial probe or a DTR/RTS transition.

**A blank dashboard at boot is expected.** The firmware enables the converter
after receiving telemetry and disables it after about five seconds without data.
To test from any OS, send this single line with an LF at 115200 baud. Repeat
once per second to keep the panel on.

```text
D|12:47|MON 21/12|54|3.4|4.8|28|18.4|32|1.2|0.34|48|12|4.1|12|240|55|0.12|0.04|D:|42|0.1,0.5,0.3,1,0.2,0.6,0.8,0.3,0.4,0.1,0.9,0.8,0.1,0.5,0.3,0.6
```

See the [wire protocol](pc_agent/README.md#wire-protocol-pc--mcu) to write a custom host.

## Use the driver in your project

Start with [panel_test.cpp](src/examples/panel_test.cpp). The test environments
compile just the example and the display driver. They need neither the dashboard
renderers nor the external font libraries.

- [Driver API](src/graphics/base/display_driver.h) and [initialization, packing and page flips](src/graphics/base/display_driver.cpp)
- [ESP32 SPI + DMA and FreeRTOS](src/graphics/base/display_driver_esp32.cpp) or [RP2040 PIO + DMA and core 1](src/graphics/base/display_driver_rp2040.cpp)
- [Timing, grayscale and the open question about register 0xA0](docs/GP1247AI.md#brightness)
- [Build settings](platformio.ini) and [how to contribute measurements](CONTRIBUTING.md)

For monochrome drawing with fonts, [U8g2](https://github.com/olikraus/u8g2/wiki/u8g2setupcpp#gp1247ai-253x63)
also supports this panel. CyberVFD uses its own driver.

## License

[MIT](LICENSE) for original CyberVFD code and documentation. See
[third-party notices](THIRD_PARTY.md) for dependencies and credits.
