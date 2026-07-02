#pragma once
#include <Arduino.h>
#include "graphics/renderers/vfd_monitor_renderer.h"
#include "device_control.h"

// ---------------------------------------------------------------------------
// Serial ingest: receives packets from the Windows PC agent (pc_agent/) over the
// native USB-CDC link and dispatches them.
//
// Protocol (ASCII, '\n'-terminated lines, PC -> ESP32):
//   "CVFD?"            handshake probe. We reply "CVFD1 CyberVFD".
//   "D|<fields...>"    one data frame (see VfdMonitorRenderer::applyPacket).
//   "C|<key>|<val>"    control command:
//                        C|PWR|0|1  device master power (0 = force everything off)
//                        C|BL|0|1   LED backlight on/off
//                        C|BR|0..255 panel brightness
//
// The reply magic lets the agent identify this device among all COM ports
// without disturbing unrelated serial hardware. Reading is fully non-blocking.
// ---------------------------------------------------------------------------

class SerialIngest {
public:
    // Call once per loop(). Drains all available serial bytes, dispatching any
    // complete lines. `mon` gets data frames; `ctrl` gets control commands.
    void pump(VfdMonitorRenderer& mon, DeviceControl& ctrl) {
        while (Serial.available() > 0) {
            char c = (char)Serial.read();
            if (c == '\r') continue;
            if (c == '\n') {
                handleLine(line_, mon, ctrl);
                line_ = "";
            } else if (line_.length() < 512) {
                line_ += c;
            } else {
                // Overlong line (garbage / framing loss): drop it.
                line_ = "";
            }
        }
    }

private:
    String line_;

    void handleLine(const String& l, VfdMonitorRenderer& mon, DeviceControl& ctrl) {
        if (l.length() == 0) return;
        if (l == "CVFD?") {
            Serial.println("CVFD1 CyberVFD");
            return;
        }
        if (l.startsWith("D|")) {
            mon.applyPacket(l);
        } else if (l.startsWith("C|")) {
            handleControl(l, ctrl);
        }
    }

    void handleControl(const String& l, DeviceControl& ctrl) {
        int p1 = l.indexOf('|');
        int p2 = l.indexOf('|', p1 + 1);
        String key = (p2 < 0) ? l.substring(p1 + 1) : l.substring(p1 + 1, p2);
        int v = (p2 < 0) ? 0 : l.substring(p2 + 1).toInt();
        if (key == "PWR")      ctrl.masterOn  = (v != 0);
        else if (key == "BL")  ctrl.backlight = (v != 0);
        else if (key == "BR")  ctrl.setBrightness((uint8_t)constrain(v, 0, 255));
    }
};
