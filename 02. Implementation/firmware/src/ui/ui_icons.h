// ---------------------------------------------------------------------------
//  ui_icons.h — hand-authored 8-bit pixel-art icons.
//
//  LVGL's Montserrat font ships no HEART / STAR / MOON symbols, so every
//  pictogram the game needs is drawn here as compact ASCII art and baked
//  into an LVGL image descriptor on first use.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#pragma once

#include "lvgl.h"

namespace stopwatch {
namespace ui {

/// Every pictogram used by the game.
enum class Icon : uint8_t {
    Feed = 0,
    Clean,
    Play,
    Heal,
    Sleep,
    More,
    Heart,
    Sparkle,
    Poop,
    Skull,
    Zzz,
    Coin,
    Egg,
    Trophy,
    Gear,
    Chart,
    Energy,
    Bag,
    Hat,
    Star,
    ArrowLeft,
    ArrowRight,
    Back,
    Count,
    Berry,

    /// Number of icons (not an icon itself).
    Num,
};

/// Edge length of every icon bitmap (square).
inline constexpr lv_coord_t kIconSize = 32;

/// Return the LVGL image descriptor of an icon.
///
/// The bitmaps are 32 x 32 RGB565A8 pixel art that lives in flash and is
/// shared by every instance, so showing an icon costs no RAM at all.
/// The pointer stays valid for the lifetime of the program.
const lv_image_dsc_t * icon(Icon id);

/// Create an `lv_image` widget that shows the icon.
///
/// `tint` == 0 keeps the baked three-tone palette.  A non-zero `tint`
/// recolours the icon to a single colour while keeping its alpha
/// silhouette (used for inline glyphs such as the mute indicator).
/// When `display_size != kIconSize`, stretches the 32x32 bitmap cleanly
/// instead of clipping it at widget bounds.
lv_obj_t * icon_image(lv_obj_t * parent, Icon id, uint32_t tint = 0,
                      lv_coord_t display_size = kIconSize);

}  // namespace ui
}  // namespace stopwatch
