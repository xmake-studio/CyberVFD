using System.Diagnostics;
using System.IO.Ports;

namespace CyberVfdAgent;

/// <summary>
/// Finds the CyberVFD among the COM ports and keeps a data link to it. Identifies
/// the device with a handshake: send "CVFD?", expect "CVFD1 ..." back. Survives
/// unplug/replug — Send() reports failure and the caller re-scans.
/// </summary>
public sealed class SerialLink : IDisposable
{
    private const string Probe = "CVFD?";
    private const string Magic = "CVFD1";

    private SerialPort? _port;
    public bool Connected => _port is { IsOpen: true };
    public string? PortName => _port?.PortName;

    /// <summary>Scan every COM port and connect to the first that answers the handshake.</summary>
    public bool TryConnect()
    {
        foreach (var name in SerialPort.GetPortNames().Distinct().OrderBy(n => n))
        {
            if (Probe1(name)) return true;
        }
        return false;
    }

    /// <summary>Handshake a single named port (used in manual-port mode).</summary>
    public bool TryConnectTo(string name) => Probe1(name);

    /// <summary>Close the current link (e.g. when the user changes the port setting).</summary>
    public void Disconnect() => Drop();

    private bool Probe1(string name)
    {
        SerialPort? sp = null;
        try
        {
            sp = new SerialPort(name, 115200)
            {
                ReadTimeout = 300,
                WriteTimeout = 800,
                NewLine = "\n",
                DtrEnable = true, // present as a terminal; steady DTR won't reset the C3
                RtsEnable = true,
            };
            sp.Open();
            System.Threading.Thread.Sleep(60);
            sp.DiscardInBuffer();
            sp.Write(Probe + "\n");

            var sw = Stopwatch.StartNew();
            while (sw.ElapsedMilliseconds < 1000)
            {
                string line;
                try { line = sp.ReadLine(); }
                catch (TimeoutException) { continue; }
                if (line.Contains(Magic))
                {
                    _port = sp;
                    return true;
                }
            }
            sp.Close();
            sp.Dispose();
            return false;
        }
        catch
        {
            try { sp?.Dispose(); } catch { /* ignore */ }
            return false;
        }
    }

    /// <summary>Write one frame. Returns false (and drops the link) on any I/O error.</summary>
    public bool Send(string frame)
    {
        if (_port is not { IsOpen: true }) return false;
        try
        {
            _port.Write(frame + "\n");
            // Drain anything the device echoed back so the input buffer never grows.
            if (_port.BytesToRead > 0) _port.DiscardInBuffer();
            return true;
        }
        catch
        {
            Drop();
            return false;
        }
    }

    private void Drop()
    {
        try { _port?.Close(); } catch { /* ignore */ }
        try { _port?.Dispose(); } catch { /* ignore */ }
        _port = null;
    }

    public void Dispose() => Drop();
}
