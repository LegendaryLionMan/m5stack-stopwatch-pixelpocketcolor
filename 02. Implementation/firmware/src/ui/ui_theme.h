// ---------------------------------------------------------------------------
//  ui_theme.h — PIXELPOCKET COLOR visual theme.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
//
//  Everything the UI needs to look like an 8-bit Game Boy Color virtual pet
//  lives here: the palette, the panel geometry, the font ladder and a couple
//  of small helpers that convert game state into colours.
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>
#include <string.h>

#include "lvgl.h"

#ifndef WATCH_HOT_FN
#if defined(__GNUC__) && defined(__XTENSA__)
#define WATCH_HOT_FN __attribute__((optimize("O2")))
#else
#define WATCH_HOT_FN
#endif
#endif

namespace stopwatch {
namespace ui {

// ---------------------------------------------------------------------------
//  Panel geometry — the M5Stack StopWatch CO5300 is a 468 x 468 round AMOLED.
// ---------------------------------------------------------------------------

/// Full panel resolution.
inline constexpr lv_coord_t kScreenSize = 468;

/// Radius of the physical display circle.
inline constexpr lv_coord_t kScreenRadius = 234;

/// Largest square that fits inside the circle (inscribed safe zone).
inline constexpr lv_coord_t kSafeZone = 330;

/// (kScreenSize - kSafeZone) / 2 — the corner padding of the safe zone.
inline constexpr lv_coord_t kCornerPad = 69;

/// Radius of the outer rim rings that hug the bezel.
inline constexpr lv_coord_t kRimRadius = 224;

/// Thickness of the rim rings.
inline constexpr lv_coord_t kRimWidth = 8;

/// Radius of the inner "pet stage" ring.
inline constexpr lv_coord_t kStageRadius = 152;

// --- Vertical bands (468 x 468 circular chord-safe geometry) ----------------

/// Top HUD pill: pet name / stage badge / level / coins / battery.
inline constexpr lv_coord_t kHudTop = 52;
inline constexpr lv_coord_t kHudBottom = 98;

/// Live pet stage.
inline constexpr lv_coord_t kStageTop = 102;
inline constexpr lv_coord_t kStageBottom = 314;

/// Compact four-stat micro bars.
inline constexpr lv_coord_t kBarsTop = 318;
inline constexpr lv_coord_t kBarsBottom = 340;

/// Bottom radial action dock (52x52 touch targets following the lower bezel).
inline constexpr lv_coord_t kDockTop = 323;
inline constexpr lv_coord_t kDockBottom = 430;

/// The 5x scaled sprite is 160 x 160 on the stage.
inline constexpr lv_coord_t kSpriteSize = 160;

// ---------------------------------------------------------------------------
//  Palette — a Game Boy Color flavoured 8-bit palette.
// ---------------------------------------------------------------------------

constexpr uint32_t kColBg        = 0x0B0E1A;  // deep indigo backdrop
constexpr uint32_t kColBgSoft    = 0x161B2E;  // panel / card background
constexpr uint32_t kColCard      = 0x1E2540;  // raised card
constexpr uint32_t kColCardHi    = 0x2B3B68;  // active focused menu row fill
constexpr uint32_t kColTrack     = 0x2A3350;  // inactive rim / bar track
constexpr uint32_t kColText      = 0xF4F7FF;  // primary text
constexpr uint32_t kColTextDim   = 0x8E9AB8;  // secondary text
constexpr uint32_t kColTextDark  = 0x0B0E1A;  // text on a bright button

constexpr uint32_t kColCyan      = 0x22D3EE;  // XP rim / primary accent
constexpr uint32_t kColGold      = 0xFFC53D;  // coins / level / legendary
constexpr uint32_t kColGreen     = 0x4ADE80;  // healthy / confirm
constexpr uint32_t kColRed       = 0xFB7185;  // danger / hunger
constexpr uint32_t kColPink      = 0xF472B6;  // happiness / hearts
constexpr uint32_t kColPurple    = 0xA78BFA;  // energy / magic
constexpr uint32_t kColOrange    = 0xFB923C;  // hygiene / soap
constexpr uint32_t kColBlue      = 0x60A5FA;  // water / info

/// Colour used for a 0..100 statistic value.
inline uint32_t stat_color(uint8_t value) {
    if (value >= 70) return kColGreen;
    if (value >= 40) return kColGold;
    return kColRed;
}

/// Care-score colour: green -> yellow -> red.
inline uint32_t care_color(uint8_t care) {
    if (care >= 70) return kColGreen;
    if (care >= 40) return kColGold;
    return kColRed;
}

// ---------------------------------------------------------------------------
//  Fonts
//
//  Both native and esp32 lv_conf.h files enable:
//      montserrat 12, 14, 16, 20, 24, 28, 32, 40
// ---------------------------------------------------------------------------

inline const lv_font_t * font_micro()   { return &lv_font_montserrat_12; }
inline const lv_font_t * font_tiny()    { return &lv_font_montserrat_14; }
inline const lv_font_t * font_sub()     { return &lv_font_montserrat_16; }
inline const lv_font_t * font_small()   { return &lv_font_montserrat_20; }
inline const lv_font_t * font_medium()  { return &lv_font_montserrat_24; }
inline const lv_font_t * font_large()   { return &lv_font_montserrat_28; }
inline const lv_font_t * font_display() { return &lv_font_montserrat_32; }
inline const lv_font_t * font_huge()    { return &lv_font_montserrat_40; }

// ---------------------------------------------------------------------------
//  Small helpers
// ---------------------------------------------------------------------------

/// Avoid unnecessary LVGL invalidations when a label string did not change.
inline bool set_label_text_if_changed(lv_obj_t * label, const char * text) {
    if (label == nullptr) return false;
    const char * safe = (text != nullptr) ? text : "";
    const char * prev = lv_label_get_text(label);
    if (prev != nullptr && strcmp(prev, safe) == 0) return false;
    lv_label_set_text(label, safe);
    return true;
}

/// Set the background of an object to an opaque palette colour.
inline void set_bg(lv_obj_t * obj, uint32_t color) {
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
}

/// Remove every visual decoration from an object (used for containers).
inline void strip(lv_obj_t * obj) {
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(obj, 0, LV_PART_MAIN);
}

/// A label with the theme font + colour already applied.
inline lv_obj_t * make_label(lv_obj_t * parent, const char * text,
                             const lv_font_t * font, uint32_t color) {
    lv_obj_t * label = lv_label_create(parent);
    lv_label_set_text(label, text);
    lv_obj_set_style_text_font(label, font, LV_PART_MAIN);
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
    return label;
}

/// Centre a label on its parent.
inline void center_label(lv_obj_t * label) {
    lv_obj_center(label);
}

}  // namespace ui
}  // namespace stopwatch
