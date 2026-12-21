# Sources and third-party notices

The [MIT license](LICENSE) covers original CyberVFD contributions. Dependencies,
fonts, hardware documents and their respective notices remain under their
own terms. Check those terms before redistributing a compiled image or an
agent bundle.

- The graphics pipeline was adapted from ProjectVaporwave. The GP1247AI
  implementation uses a grayscale framebuffer and separate MCU transports.
- [U8g2](https://github.com/olikraus/u8g2) was the original panel driver and
  a reference for the command sequence. See the notice below. CyberVFD no
  longer builds or bundles the U8g2 library.
- The dashboard build fetches [Adafruit GFX](https://github.com/adafruit/Adafruit-GFX-Library),
  [Adafruit BusIO](https://github.com/adafruit/Adafruit_BusIO) and
  [AdafruitGFXRusFonts](https://github.com/immortalserg/AdafruitGFXRusFonts).
  Review the upstream font terms separately when distributing fonts.
- Firmware platforms include [Arduino ESP32](https://github.com/espressif/arduino-esp32)
  and [Arduino-Pico](https://github.com/earlephilhower/arduino-pico) via
  [platform-raspberrypi](https://github.com/maxgerhardt/platform-raspberrypi).
- The optional Windows agent uses [LibreHardwareMonitorLib](https://www.nuget.org/packages/LibreHardwareMonitorLib/0.9.4)
  and [System.IO.Ports](https://www.nuget.org/packages/System.IO.Ports/9.0.0).
  See [the project file](pc_agent/CyberVfdAgent.csproj) for versions.

## U8g2 GP1247AI driver

From [u8x8_d_gp1247ai.c](https://github.com/olikraus/u8g2/blob/master/csrc/u8x8_d_gp1247ai.c)

```text
Copyright (c) 2022, olikraus@gmail.com
All rights reserved.

Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:

* Redistributions of source code must retain the above copyright notice, this list
of conditions and the following disclaimer.

* Redistributions in binary form must reproduce the above copyright notice, this
list of conditions and the following disclaimer in the documentation and/or other
materials provided with the distribution.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND
CONTRIBUTORS "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES,
INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES OF
MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR
CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT,
STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE)
ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF
ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```
