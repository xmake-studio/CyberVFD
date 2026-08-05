using System.Globalization;
using System.Runtime.InteropServices;
using LibreHardwareMonitor.Hardware;

namespace CyberVfdAgent;

/// <summary>One snapshot of everything the VFD wants to display.</summary>
public sealed class Snapshot
{
    public float[] Threads = new float[16]; // per-logical-processor load, 0..1
    public float Temp;                      // CPU °C
    public float FreqAvg, FreqMax;          // GHz
    public float CpuW;                      // CPU package power, W
    public float RamUsed, RamTotal, Swap;   // GB
    public float Gpu;                       // GPU load 0..1
    public float GpuTemp;                    // GPU °C
    public float GpuW;                       // estimated: APU package power - x86 cores (W)
    public float VramUsed, VramTotal;       // GB
    public float NetDown, NetUp;            // KB/s
    // Per-drive active time, 0..1. Disk1 = -1 when there is no second drive.
    public float Disk0, Disk1 = -1f;
    public string Disk1Label = "";          // e.g. "D:"; empty when there is no second drive
    public float BattW;                     // + charging / - discharging, W

    /// <summary>Serialize to the one-line wire frame the firmware parses.</summary>
    public string ToFrame()
    {
        var now = DateTime.Now;
        string time = now.ToString("HH:mm", CultureInfo.InvariantCulture);
        // English uppercase day name + dd/MM, e.g. "THURSDAY 02/07".
        string date = now.DayOfWeek.ToString().ToUpperInvariant()
                      + " " + now.ToString("dd/MM", CultureInfo.InvariantCulture);

        string th = string.Join(",", Threads.Select(t => F(t, 2)));
        return "D|" + time + "|" + date
            + "|" + F(Temp, 1) + "|" + F(FreqAvg, 2) + "|" + F(FreqMax, 2) + "|" + F(CpuW, 1)
            + "|" + F(RamUsed, 1) + "|" + F(RamTotal, 1) + "|" + F(Swap, 2)
            + "|" + F(Gpu, 3) + "|" + F(GpuTemp, 1) + "|" + F(GpuW, 1)
            + "|" + F(VramUsed, 2) + "|" + F(VramTotal, 1)
            + "|" + F(NetDown, 1) + "|" + F(NetUp, 1)
            + "|" + F(Disk0, 3) + "|" + F(Disk1, 3) + "|" + Disk1Label
            + "|" + F(BattW, 1) + "|" + th;
    }

    private static string F(float v, int dp) =>
        v.ToString("F" + dp, CultureInfo.InvariantCulture);
}

/// <summary>
/// Collects system metrics. LibreHardwareMonitorLib supplies CPU temp/power/clocks,
/// GPU load/VRAM, RAM, network throughput and battery charge rate (needs the
/// kernel driver -> run elevated). Per-thread CPU load comes from
/// NtQuerySystemInformation, which is locale-independent (unlike PDH counter names).
/// Per-drive active time comes from DiskLoadReader (PhysicalDisk % Idle Time).
/// </summary>
public sealed class MetricsCollector : IDisposable
{
    private readonly Computer _computer;
    private readonly UpdateVisitor _visitor = new();
    private readonly CpuLoadReader _cpuLoad = new();
    private readonly CpuFreqReader _cpuFreq = new();
    private readonly DiskLoadReader _diskLoad = new();

    public MetricsCollector()
    {
        _computer = new Computer
        {
            IsCpuEnabled = true,
            IsGpuEnabled = true,
            IsMemoryEnabled = true,
            IsNetworkEnabled = true,
            IsStorageEnabled = true, // kept for Dump() diagnostics; load comes from PDH
            IsBatteryEnabled = true,
        };
        _computer.Open();
    }

    public Snapshot Read()
    {
        _computer.Accept(_visitor); // refresh every hardware + sub-hardware

        var s = new Snapshot();
        _cpuLoad.Read(s.Threads);
        // LHM reports NaN per-core clocks on the 7840HS; use the Win32 power API.
        _cpuFreq.Read(out s.FreqAvg, out s.FreqMax);
        _diskLoad.Read(out s.Disk0, out s.Disk1, out s.Disk1Label);

        foreach (var hw in _computer.Hardware)
        {
            switch (hw.HardwareType)
            {
                case HardwareType.Cpu: ReadCpu(hw, s); break;
                case HardwareType.GpuAmd:
                case HardwareType.GpuNvidia:
                case HardwareType.GpuIntel: ReadGpu(hw, s); break;
                case HardwareType.Memory: ReadMemory(hw, s); break;
                case HardwareType.Network: ReadNetwork(hw, s); break;
                case HardwareType.Battery: ReadBattery(hw, s); break;
            }
        }
        return s;
    }

