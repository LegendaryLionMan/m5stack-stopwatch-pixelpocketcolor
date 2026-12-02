// ---------------------------------------------------------------------------
//  ui_background.h — the full screen 2x nearest-neighbour background.
//
//  The baked backgrounds are 234 x 234 RGB565.  LVGL would have to scale
//  them (bilinear + phase shifted, which ruins the 8-bit look), so the UI
//  upscales them itself into a 468 x 468 RGB565 buffer.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>

#include "lvgl.h"

#include "assets/assets.h"

namespace stopwatch {
namespace ui {

/// Bytes a full screen RGB565 background buffer needs.
inline constexpr uint32_t kBackgroundBytes = 468u * 468u * 2u;

/// Create the background widget as a child of `parent`.
///
/// The 468 x 468 RGB565 frame buffer is allocated internally; on the device
/// it lands in PSRAM because it is far larger than the internal heap
/// threshold.
lv_obj_t * background_create(lv_obj_t * parent);

/// Show one of the baked backgrounds.
void background_set(assets::Bg which);

/// The background widget (nullptr before background_create()).
lv_obj_t * background_widget(void);

/// Release the widget (the pixel buffer stays owned by the caller).
void background_destroy(void);

}  // namespace ui
}  // namespace stopwatch
