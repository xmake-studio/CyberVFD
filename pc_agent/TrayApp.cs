using System.Diagnostics;
using System.Drawing;
using System.IO.Ports;
using System.Windows.Forms;

namespace CyberVfdAgent;

/// <summary>System-tray front end: a NotifyIcon with a context menu for status,
/// backlight, brightness, device power and port selection. No window is shown.</summary>
public sealed class TrayApp : ApplicationContext
{
    private static readonly (string label, int value)[] BrightnessSteps =
    {
        ("10%", 26), ("25%", 64), ("50%", 128), ("75%", 191), ("100%", 255),
    };

    private readonly Agent _agent;
    private readonly NotifyIcon _icon;
    private readonly System.Windows.Forms.Timer _timer;

    private readonly ToolStripMenuItem _statusItem = new("starting…") { Enabled = false };
    private readonly ToolStripMenuItem _portMenu = new("Port");
    private readonly ToolStripMenuItem _autoItem = new("Auto-detect");
    private readonly ToolStripMenuItem _backlightItem = new("Backlight");
    private readonly ToolStripMenuItem _brightnessMenu = new("Brightness");
    private readonly ToolStripMenuItem _powerItem = new("Device on");

    public TrayApp()
    {
        _agent = new Agent(Settings.Load());

        var menu = new ContextMenuStrip();
        menu.Items.Add(_statusItem);
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add(_powerItem);
        menu.Items.Add(_backlightItem);
        menu.Items.Add(_brightnessMenu);
        menu.Items.Add(_portMenu);
        menu.Items.Add(new ToolStripSeparator());
        menu.Items.Add("Open settings folder", null, (_, _) => OpenSettingsFolder());
        menu.Items.Add("Quit", null, (_, _) => Quit());

        _powerItem.Click += (_, _) => _agent.SetDevicePower(!_agent.DevicePower);
        _backlightItem.Click += (_, _) => _agent.SetBacklight(!_agent.Backlight);

        foreach (var (label, value) in BrightnessSteps)
        {
            var item = new ToolStripMenuItem(label) { Tag = value };
            item.Click += (_, _) => _agent.SetBrightness(value);
            _brightnessMenu.DropDownItems.Add(item);
        }

        _autoItem.Click += (_, _) => _agent.SetPortAuto();
        _portMenu.DropDownOpening += (_, _) => RebuildPortMenu();

        _icon = new NotifyIcon
        {
            Icon = MakeIcon(),
            Visible = true,
            Text = "CyberVFD",
            ContextMenuStrip = menu,
        };

        _agent.Start();

        _timer = new System.Windows.Forms.Timer { Interval = 1000 };
        _timer.Tick += (_, _) => RefreshUi();
        _timer.Start();
        RefreshUi();
    }

    private void RefreshUi()
    {
        bool connected = _agent.Connected;
        var snap = _agent.Last;

        string header;
        if (connected && snap != null && _agent.DevicePower)
            header = $"{_agent.Port} · CPU {snap.Threads.Average() * 100:F0}% {snap.Temp:F0}°C · GPU {snap.Gpu * 100:F0}%";
        else if (connected && !_agent.DevicePower)
            header = $"{_agent.Port} · device off";
        else if (connected)
            header = $"{_agent.Port} · connected";
        else
            header = _agent.Status;

        _statusItem.Text = header;
        _icon.Text = Truncate("CyberVFD — " + header, 63); // NotifyIcon.Text max 63 chars

        _powerItem.Checked = _agent.DevicePower;
        _powerItem.Text = _agent.DevicePower ? "Device on" : "Device off";
        _backlightItem.Checked = _agent.Backlight;

        int b = _agent.Brightness;
        foreach (ToolStripMenuItem it in _brightnessMenu.DropDownItems)
            it.Checked = (int)it.Tag! == NearestStep(b);
    }

    private void RebuildPortMenu()
    {
        _portMenu.DropDownItems.Clear();
        var (mode, manual) = _agent.PortConfig;

        _autoItem.Checked = mode == "Auto";
        _portMenu.DropDownItems.Add(_autoItem);
        _portMenu.DropDownItems.Add(new ToolStripSeparator());

        string[] ports;
        try { ports = SerialPort.GetPortNames().Distinct().OrderBy(n => n).ToArray(); }
        catch { ports = Array.Empty<string>(); }

        if (ports.Length == 0)
            _portMenu.DropDownItems.Add(new ToolStripMenuItem("(no COM ports)") { Enabled = false });

        foreach (var p in ports)
        {
            var item = new ToolStripMenuItem(p) { Checked = mode == "Manual" && manual == p };
            string name = p;
            item.Click += (_, _) => _agent.SetPortManual(name);
            _portMenu.DropDownItems.Add(item);
        }
    }

    private static int NearestStep(int b)
    {
        int best = BrightnessSteps[0].value;
        foreach (var (_, v) in BrightnessSteps)
            if (Math.Abs(v - b) < Math.Abs(best - b)) best = v;
        return best;
    }

    private static string Truncate(string s, int max) => s.Length <= max ? s : s[..max];

    private static void OpenSettingsFolder()
    {
        try
        {
            Directory.CreateDirectory(Settings.FolderPath);
            Process.Start(new ProcessStartInfo("explorer.exe", Settings.FolderPath) { UseShellExecute = true });
        }
        catch { /* ignore */ }
    }

    // A tiny generated icon (no external asset): a filled rounded rect with "VF".
    private static Icon MakeIcon()
    {
        using var bmp = new Bitmap(16, 16);
        using (var g = Graphics.FromImage(bmp))
        {
            g.SmoothingMode = System.Drawing.Drawing2D.SmoothingMode.AntiAlias;
            g.Clear(Color.Transparent);
            using var bg = new SolidBrush(Color.FromArgb(20, 200, 160));
            g.FillRectangle(bg, 1, 1, 14, 14);
            using var fg = new SolidBrush(Color.Black);
            using var font = new Font("Segoe UI", 7, FontStyle.Bold, GraphicsUnit.Pixel);
            g.DrawString("VF", font, fg, -1, 2);
        }
        return Icon.FromHandle(bmp.GetHicon());
    }

    private void Quit()
    {
        _timer.Stop();
        _icon.Visible = false;
        _icon.Dispose();
        _agent.Dispose();
        ExitThread();
    }
}