    private static void ReadCpu(IHardware hw, Snapshot s)
    {
        // Clocks come from CpuFreqReader (LHM's are NaN here). Read temp + power.
        float bestTemp = 0; bool haveTemp = false;
        float package = 0, coreSum = 0;
        foreach (var sen in hw.Sensors)
        {
            if (!sen.Value.HasValue || float.IsNaN(sen.Value.Value)) continue;
            float v = sen.Value.Value;
            switch (sen.SensorType)
            {
                case SensorType.Temperature:
                    // Prefer the die/package sensor; else keep the hottest reading.
                    bool preferred = sen.Name.Contains("Tdie") || sen.Name.Contains("Tctl")
                                     || sen.Name.Contains("Package") || sen.Name.Contains("Core (");
                    if (preferred) { bestTemp = v; haveTemp = true; }
                    else if (!haveTemp && v > bestTemp) bestTemp = v;
                    break;
                case SensorType.Power:
                    if (sen.Name.Contains("Package")) package = v;      // whole APU
                    else if (sen.Name.Contains("Core #")) coreSum += v; // per-core (SMU)
                    break;
            }
        }
        s.Temp = bestTemp;
        // CPU power = the x86 cores only (not the whole APU package), so it reflects
        // CPU activity rather than GPU/SoC draw.
        s.CpuW = coreSum;
        // Estimated iGPU power = APU package minus the x86 cores. This is really the
        // uncore+GPU+SoC remainder, but unlike LHM's mislabeled "GPU Core" power it
        // does NOT track CPU load (both grow together and cancel), so it's stable.
        s.GpuW = MathF.Max(0, package - coreSum);
    }

    private static void ReadGpu(IHardware hw, Snapshot s)
    {
        float gpuTemp = 0; int tempRank = -1; // prefer Hot Spot > Core > anything (e.g. VR SoC)
        foreach (var sen in hw.Sensors)
        {
            if (!sen.Value.HasValue || float.IsNaN(sen.Value.Value)) continue;
            float v = sen.Value.Value;
            if (sen.SensorType == SensorType.Load && sen.Name.Contains("GPU Core"))
                s.Gpu = v / 100f;
            else if (sen.SensorType == SensorType.SmallData && sen.Name.Contains("Memory Used")
                     && sen.Name.Contains("GPU"))
                s.VramUsed = v / 1024f; // MB -> GB
            else if (sen.SensorType == SensorType.SmallData && sen.Name.Contains("Memory Total")
                     && sen.Name.Contains("GPU"))
                s.VramTotal = v / 1024f;
            else if (sen.SensorType == SensorType.Temperature)
            {
                int rank = sen.Name.Contains("Hot Spot") ? 2 : sen.Name.Contains("Core") ? 1 : 0;
                if (rank > tempRank) { tempRank = rank; gpuTemp = v; }
            }
        }
        s.GpuTemp = gpuTemp;
    }

    private static void ReadMemory(IHardware hw, Snapshot s)
    {
        float used = 0, avail = 0, virtUsed = 0;
        foreach (var sen in hw.Sensors)
        {
            if (sen.SensorType != SensorType.Data || !sen.Value.HasValue) continue;
            float v = sen.Value.Value; // GB
            if (sen.Name == "Memory Used") used = v;
            else if (sen.Name == "Memory Available") avail = v;
            else if (sen.Name == "Virtual Memory Used") virtUsed = v;
        }
        s.RamUsed = used;
        s.RamTotal = used + avail;
        s.Swap = MathF.Max(0, virtUsed - used); // commit beyond physical ~= pagefile in use
    }

    private static void ReadNetwork(IHardware hw, Snapshot s)
    {
        foreach (var sen in hw.Sensors)
        {
            if (sen.SensorType != SensorType.Throughput || !sen.Value.HasValue) continue;
            float kb = sen.Value.Value / 1024f; // B/s -> KB/s
            if (sen.Name.Contains("Download")) s.NetDown += kb;
            else if (sen.Name.Contains("Upload")) s.NetUp += kb;
        }
    }

    private static void ReadBattery(IHardware hw, Snapshot s)
    {
        // LHM exposes a single signed "Charge/Discharge Rate" power sensor
        // (+ charging / - discharging). Older builds split it into two.
        foreach (var sen in hw.Sensors)
        {
            if (sen.SensorType != SensorType.Power || !sen.Value.HasValue) continue;
            if (sen.Name.Contains("Charge/Discharge Rate")) s.BattW = sen.Value.Value;
            else if (sen.Name.Contains("Charge Rate")) s.BattW += sen.Value.Value;
            else if (sen.Name.Contains("Discharge Rate")) s.BattW -= sen.Value.Value;
        }
    }

