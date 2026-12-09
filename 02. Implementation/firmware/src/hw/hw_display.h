// ---------------------------------------------------------------------------
//  hw_display.h — M5Unified display / touch glue
//
//  Lives in src/hw/ because it is the only place allowed to talk to the
//  ESP32-S3 hardware. src/ui/ must stay free of Arduino / ESP32 headers.
// ---------------------------------------------------------------------------
#pragma once

#include <lvgl.h>
#include <stdint.h>

namespace stopwatch {
namespace hw {

struct DisplayDiag {
    uint32_t flush_count = 0;
    uint32_t flush_pixels = 0;
    uint32_t last_nonzero_px = 0;
    uint16_t first_nonzero_rgb = 0;
    int16_t last_x1 = 0;
    int16_t last_y1 = 0;
    int16_t last_x2 = 0;
    int16_t last_y2 = 0;
    uint32_t touch_events = 0;
    int16_t last_touch_x = -1;
    int16_t last_touch_y = -1;
    uint8_t expander_addr = 0;
};

/// Bring up M5IOE1 panel rails + M5Unified (CO5300 468x468 AMOLED panel +
/// CST820B touch) and create the LVGL display and touch input devices.
bool begin(void);

/// Refresh the M5Unified drivers once per main-loop iteration.
void poll(void);

/// Panel resolution reported by M5GFX (468 x 468).
int panel_width(void);
int panel_height(void);

/// Snapshot of display flush + IO expander diagnostics.
void get_display_diag(DisplayDiag * out);

}  // namespace hw
}  // namespace stopwatch
