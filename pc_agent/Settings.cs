using System.Text.Json;

namespace CyberVfdAgent;

/// <summary>Persisted user settings (%APPDATA%\CyberVFD\settings.json).</summary>
public sealed class Settings
{
    public string PortMode { get; set; } = "Auto";   // "Auto" | "Manual"
    public string? ManualPort { get; set; }
    public int Brightness { get; set; } = 255;         // 0..255
    public bool Backlight { get; set; } = true;
    public bool DevicePower { get; set; } = true;      // master on/off

    private static string Dir =>
        Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.ApplicationData), "CyberVFD");
    private static string FilePath => Path.Combine(Dir, "settings.json");

    public static Settings Load()
    {
        try
        {
            if (File.Exists(FilePath))
                return JsonSerializer.Deserialize<Settings>(File.ReadAllText(FilePath)) ?? new Settings();
        }
        catch { /* fall back to defaults on any read/parse error */ }
        return new Settings();
    }

    public void Save()
    {
        try
        {
            Directory.CreateDirectory(Dir);
            File.WriteAllText(FilePath,
                JsonSerializer.Serialize(this, new JsonSerializerOptions { WriteIndented = true }));
        }
        catch { /* best-effort; a failed save shouldn't crash the tray */ }
    }

    public static string FolderPath => Dir;
}