    /// <summary>Print every hardware node and sensor (name/type/value) for diagnostics.</summary>
    public void Dump()
    {
        _computer.Accept(_visitor);
        foreach (var hw in _computer.Hardware)
        {
            Console.WriteLine($"# {hw.HardwareType}  {hw.Name}");
            foreach (var sen in hw.Sensors.OrderBy(s => s.SensorType))
                Console.WriteLine($"    [{sen.SensorType,-12}] {sen.Name,-28} = {sen.Value}");
            foreach (var sub in hw.SubHardware)
            {
                Console.WriteLine($"  ## {sub.HardwareType}  {sub.Name}");
                foreach (var sen in sub.Sensors.OrderBy(s => s.SensorType))
                    Console.WriteLine($"      [{sen.SensorType,-12}] {sen.Name,-28} = {sen.Value}");
            }
        }
    }

    public void Dispose() { _computer.Close(); _cpuFreq.Dispose(); _diskLoad.Dispose(); }

    private sealed class UpdateVisitor : IVisitor
    {
        public void VisitComputer(IComputer c) => c.Traverse(this);
        public void VisitHardware(IHardware h)
        {
            h.Update();
            foreach (var sub in h.SubHardware) sub.Accept(this);
        }
        public void VisitSensor(ISensor s) { }
        public void VisitParameter(IParameter p) { }
    }
}

/// <summary>
/// Live per-core CPU frequency. Effective clock = base MHz × "% Processor
/// Performance" / 100 (this PDH counter reflects boost, >100%, and is what Task
/// Manager shows). Base MHz comes from CallNtPowerInformation. The counter is
/// added via PdhAddEnglishCounter so it works regardless of Windows UI language.
/// LibreHardwareMonitor's per-core Clock sensors read NaN on the 7840HS.
/// </summary>
public sealed class CpuFreqReader : IDisposable
{
    // --- base frequency (MHz) via CallNtPowerInformation ---
    [StructLayout(LayoutKind.Sequential)]
    private struct ProcessorPowerInformation
    {
        public uint Number, MaxMhz, CurrentMhz, MhzLimit, MaxIdleState, CurrentIdleState;
    }
    [DllImport("powrprof.dll")]
    private static extern uint CallNtPowerInformation(
        int level, nint input, uint inputSize, byte[] output, uint outputSize);

    // --- PDH per-core performance-percent counter ---
    [DllImport("pdh.dll")]
    private static extern uint PdhOpenQuery(string? dataSource, nint userData, out nint query);
    [DllImport("pdh.dll", CharSet = CharSet.Unicode)]
    private static extern uint PdhAddEnglishCounter(nint query, string path, nint userData, out nint counter);
    [DllImport("pdh.dll")]
    private static extern uint PdhCollectQueryData(nint query);
    [DllImport("pdh.dll", CharSet = CharSet.Unicode)]
    private static extern uint PdhGetFormattedCounterArray(
        nint counter, uint format, ref uint bufferSize, out uint itemCount, nint buffer);

    private const uint PDH_FMT_DOUBLE = 0x00000200;
    private const uint PDH_MORE_DATA = 0x800007D2;
    private static readonly int ItemSize = nint.Size + 16; // szName ptr + CStatus(+pad) + double

    private readonly float _baseGhz;
    private nint _query, _counter;
    private bool _ok;

    public CpuFreqReader()
    {
        _baseGhz = ReadBaseMhz() / 1000f;
        if (PdhOpenQuery(null, nint.Zero, out _query) == 0 &&
            PdhAddEnglishCounter(_query, @"\Processor Information(*)\% Processor Performance",
                                 nint.Zero, out _counter) == 0)
        {
            PdhCollectQueryData(_query); // prime; first real read needs a second sample
            _ok = true;
        }
    }

    private static uint ReadBaseMhz()
    {
        int n = Environment.ProcessorCount;
        int stride = Marshal.SizeOf<ProcessorPowerInformation>();
        var buf = new byte[stride * n];
        if (CallNtPowerInformation(11, nint.Zero, 0, buf, (uint)buf.Length) != 0) return 0;
        var h = GCHandle.Alloc(buf, GCHandleType.Pinned);
        try
        {
            uint mx = 0;
            for (int i = 0; i < n; i++)
            {
                var p = Marshal.PtrToStructure<ProcessorPowerInformation>(h.AddrOfPinnedObject() + i * stride);
                if (p.MaxMhz > mx) mx = p.MaxMhz;
            }
            return mx;
        }
        finally { h.Free(); }
    }

