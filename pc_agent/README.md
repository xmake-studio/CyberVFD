# CyberVFD PC Agent

Lightweight Windows **system-tray** agent that collects system metrics and streams
them to the ESP32-C3 / GP1247AI VFD over USB serial. It auto-discovers the device
across all COM ports (handshake-based) and reconnects automatically on unplug/replug.

Tuned for a Ryzen 7840HS + Radeon 780M laptop, but works on any Windows PC.

## Tray menu

Right-click the tray icon:

- **Status line** — port + live CPU/GPU summary, or "searching…".
- **Device on/off** — cut the whole panel (HV + backlight) or bring it back.
- **Backlight** — toggle the LED backlight relay.
- **Brightness** — 10 / 25 / 50 / 75 / 100 % (hardware dimming, panel register 0xA0).
- **Port** — Auto-detect, or pick a specific COM port manually.
- **Open settings folder** / **Quit**.

Settings persist in `%APPDATA%\CyberVFD\settings.json` and are re-sent to the device
on every (re)connect, so the panel always matches the menu.

## What it sends (1 Hz)

| Metric | Source |
|---|---|
| Time, day of week, date | local clock |
| CPU load — total + per logical thread (16) | `NtQuerySystemInformation` (locale-independent) |
| CPU temperature | LibreHardwareMonitor |
| CPU clock — average / max across cores | LibreHardwareMonitor |
| CPU package power (W) | LibreHardwareMonitor |
| RAM used / total (GB), pagefile in use (GB) | LibreHardwareMonitor |
| GPU load, VRAM used / total | LibreHardwareMonitor |
| Network throughput ↓/↑ (KB/s) | LibreHardwareMonitor |
| Disk throughput R/W (KB/s) | LibreHardwareMonitor |
| Battery charge rate (W, + charging / − discharging) | LibreHardwareMonitor |

## ⚠️ Must run as administrator

AMD CPU **temperature, power and per-core clocks** are read from a kernel driver
that LibreHardwareMonitor loads on demand — this requires administrator rights
(exactly like HWiNFO / LibreHardwareMonitor themselves). Without elevation the
agent still runs and everything else works, but those three fields read `0`.

## Resource footprint

Framework-dependent single-file exe. Idle CPU ≈ 0% (one sensor poll per second),
working set ≈ 30–50 MB. Uses workstation, non-concurrent GC to keep it small.

## Build & run

Requires the .NET 8 SDK (or just the .NET 8 **Desktop** Runtime to run a published build).

Two `.bat` files do everything — no PowerShell scripts, and the ones needing admin
self-elevate (double-click → UAC prompt):

1. **`publish.bat`** — *builds* the agent into `dist\CyberVfdAgent.exe`. No admin needed.
   Run once, and again after any code change.
2. **`install.bat`** — *enables auto-start*: registers the built exe as a hidden,
   elevated scheduled task that runs at logon. Self-elevates.

So the usual flow is: `publish.bat`, then `install.bat`. To just run it once without
auto-start, right-click `dist\CyberVfdAgent.exe` → **Run as administrator**.

```
publish.bat        :: build dist\CyberVfdAgent.exe
install.bat        :: (double-click) register hidden elevated auto-start task
uninstall.bat      :: (double-click) remove the task + stop the agent
```

Dev run from an **elevated** terminal: `dotnet run -c Release` (starts the tray icon).
The app is windowless — control it from the tray. `--dump` opens a console for the
sensor dump.

## Auto-start at logon (recommended)

`install.bat` registers a hidden, elevated scheduled task (allowed to run on battery)
so the agent is always up. Remove it any time with `uninstall.bat`.

## How discovery works

The agent opens each COM port, sends `CVFD?\n`, and keeps the port that replies
`CVFD1 CyberVFD\n`. This identifies the device without disturbing unrelated serial
hardware and works no matter which COM number Windows assigns. If the link drops
(device unplugged, PC sleeps), it transparently rescans and reconnects.

## Wire protocol (PC → ESP32)

One newline-terminated ASCII frame per update. `.`-decimal, `|`-separated:

```
D|HH:mm|DAY dd/MM|temp|freqAvg|freqMax|cpuW|ramUsed|ramTotal|swap|gpu|gpuTemp|vramUsed|vramTotal|netDown|netUp|disk0|disk1|disk1Label|battW|t0,t1,...,t15
```

- `gpu` and each `tN` thread load are `0..1`; loads/temps are decimals; rates are KB/s.
- `disk0` is the C: drive's active time (`0..1`), `disk1` the next physical drive's,
  with `disk1Label` its letter (e.g. `D:`). `disk1` is `-1` and the label empty when
  the machine has only one drive.
- The firmware drops frames with the wrong field count, so agent and firmware must be
  updated together — a stale agent goes dark rather than showing wrong numbers.
- Parsed firmware-side in `src/graphics/renderers/vfd_monitor_renderer.h`
  (`applyPacket`); received in `src/serial_ingest.h`.

Control commands (tray menu → device):

```
C|PWR|0|1     device master power (0 = force HV + backlight off)
C|BL|0|1      LED backlight on/off
C|BR|0..255   panel brightness (hardware dimming register)
```

When no frame arrives for 5 s the firmware powers the panel down (HV DC-DC off,
LED relay off) to save energy, and powers back up when the stream resumes.

## Diagnostics

`CyberVfdAgent.exe --dump` prints every detected hardware sensor (name/type/value)
plus the assembled frame, then exits. Run it elevated to see CPU temp/power. Handy
for checking sensor names if a metric reads zero on a different machine.
