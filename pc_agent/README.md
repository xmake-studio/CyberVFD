# CyberVFD PC Agent

Lightweight Windows **system-tray** agent that collects system metrics and streams
them to the CyberVFD / GP1247AI VFD over USB serial. It auto-discovers the device
across all COM ports (handshake-based) and reconnects automatically on unplug/replug.

Sensor availability depends on hardware, driver support and permissions.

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
| GPU load, temperature, power, VRAM used / total | LibreHardwareMonitor |
| Network throughput ↓/↑ (KB/s) | LibreHardwareMonitor |
| Disk active time (fraction) | Windows performance counters |
| Battery charge rate (W, + charging / − discharging) | LibreHardwareMonitor |

## Privileges

Try the agent as a regular user first. Some readings (including AMD temperature
and power) may be missing or zero without the hardware monitor driver, which
requires elevation. Review the dependencies before granting administrator access.

## Resource footprint

Framework-dependent single-file exe. Idle CPU ≈ 0% (one sensor poll per second),
working set ≈ 30–50 MB. Uses workstation, non-concurrent GC to keep it small.

## Build & run

Use Windows and the .NET 8 SDK to build. A published win-x64 build requires the
.NET 8 **Desktop** Runtime. Close other programs using the display port.
Auto-discovery opens COM ports and sends a probe. Disconnect devices that may
react to it before running the agent.

From the repository root, run the following in PowerShell.

```powershell
cd pc_agent
dotnet run -c Release
```

The agent appears in the system tray. Choose **Quit** to stop it.
For a standalone executable run `.\publish.bat` from this same directory,
then launch `.\dist\CyberVfdAgent.exe`.

## Optional auto-start at logon

After publishing, `install.bat` generates a local `run-hidden.vbs` with an
absolute path and registers a hidden, elevated scheduled task at logon.
It requests administrator privileges and can run on battery. Only use this
option from a trusted location protected from unauthorized writes. To stop
the agent and remove the task, run `uninstall.bat` before moving the files.

## How discovery works

The agent opens each COM port, sends `CVFD?\n`, and keeps the port that replies
`CVFD1 CyberVFD\n`. This identifies the device even if its COM number changes. Opening a port asserts DTR and RTS and
may reset other devices. Disconnect sensitive serial equipment before first launch. If the link drops
(device unplugged, PC sleeps), it transparently rescans and reconnects.

## Wire protocol (PC → MCU)

One newline-terminated ASCII frame per update. `.`-decimal, `|`-separated:

```
D|HH:mm|DAY dd/MM|temp|freqAvg|freqMax|cpuW|ramUsed|ramTotal|swap|gpu|gpuTemp|gpuW|vramUsed|vramTotal|netDown|netUp|disk0|disk1|disk1Label|battW|t0,t1,...,t15
```

- `gpu` and each `tN` thread load are `0..1`; loads/temps are decimals; rates are KB/s.
- `disk0` is the C: drive's active time (`0..1`), `disk1` the next physical drive's,
  with `disk1Label` its letter (e.g. `D:`). `disk1` is `-1` and the label empty when
  the machine has only one drive.
- The firmware drops frames with fewer than 22 fields, so agent and firmware must be
  updated together — a stale agent goes dark rather than showing wrong numbers.
- Parsed firmware-side in `src/graphics/renderers/vfd_monitor_renderer.h`
  (`applyPacket`); received in `src/serial_ingest.h`.

Control commands (tray menu → device):

```
C|PWR|<0 or 1>     device master power (0 = force HV + backlight off)
C|BL|<0 or 1>      LED backlight on/off
C|BR|0..255   panel brightness (hardware dimming register)
```

When no frame arrives for 5 s the firmware powers the panel down (HV DC-DC off,
LED relay off) to save energy, and powers back up when the stream resumes.

## Diagnostics

`CyberVfdAgent.exe --dump` prints every detected hardware sensor (name/type/value)
plus the assembled frame, then exits. Run it elevated to see CPU temp/power. Handy
for checking sensor names if a metric reads zero on a different machine.
