#pragma once
#include <Arduino.h>
#include "graphics/renderers/vfd_monitor_renderer.h"

// ---------------------------------------------------------------------------
// Serial ingest: receives system-metrics packets from the Windows PC agent
// (pc_agent/) over the native USB-CDC link and feeds them into the VFD monitor
// renderer.
//
// Protocol (ASCII, '\n'-terminated lines, PC -> ESP32):
//   "CVFD?"                     handshake probe. We reply "CVFD1 CyberVFD".
//   "D|<fields...>"             one data frame (see VfdMonitorRenderer::applyPacket).
//
// The reply magic lets the agent identify this device among all COM ports
// without disturbing unrelated serial hardware. Reading is fully non-blocking.
// ---------------------------------------------------------------------------

class SerialIngest {
public:
    // Call once per loop(). Drains all available serial bytes, dispatching any
    // complete lines. `mon` receives parsed data frames.
    void pump(VfdMonitorRenderer& mon) {
        while (Serial.available() > 0) {
            char c = (char)Serial.read();
            if (c == '\r') continue;
            if (c == '\n') {
                handleLine(line_, mon);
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

    void handleLine(const String& l, VfdMonitorRenderer& mon) {
        if (l.length() == 0) return;
        if (l == "CVFD?") {
            Serial.println("CVFD1 CyberVFD");
            return;
        }
        if (l.startsWith("D|")) {
            mon.applyPacket(l);
        }
    }
};
