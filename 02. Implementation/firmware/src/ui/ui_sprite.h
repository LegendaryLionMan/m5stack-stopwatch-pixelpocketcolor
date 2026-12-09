// ---------------------------------------------------------------------------
//  ui_sprite.h — the 5x upscaled pet sprite.
//
//  The game engine renders the pet into a 32 x 32 ARGB8888 buffer.  LVGL's
//  own scaling is phase shifted and bilinear filtered, which destroys the
//  8-bit look, so the UI does the 5x nearest-neighbour upscale itself and
//  hands LVGL a ready-to-blit image.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#pragma once

#include "lvgl.h"

namespace stopwatch {
namespace ui {

/// Edge length of the upscaled sprite shown on the pet stage.
inline constexpr lv_coord_t kSpriteEdge = 160;

/// Create a sprite widget as a child of `parent`.
///
/// Several widgets may share the same frame buffer, so the live stage and
/// the evolution cinematic can both show the pet.
/// Returns nullptr when the frame buffer could not be allocated.
lv_obj_t * sprite_create(lv_obj_t * parent);

/// The first sprite widget (nullptr before sprite_create()).
lv_obj_t * sprite_widget(void);

/// Copy the current engine frame into the 4x buffer and repaint.
void sprite_refresh(void);

/// Release the frame buffer.
void sprite_destroy(void);

}  // namespace ui
}  // namespace stopwatch
