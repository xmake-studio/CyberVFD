using System.Runtime.InteropServices;
using System.Windows.Forms;

namespace CyberVfdAgent;

// ---------------------------------------------------------------------------
// CyberVFD PC agent — a system-tray app. Collects system metrics once per second
// and streams them to the ESP32-C3 VFD over USB serial, auto-discovering the
// device and reconnecting on unplug. The tray menu controls backlight,
// brightness, device power and port selection.
//
// Requires elevation for AMD CPU temperature/power (LibreHardwareMonitor's kernel
// driver). CPU frequency, GPU, RAM, network and battery work without it.
//
// `--dump` prints all detected sensors + one assembled frame, then exits.
// ---------------------------------------------------------------------------
internal static class Program
{
    [DllImport("kernel32.dll")] private static extern bool AllocConsole();

    [STAThread]
    private static int Main(string[] args)
    {
        if (args.Contains("--dump"))
            return RunDump();

        ApplicationConfiguration.Initialize();
        Application.Run(new TrayApp());
        return 0;
    }

    private static int RunDump()
    {
        AllocConsole();
        var stdout = new StreamWriter(Console.OpenStandardOutput()) { AutoFlush = true };
        Console.SetOut(stdout);

        using var metrics = new MetricsCollector();
        metrics.Read();                     // prime deltas
        Thread.Sleep(1000);
        metrics.Dump();
        var snap = metrics.Read();
        Console.WriteLine();
        Console.WriteLine("FRAME: " + snap.ToFrame());
        Console.WriteLine($"freqAvg={snap.FreqAvg:F2} freqMax={snap.FreqMax:F2} " +
                          $"gpuTemp={snap.GpuTemp:F0} battW={snap.BattW:F1}");
        Console.WriteLine("\nPress Enter to close.");
        Console.ReadLine();
        return 0;
    }
}