    /// <summary>Average and max effective core frequency, in GHz.</summary>
    public void Read(out float avgGhz, out float maxGhz)
    {
        avgGhz = _baseGhz; maxGhz = _baseGhz;
        if (!_ok || PdhCollectQueryData(_query) != 0) return;

        uint size = 0, count = 0;
        if (PdhGetFormattedCounterArray(_counter, PDH_FMT_DOUBLE, ref size, out count, nint.Zero) != PDH_MORE_DATA)
            return;
        nint buffer = Marshal.AllocHGlobal((int)size);
        try
        {
            if (PdhGetFormattedCounterArray(_counter, PDH_FMT_DOUBLE, ref size, out count, buffer) != 0)
                return;
            double sum = 0, mx = 0; int cores = 0;
            for (int i = 0; i < count; i++)
            {
                nint item = buffer + i * ItemSize;
                string? name = Marshal.PtrToStringUni(Marshal.ReadIntPtr(item));
                if (name != null && name.Contains("_Total", StringComparison.OrdinalIgnoreCase)) continue;
                // value = szName ptr, then PDH_FMT_COUNTERVALUE { CStatus(4) + pad(4) + double(8) }.
                double perf = BitConverter.Int64BitsToDouble(Marshal.ReadInt64(item + nint.Size + 8));
                double ghz = _baseGhz * perf / 100.0;
                sum += ghz; if (ghz > mx) mx = ghz; cores++;
            }
            if (cores > 0) { avgGhz = (float)(sum / cores); maxGhz = (float)mx; }
        }
        finally { Marshal.FreeHGlobal(buffer); }
    }

    public void Dispose()
    {
        if (_query != nint.Zero) { PdhCloseQuery(_query); _query = nint.Zero; }
    }
    [DllImport("pdh.dll")] private static extern uint PdhCloseQuery(nint query);
}

/// <summary>
/// Per-physical-drive "active time" (what Task Manager's Disk column shows),
/// derived from \PhysicalDisk(*)\% Idle Time as 100 - idle. PDH names the
/// instances "&lt;index&gt; &lt;drive letters&gt;" (e.g. "0 C:", "1 D: E:"), which is how
/// the system drive is identified. Added via PdhAddEnglishCounter so it works on
/// any Windows UI language.
/// </summary>
public sealed class DiskLoadReader : IDisposable
{
    [DllImport("pdh.dll")]
    private static extern uint PdhOpenQuery(string? dataSource, nint userData, out nint query);
    [DllImport("pdh.dll", CharSet = CharSet.Unicode)]
    private static extern uint PdhAddEnglishCounter(nint query, string path, nint userData, out nint counter);
    [DllImport("pdh.dll")]
    private static extern uint PdhCollectQueryData(nint query);
    [DllImport("pdh.dll", CharSet = CharSet.Unicode)]
    private static extern uint PdhGetFormattedCounterArray(
        nint counter, uint format, ref uint bufferSize, out uint itemCount, nint buffer);
    [DllImport("pdh.dll")] private static extern uint PdhCloseQuery(nint query);

    private const uint PDH_FMT_DOUBLE = 0x00000200;
    private const uint PDH_MORE_DATA = 0x800007D2;
    private static readonly int ItemSize = nint.Size + 16; // szName ptr + CStatus(+pad) + double

    private nint _query, _counter;
    private bool _ok;

    public DiskLoadReader()
    {
        if (PdhOpenQuery(null, nint.Zero, out _query) == 0 &&
            PdhAddEnglishCounter(_query, @"\PhysicalDisk(*)\% Idle Time",
                                 nint.Zero, out _counter) == 0)
        {
            PdhCollectQueryData(_query); // prime; a rate counter needs two samples
            _ok = true;
        }
    }

