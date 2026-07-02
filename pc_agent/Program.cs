using System.Security.Principal;
using CyberVfdAgent;

// ---------------------------------------------------------------------------
// CyberVFD PC agent. Collects system metrics once per second and streams them
// to the ESP32-C3 VFD over USB serial. Auto-discovers the device by handshake
// and reconnects on unplug/replug.
//
// Requires elevation: AMD CPU temperature/power come from a kernel driver that
// LibreHardwareMonitor loads, which needs administrator rights.
// ---------------------------------------------------------------------------

bool quiet = args.Contains("--quiet") || args.Contains("-q");
void Log(string m) { if (!quiet) Console.WriteLine($"{DateTime.Now:HH:mm:ss} {m}"); }

if (!IsElevated())
    Log("WARNING: not running as administrator — CPU temp/power/clocks will read 0. " +
        "Relaunch elevated for full data.");

using var metrics = new MetricsCollector();

if (args.Contains("--dump"))
{
    metrics.Read();                 // prime deltas
    System.Threading.Thread.Sleep(1000);
    metrics.Dump();
    var snap = metrics.Read();
    Console.WriteLine();
    Console.WriteLine("FRAME: " + snap.ToFrame());
    Console.WriteLine($"freqAvg={snap.FreqAvg:F2} freqMax={snap.FreqMax:F2} gpuTemp={snap.GpuTemp:F0} battW={snap.BattW:F1}");
    return 0;
}

using var link = new SerialLink();

Console.CancelKeyPress += (_, e) => { e.Cancel = true; _stop = true; };
Log("agent started. searching for CyberVFD...");

int sends = 0;
while (!_stop)
{
    if (!link.Connected)
    {
        if (link.TryConnect())
            Log($"connected on {link.PortName}");
        else
        {
            Sleep(1500); // no device found this pass; back off before re-scanning
            continue;
        }
    }

    var snap = metrics.Read();
    string frame = snap.ToFrame();
    if (link.Send(frame))
    {
        if (!quiet && sends++ % 15 == 0)
            Log($"tx {link.PortName}: CPU {snap.Threads.Average() * 100:F0}% " +
                $"{snap.Temp:F0}C {snap.CpuW:F0}W  GPU {snap.Gpu * 100:F0}%  " +
                $"RAM {snap.RamUsed:F1}/{snap.RamTotal:F1}G  BAT {snap.BattW:+0;-0;0}W");
    }
    else
    {
        Log("link lost — rescanning");
        continue; // skip the sleep, reconnect immediately
    }

    Sleep(1000);
}

Log("agent stopped.");
return 0;

static bool IsElevated()
{
    try
    {
        using var id = WindowsIdentity.GetCurrent();
        return new WindowsPrincipal(id).IsInRole(WindowsBuiltInRole.Administrator);
    }
    catch { return false; }
}

// Interruptible sleep so Ctrl+C is responsive.
static void Sleep(int ms)
{
    int step = 100;
    for (int i = 0; i < ms && !_stop; i += step)
        System.Threading.Thread.Sleep(Math.Min(step, ms - i));
}

// module-level stop flag (top-level statements share this via a partial Program)
partial class Program { private static volatile bool _stop; }
