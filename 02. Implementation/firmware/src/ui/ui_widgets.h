// ---------------------------------------------------------------------------
//  ui_widgets.h — the shared widget vocabulary of the PIXELPOCKET COLOR UI.
//
//  Every screen is built from these few pieces, which keeps the look
//  consistent and keeps the screen modules short.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#pragma once

#include "lvgl.h"

#include "ui/ui_icons.h"
#include "ui/ui_theme.h"

namespace stopwatch {
namespace ui {

// ---------------------------------------------------------------------------
//  Panels
// ---------------------------------------------------------------------------

/// An opaque rounded card.  Used for the HUD band, menu panels and the
/// mini-game play field.
lv_obj_t * card(lv_obj_t * parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                uint32_t color, lv_coord_t radius = 14);

/// A fully transparent container that covers the whole screen.  Use it as
/// the parent of a screen's widgets so the screen root stays clean.
lv_obj_t * layer(lv_obj_t * parent);

// ---------------------------------------------------------------------------
//  Buttons
// ---------------------------------------------------------------------------

/// A round button: a coloured disc with a 32 x 32 pixel-art icon on top.
/// The icon is centred, the disc is `size` pixels across.
lv_obj_t * icon_button(lv_obj_t * parent, Icon id, lv_coord_t x, lv_coord_t y,
                       lv_coord_t size, uint32_t disc_color, lv_event_cb_t cb, void * user_data);

/// A rounded button with a centred text caption.
lv_obj_t * text_button(lv_obj_t * parent, const char * caption, lv_coord_t x, lv_coord_t y,
                       lv_coord_t w, lv_coord_t h, uint32_t bg_color, uint32_t text_color,
                       lv_event_cb_t cb, void * user_data);

// ---------------------------------------------------------------------------
//  Lists
// ---------------------------------------------------------------------------

constexpr int kMaxListRows = 20;

/// Height of a normal (comfortable) list row.
constexpr lv_coord_t kRowHeight = 48;

/// A scrollable column of menu rows.
///
/// A row is: a 32 x 32 pixel-art icon, a title, and an optional right
/// aligned value.  Rows are appended in order; `list_clear()` empties the
/// list so it can be refilled whenever the game state changes.  Clearing
/// only hides the rows, they are recycled by the next `list_add()`.
struct List {
    lv_obj_t * container = nullptr;
    lv_obj_t * rows[kMaxListRows] = {nullptr};
    lv_event_cb_t cbs[kMaxListRows] = {nullptr};
    void * args[kMaxListRows] = {nullptr};
    int count = 0;
    /// Width of the rows.  Stored explicitly because LVGL has not run its
    /// layout pass yet when the first row is built, so the container's
    /// measured size cannot be queried at that point.
    lv_coord_t width = 0;
    /// Height of every row in this list.
    lv_coord_t row_height = kRowHeight;
};

/// Create an empty list.  The list scrolls vertically when it overflows.
void list_create(List * list, lv_obj_t * parent, lv_coord_t x, lv_coord_t y,
                 lv_coord_t w, lv_coord_t h);

/// Change the row height.  Existing rows are re-laid out immediately.
void list_set_row_height(List * list, lv_coord_t row_height);

/// Remove every row.
void list_clear(List * list);

/// Append a row.  `value` may be nullptr.  `value_color` is used for the
/// value text.  `cb` receives LV_EVENT_CLICKED with `user_data`.
lv_obj_t * list_add(List * list, Icon id, const char * title, const char * value,
                    uint32_t value_color, lv_event_cb_t cb, void * user_data);

/// Update the right hand value text of a row created by list_add().
void list_set_value(lv_obj_t * row, const char * value, uint32_t color);

/// Highlight a list row for physical-button menu navigation (-1 clears focus).
void list_set_selected(List * list, int selected_index);

/// Cascade the rows in (staggered slide from the right).  Call once after a
/// screen builds its list; the animation runs from widgets_tick().
void list_reveal(List * list);

/// Forget a list that is about to be rebuilt or hidden (stops its cascade).
void list_forget(List * list);

// ---------------------------------------------------------------------------
//  Bars
// ---------------------------------------------------------------------------

/// A micro stat bar: a 20 x 20 pixel-art icon on the left and a colour
/// coded bar on the right.  The whole thing is `w` pixels wide including
/// the icon.  Returns the container object.
lv_obj_t * stat_bar(lv_obj_t * parent, Icon id, lv_coord_t x, lv_coord_t y,
                    lv_coord_t w, lv_coord_t h, uint32_t fallback_color);

/// Update the value (0..100) of a stat bar.  The bar recolours itself
/// with stat_color().
void stat_bar_set(lv_obj_t * container, uint8_t percent);

/// A plain progress bar (used for the evolution progress).
lv_obj_t * progress_bar(lv_obj_t * parent, lv_coord_t x, lv_coord_t y, lv_coord_t w,
                         lv_coord_t h, uint32_t color);

/// Update a progress bar (0..100).
void progress_bar_set(lv_obj_t * bar, uint8_t percent);

// ---------------------------------------------------------------------------
//  Toasts
// ---------------------------------------------------------------------------

/// Show a short message near the top of the screen.  It fades out on its
/// own; calling toast() again replaces the running message.
void toast(const char * text, uint32_t color);

/// Vertical anchor (top edge, in pixels) for the toast banner.
///
/// The banner is a transient overlay, so every screen must reserve a band
/// for it.  The stage anchors it between the HUD card and the pet sprite;
/// the menus anchor it just under the HUD card; the mini-game anchors it
/// below the play field.  Setting the anchor also moves a banner that is
/// already on screen.
void toast_set_anchor(lv_coord_t y);

// ---------------------------------------------------------------------------
//  Particles
// ---------------------------------------------------------------------------

/// Spawn a floating pixel-art particle (hearts, Zzz, sparkles, ...).
void particle_spawn(Icon id, uint32_t color);

/// Remove every live particle.
void particles_clear(void);

// ---------------------------------------------------------------------------
//  Frame updates
// ---------------------------------------------------------------------------

/// Hand the shared overlay layer to the widget module.  The overlay must
/// sit on top of every screen so toasts and particles are always visible.
void widgets_init(lv_obj_t * overlay);

/// Advance the transient widgets (toast fade, particle motion).
void widgets_tick(uint32_t dt_ms);

}  // namespace ui
}  // namespace stopwatch
