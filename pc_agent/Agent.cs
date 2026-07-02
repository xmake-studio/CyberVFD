namespace CyberVfdAgent;

/// <summary>
/// Background worker: owns the metrics collector and serial link, streams data at
/// 1 Hz, and applies queued control commands. All mutable state is guarded by a
/// lock so the tray UI thread can read status and change settings safely.
/// </summary>
public sealed class Agent : IDisposable
{
    private readonly object _lock = new();
    private readonly Settings _settings;
    private readonly Queue<string> _outbox = new();
    private readonly SerialLink _link = new();

    // Opened lazily and only kept alive while we actually stream data (connected +
    // device on). LibreHardwareMonitor loads a kernel driver and only reads sensors
    // when Read() is called, so releasing it means zero polling and no driver held.
    private MetricsCollector? _metrics;

    private Thread? _thread;
    private volatile bool _stop;
    private volatile bool _reconnect;

    // --- status (read by the UI) ---
    public bool Connected { get; private set; }
    public string? Port { get; private set; }
    public string Status { get; private set; } = "starting…";
    public Snapshot? Last { get; private set; }

    public Agent(Settings s) => _settings = s;

    public void Start()
    {
        _thread = new Thread(Run) { IsBackground = true, Name = "cybervfd-agent" };
        _thread.Start();
    }

    // ---- settings snapshot for the menu (thread-safe reads) ----
    public (string mode, string? port) PortConfig { get { lock (_lock) return (_settings.PortMode, _settings.ManualPort); } }
    public int Brightness { get { lock (_lock) return _settings.Brightness; } }
    public bool Backlight { get { lock (_lock) return _settings.Backlight; } }
    public bool DevicePower { get { lock (_lock) return _settings.DevicePower; } }

    // ---- mutations from the UI ----
    public void SetBrightness(int v)
    {
        v = Math.Clamp(v, 0, 255);
        lock (_lock) { _settings.Brightness = v; _outbox.Enqueue($"C|BR|{v}"); _settings.Save(); }
    }
    public void SetBacklight(bool on)
    {
        lock (_lock) { _settings.Backlight = on; _outbox.Enqueue($"C|BL|{(on ? 1 : 0)}"); _settings.Save(); }
    }
    public void SetDevicePower(bool on)
    {
        lock (_lock) { _settings.DevicePower = on; _outbox.Enqueue($"C|PWR|{(on ? 1 : 0)}"); _settings.Save(); }
    }
    public void SetPortAuto()
    {
        lock (_lock) { _settings.PortMode = "Auto"; _settings.ManualPort = null; _settings.Save(); }
        _reconnect = true;
    }
    public void SetPortManual(string port)
    {
        lock (_lock) { _settings.PortMode = "Manual"; _settings.ManualPort = port; _settings.Save(); }
        _reconnect = true;
    }

    private void Run()
    {
        while (!_stop)
        {
            if (_reconnect) { _link.Disconnect(); _reconnect = false; }

            if (!_link.Connected)
            {
                // No device: release LHM entirely so nothing polls and the driver unloads.
                ReleaseMetrics();

                var (mode, manual) = PortConfig;
                bool ok = mode == "Manual"
                    ? (manual != null && _link.TryConnectTo(manual))
                    : _link.TryConnect();

                if (ok)
                {
                    OnConnected();
                    SetStatus(true, _link.PortName, null);
                }
                else
                {
                    SetStatus(false, null, mode == "Manual" ? $"waiting for {manual}" : "searching…");
                    Sleep(1500);
                    continue;
                }
            }

            // Control frames first (brightness/backlight/power), then the data frame.
            string[] frames;
            lock (_lock) { frames = _outbox.ToArray(); _outbox.Clear(); }

            bool ok2 = true;
            foreach (var f in frames)
                if (!_link.Send(f)) { ok2 = false; break; }

            Snapshot? snap = null;
            if (ok2)
            {
                if (DevicePower)
                {
                    // Panel is showing metrics -> poll sensors (open LHM if needed).
                    EnsureMetrics();
                    snap = _metrics!.Read();
                    ok2 = _link.Send(snap.ToFrame());
                }
                else
                {
                    // Device forced off -> stop polling and unload LHM to save CPU.
                    ReleaseMetrics();
                }
            }

            if (!ok2)
            {
                // Re-queue the control frames we failed to deliver so they survive a reconnect.
                lock (_lock) foreach (var f in frames) _outbox.Enqueue(f);
                SetStatus(false, null, "link lost");
                continue;
            }

            lock (_lock) Last = snap;
            SetStatus(true, _link.PortName, null);
            Sleep(1000);
        }
    }

    // On (re)connect the firmware may have just reset, so push the full current state.
    private void OnConnected()
    {
        lock (_lock)
        {
            _outbox.Enqueue($"C|BR|{_settings.Brightness}");
            _outbox.Enqueue($"C|BL|{(_settings.Backlight ? 1 : 0)}");
            _outbox.Enqueue($"C|PWR|{(_settings.DevicePower ? 1 : 0)}");
        }
    }

    // Open LHM on first use and prime the delta-based readers (CPU load/freq need a
    // baseline sample, so the first *sent* frame a second later carries real values).
    private void EnsureMetrics()
    {
        if (_metrics == null)
        {
            _metrics = new MetricsCollector();
            _metrics.Read();
        }
    }

    private void ReleaseMetrics()
    {
        _metrics?.Dispose();
        _metrics = null;
    }

    private void SetStatus(bool connected, string? port, string? note)
    {
        lock (_lock)
        {
            Connected = connected;
            Port = port;
            if (note != null) Status = note;
            else if (connected) Status = "connected";
        }
    }

    private void Sleep(int ms)
    {
        for (int i = 0; i < ms && !_stop; i += 100)
            Thread.Sleep(Math.Min(100, ms - i));
    }

    public void Dispose()
    {
        _stop = true;
        _thread?.Join(1500);
        _link.Dispose();
        ReleaseMetrics();
    }
}
