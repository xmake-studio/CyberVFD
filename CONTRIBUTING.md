# Contributing to CyberVFD

Reports from another GP1247AI are particularly useful. Open an issue with
the board, panel marking, converter board, wiring changes, commit ID,
PlatformIO environment and steps to reproduce. Remove personal paths,
hostnames and device identifiers from logs.

## Measurements

- Include the test duration and a few steady lines from the
  [panel test](src/examples/panel_test.cpp). Keep INT Hz and sender Hz separate.
- For SPI captures, state the clock, bit order, CS boundaries and commands.
  Include INT if comparing page flips. Report any artifacts at columns 0–2.
- For dimming, include exact `A0` bytes, fixed pattern, lit area, supply settings,
  instrument and readings with units. Record a dark baseline. Automatic exposure
  makes photographs unsuitable for comparing absolute brightness.
- Distinguish a visual observation from an instrument reading or a hypothesis.
  Stay within documented operating limits. Measurements on logic signals do
  not require probing the high-voltage rails.

## Changes

Keep the desktop agent optional. When changing packet fields, update both
ends, the protocol documentation and the sample line in the README together.
Build from the repository root with PlatformIO and, for the agent, Windows
and the .NET 8 SDK.

```sh
pio run -e test_esp32c3 -e test_rp2040 -e esp32c3 -e rp2040
dotnet build pc_agent/CyberVfdAgent.csproj -c Release
```

In a pull request, list which builds passed and which hardware you tested.
For driver changes check the border, ramp, marker, INT count, stop command
and automatic timeout on your board. For the dashboard, check the example
packet and idle power-down. If you only compiled, say so.