    /// <summary>
    /// Active time of the system (C:) drive and of the next physical drive, 0..1.
    /// The second drive is the lowest-numbered non-system one, so its identity (and
    /// <paramref name="otherLabel"/>, e.g. "D:") stays put between samples.
    /// <paramref name="other"/> is -1 when the machine has only one physical drive.
    /// </summary>
    public void Read(out float system, out float other, out string otherLabel)
    {
        system = 0f; other = -1f; otherLabel = "";
        if (!_ok || PdhCollectQueryData(_query) != 0) return;

        uint size = 0, count = 0;
        if (PdhGetFormattedCounterArray(_counter, PDH_FMT_DOUBLE, ref size, out count, nint.Zero) != PDH_MORE_DATA)
            return;
        nint buffer = Marshal.AllocHGlobal((int)size);
        try
        {
            if (PdhGetFormattedCounterArray(_counter, PDH_FMT_DOUBLE, ref size, out count, buffer) != 0)
                return;

            float sys = -1f, rest = -1f;
            string restLabel = "";
            for (int i = 0; i < count; i++)
            {
                nint item = buffer + i * ItemSize;
                string? name = Marshal.PtrToStringUni(Marshal.ReadIntPtr(item));
                if (name == null || name.Contains("_Total", StringComparison.OrdinalIgnoreCase)) continue;
                double idle = BitConverter.Int64BitsToDouble(Marshal.ReadInt64(item + nint.Size + 8));
                float active = (float)Math.Clamp((100.0 - idle) / 100.0, 0.0, 1.0);

                if (sys < 0 && name.Contains("C:", StringComparison.OrdinalIgnoreCase)) sys = active;
                else if (rest < 0) { rest = active; restLabel = FirstLetter(name); }
            }
            // No instance carried "C:" (unusual): promote the other drive to the
            // left-hand slot so the system readout isn't blank.
            if (sys < 0) { sys = MathF.Max(0, rest); rest = -1f; restLabel = ""; }
            system = sys;
            other = rest;
            otherLabel = restLabel;
        }
        finally { Marshal.FreeHGlobal(buffer); }
    }

    /// <summary>
    /// First drive letter of a PhysicalDisk instance name ("0 D: G:" -> "D:").
    /// A disk with no mounted volume has no letters; label it by its index.
    /// </summary>
    private static string FirstLetter(string instance)
    {
        int colon = instance.IndexOf(':');
        if (colon > 0) return instance.Substring(colon - 1, 2).ToUpperInvariant();
        return instance.Split(' ')[0] + ":";
    }

    public void Dispose()
    {
        if (_query != nint.Zero) { PdhCloseQuery(_query); _query = nint.Zero; }
    }
}

/// <summary>
/// Per-logical-processor busy fraction via NtQuerySystemInformation
/// (SystemProcessorPerformanceInformation). No PDH, no localized counter names.
/// </summary>
public sealed class CpuLoadReader
{
    [StructLayout(LayoutKind.Sequential)]
    private struct PerfInfo
    {
        public long IdleTime;     // 100ns
        public long KernelTime;   // includes IdleTime
        public long UserTime;
        public long Reserved0;
        public long Reserved1;
        public uint Reserved2;
    }

    [DllImport("ntdll.dll")]
    private static extern int NtQuerySystemInformation(
        int infoClass, byte[] buffer, int bufferLen, out int returnLen);

    private const int SystemProcessorPerformanceInformation = 8;

    private readonly int _cpuCount = Environment.ProcessorCount;
    private readonly long[] _prevIdle;
    private readonly long[] _prevTotal;
    private readonly int _stride;
    private readonly byte[] _buffer;
    private bool _primed;

    public CpuLoadReader()
    {
        _prevIdle = new long[_cpuCount];
        _prevTotal = new long[_cpuCount];
        _stride = Marshal.SizeOf<PerfInfo>();
        _buffer = new byte[_stride * _cpuCount];
    }

    /// <summary>Fill out[0..15] with per-thread load 0..1 (0 where the machine has fewer cores).</summary>
    public void Read(float[] outLoads)
    {
        int status = NtQuerySystemInformation(
            SystemProcessorPerformanceInformation, _buffer, _buffer.Length, out _);
        if (status != 0) return; // leave zeros on failure

        var handle = GCHandle.Alloc(_buffer, GCHandleType.Pinned);
        try
        {
            nint basePtr = handle.AddrOfPinnedObject();
            int n = Math.Min(_cpuCount, outLoads.Length);
            for (int i = 0; i < _cpuCount; i++)
            {
                var pi = Marshal.PtrToStructure<PerfInfo>(basePtr + i * _stride);
                long idle = pi.IdleTime;
                long total = pi.KernelTime + pi.UserTime; // Kernel already includes idle
                long dIdle = idle - _prevIdle[i];
                long dTotal = total - _prevTotal[i];
                _prevIdle[i] = idle;
                _prevTotal[i] = total;

                if (_primed && i < n)
                {
                    float load = dTotal > 0 ? 1f - (float)dIdle / dTotal : 0f;
                    outLoads[i] = Math.Clamp(load, 0f, 1f);
                }
            }
            _primed = true;
        }
        finally { handle.Free(); }
    }
}
