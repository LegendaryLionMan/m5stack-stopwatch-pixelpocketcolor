// ---------------------------------------------------------------------------
//  ui_minigame.cpp — the three playable mini-games.
//
//    Berry Catch, Pixel Timing Strike and Retro Memory.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#include "ui/ui_screens.h"

#include <math.h>
#include <stdio.h>

#include "game/game.h"
#include "ui/ui_icons.h"
#include "ui/ui_main.h"
#include "ui/ui_theme.h"
#include "ui/ui_widgets.h"
#include "ui/ui_fx.h"
#include "ui/ui_sprite.h"

namespace stopwatch {
namespace ui {
namespace {

// ---------------------------------------------------------------------------
//  Layout (468 x 468 chord-safe)
// ---------------------------------------------------------------------------

constexpr lv_coord_t kFieldX = 76;
constexpr lv_coord_t kFieldY = 104;
constexpr lv_coord_t kFieldW = 316;
constexpr lv_coord_t kFieldH = 222;
constexpr lv_coord_t kFieldPadX = 18;
constexpr lv_coord_t kFieldIconSize = 40;

constexpr lv_coord_t kRingSize = 244;
constexpr lv_coord_t kRingX = (kScreenSize - kRingSize) / 2;   // 112
constexpr lv_coord_t kRingY = 106;
constexpr lv_coord_t kRingCx = kRingX + kRingSize / 2;         // 234
constexpr lv_coord_t kRingCy = kRingY + kRingSize / 2;         // 228
constexpr lv_coord_t kRingStroke = 14;
constexpr lv_coord_t kRingRadius = kRingSize / 2 - kRingStroke / 2;  // 115

constexpr uint32_t kBerryDurationMs = 25000;

// ---------------------------------------------------------------------------
//  Widgets
// ---------------------------------------------------------------------------

lv_obj_t * s_root = nullptr;
lv_obj_t * s_title = nullptr;
lv_obj_t * s_score = nullptr;

lv_obj_t * s_berry = nullptr;
lv_obj_t * s_berry_field = nullptr;
lv_obj_t * s_berry_touch = nullptr;
lv_obj_t * s_berry_item = nullptr;
lv_obj_t * s_berry_pet = nullptr;
lv_obj_t * s_berry_time = nullptr;

lv_obj_t * s_timing = nullptr;
lv_obj_t * s_timing_arc = nullptr;
lv_obj_t * s_timing_cursor = nullptr;
lv_obj_t * s_timing_combo = nullptr;

lv_obj_t * s_memory = nullptr;
lv_obj_t * s_mem_pads[4] = {nullptr, nullptr, nullptr, nullptr};
lv_obj_t * s_mem_hint = nullptr;

lv_obj_t * s_result = nullptr;
lv_obj_t * s_result_title = nullptr;
lv_obj_t * s_result_body = nullptr;

int s_selected_pad = 0;
bool s_result_shown = false;

// --- animation state --------------------------------------------------------
constexpr lv_coord_t kCatcherBox = 160;      // shared sprite buffer edge
constexpr int32_t kCatcherScale = 102;       // 160 px * 102/256 ~= 64 px
constexpr lv_coord_t kCatcherSize = 64;
constexpr uint32_t kResultPopMs = 420;
constexpr uint32_t kResultCountMs = 700;

lv_obj_t * s_result_stars[3] = {nullptr, nullptr, nullptr};
lv_obj_t * s_timing_glow = nullptr;
uint32_t s_shake_ms = 0;          // field / ring shake after a bomb or miss
uint32_t s_result_ms = 0;         // time since the result card opened
uint32_t s_pad_press_ms[4] = {0, 0, 0, 0};
int8_t s_last_lit = -1;
uint8_t s_stars_earned = 0;
uint32_t s_clock_ms = 0;
int32_t s_item_spin = 0;
uint8_t s_last_combo = 0;

// ---------------------------------------------------------------------------
//  Helpers
// ---------------------------------------------------------------------------

const uint32_t kMemColors[4] = { kColRed, kColGreen, kColBlue, kColGold };

void on_exit_clicked(lv_event_t * e) {
    LV_UNUSED(e);
    game::minigame_stop();
    ui::show(Screen::Stage);
}

void on_field_touch(lv_event_t * e) {
    lv_indev_t * indev = lv_event_get_indev(e);
    if (indev == nullptr) return;

    lv_point_t point;
    lv_indev_get_point(indev, &point);

    const int32_t span = kFieldW - kFieldPadX * 2 - kFieldIconSize;
    int32_t target = ((point.x - kFieldX - kFieldPadX - kFieldIconSize / 2) * 100) / span;
    if (target < 0) target = 0;
    if (target > 100) target = 100;

    game::minigame_input(game::Action::MiniBerryMovePct, static_cast<uint32_t>(target));
}

void on_timing_tapped(lv_event_t * e) {
    LV_UNUSED(e);
    const game::MiniGameState & mg = game::minigame_state();
    if (!mg.active || mg.kind != game::MiniGameKind::TimingStrike) return;

    // Feedback (HIT / MISS popups) follows the engine's ToneCoin / ToneFail
    // events, so a strike ignored during the pause between rounds shows
    // nothing (NEW-10).
    game::minigame_input(game::Action::MiniTimingHit, 0);
}

/// Press bounce and ring on a Memory pad (touch and BtnB alike, also when
/// the same pad is pressed twice in a row and lit_pad does not change).
/// Only while the player's input counts: the engine ignores presses during
/// playback ("WATCH!") and after the result card opens, so those get no
/// feedback that could hide or fake the pad being shown.
void pad_feedback(int i) {
    if (i < 0 || i > 3) return;
    const game::MiniGameState & mg = game::minigame_state();
    if (!mg.active || mg.showing || s_result_shown ||
        mg.kind != game::MiniGameKind::RetroMemory) {
        return;
    }
    s_pad_press_ms[i] = 220;
    fx_ring(120 + (i % 2) * 122 + 53, 108 + (i / 2) * 114 + 53, kMemColors[i], 50, 74, 360, 4);
}

void on_pad_clicked(lv_event_t * e) {
    const intptr_t pad = (intptr_t)lv_event_get_user_data(e);
    if (s_result_shown) return;
    s_selected_pad = static_cast<int>(pad & 0x03);
    pad_feedback(s_selected_pad);
    game::minigame_input(game::Action::MiniMemoryPad, (uint32_t)pad);
}

void on_result_ok(lv_event_t * e) {
    LV_UNUSED(e);
    game::minigame_stop();
    ui::show(Screen::Stage);
}

void show_result(bool visible) {
    if (s_result == nullptr) return;
    lv_obj_set_hidden(s_result, !visible);
}

void hide_all_games() {
    if (s_berry != nullptr) lv_obj_set_hidden(s_berry, true);
    if (s_timing != nullptr) lv_obj_set_hidden(s_timing, true);
    if (s_memory != nullptr) lv_obj_set_hidden(s_memory, true);
}

void update_header() {
    const game::MiniGameState & mg = game::minigame_state();
    char buf[32];

    switch (mg.kind) {
        case game::MiniGameKind::BerryCatch:
            set_label_text_if_changed(s_title, "BERRY CATCH");
            break;
        case game::MiniGameKind::TimingStrike:
            set_label_text_if_changed(s_title, "TIMING STRIKE");
            break;
        case game::MiniGameKind::RetroMemory:
            set_label_text_if_changed(s_title, "RETRO MEMORY");
            break;
        default:
            set_label_text_if_changed(s_title, "MINI GAME");
            break;
    }

    snprintf(buf, sizeof(buf), "S %lu", (unsigned long)mg.score);
    set_label_text_if_changed(s_score, buf);
}

// ---------------------------------------------------------------------------
//  Screen API
// ---------------------------------------------------------------------------

void minigame_create(lv_obj_t * parent) {
    // Build mini-game stages BEFORE s_root so the HUD Back button and result
    // modal always sit cleanly above every game touch layer.

    // --- Berry Catch -------------------------------------------------------
    s_berry = layer(parent);
    lv_obj_set_hidden(s_berry, true);

    s_berry_field = card(s_berry, kFieldX, kFieldY, kFieldW, kFieldH, 0x2F64C8, 34);
    lv_obj_set_style_bg_grad_color(s_berry_field, lv_color_hex(0x9ADCFF), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(s_berry_field, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_border_color(s_berry_field, lv_color_hex(0x9BE7FF), LV_PART_MAIN);
    lv_obj_set_style_border_opa(s_berry_field, 170, LV_PART_MAIN);
    lv_obj_set_style_border_width(s_berry_field, 3, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(s_berry_field, true, LV_PART_MAIN);

    // Floor strip and a few background clouds (static: drawn once).
    lv_obj_t * floor = card(s_berry_field, 0, kFieldH - 30, kFieldW, 30, 0x2E9E5B, 0);
    lv_obj_set_style_bg_grad_color(floor, lv_color_hex(0x1E6B43), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(floor, LV_GRAD_DIR_VER, LV_PART_MAIN);
    lv_obj_set_style_border_side(floor, LV_BORDER_SIDE_TOP, LV_PART_MAIN);
    lv_obj_set_style_border_color(floor, lv_color_hex(0x7FE3A0), LV_PART_MAIN);
    lv_obj_set_style_border_width(floor, 3, LV_PART_MAIN);
    lv_obj_set_clickable(floor, false);
    static const lv_coord_t kClouds[3][3] = { {34, 26, 58}, {196, 44, 72}, {118, 86, 46} };
    for (const auto & c : kClouds) {
        lv_obj_t * cloud = card(s_berry_field, c[0], c[1], c[2], c[2] / 3, 0xFFFFFF, LV_RADIUS_CIRCLE);
        lv_obj_set_style_bg_opa(cloud, 120, LV_PART_MAIN);
        lv_obj_set_clickable(cloud, false);
    }

    s_berry_touch = lv_obj_create(s_berry_field);
    lv_obj_remove_style_all(s_berry_touch);
    lv_obj_set_size(s_berry_touch, kFieldW, kFieldH);
    lv_obj_set_pos(s_berry_touch, 0, 0);
    lv_obj_set_style_bg_opa(s_berry_touch, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_pad_all(s_berry_touch, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(s_berry_touch, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(s_berry_touch, false);
    lv_obj_add_event_cb(s_berry_touch, on_field_touch, LV_EVENT_PRESSED, nullptr);
    lv_obj_add_event_cb(s_berry_touch, on_field_touch, LV_EVENT_PRESSING, nullptr);

    // Children of s_berry_field use local coordinates padded inside rounded walls.
    s_berry_item = icon_image(s_berry_field, Icon::Berry, 0, 36);
    if (s_berry_item != nullptr) {
        lv_obj_set_clickable(s_berry_item, false);
        lv_obj_set_style_transform_pivot_x(s_berry_item, 18, LV_PART_MAIN);
        lv_obj_set_style_transform_pivot_y(s_berry_item, 18, LV_PART_MAIN);
    }

    // The catcher is the player's own pet (the shared sprite, scaled down);
    // a star stands in if the sprite pool is full.
    s_berry_pet = sprite_create(s_berry_field);
    if (s_berry_pet != nullptr) {
        lv_obj_set_style_transform_pivot_x(s_berry_pet, kCatcherBox / 2, LV_PART_MAIN);
        lv_obj_set_style_transform_pivot_y(s_berry_pet, kCatcherBox / 2, LV_PART_MAIN);
        lv_obj_set_style_transform_scale(s_berry_pet, kCatcherScale, LV_PART_MAIN);
    } else {
        s_berry_pet = icon_image(s_berry_field, Icon::Star, 0, kFieldIconSize);
    }
    if (s_berry_pet != nullptr) {
        lv_obj_set_clickable(s_berry_pet, false);
    }

    s_berry_time = progress_bar(s_berry, 104, kFieldY + kFieldH + 10, 260, 12, kColGreen);

    lv_obj_t * berry_hint = card(s_berry, 92, 358, 284, 26, kColCard, 13);
    lv_obj_set_style_border_color(berry_hint, lv_color_hex(kColCyan), LV_PART_MAIN);
    lv_obj_set_style_border_opa(berry_hint, LV_OPA_60, LV_PART_MAIN);
    lv_obj_set_style_border_width(berry_hint, 1, LV_PART_MAIN);
    lv_obj_t * bhl = make_label(berry_hint, "A/B: MOVE  •  DRAG  •  A+B: EXIT",
                                font_micro(), kColText);
    lv_obj_set_width(bhl, 276);
    lv_obj_set_style_text_align(bhl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_center(bhl);

    // --- Pixel Timing Strike ----------------------------------------------
    s_timing = layer(parent);
    lv_obj_set_hidden(s_timing, true);
    lv_obj_set_clickable(s_timing, false);

    s_timing_glow = lv_arc_create(s_timing);
    lv_obj_set_size(s_timing_glow, kRingSize + 16, kRingSize + 16);
    lv_obj_set_pos(s_timing_glow, kRingX - 8, kRingY - 8);
    lv_obj_remove_style(s_timing_glow, nullptr, LV_PART_KNOB);
    lv_obj_set_style_bg_opa(s_timing_glow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(s_timing_glow, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_timing_glow, kRingStroke + 16, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_timing_glow, lv_color_hex(kColGold), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(s_timing_glow, 60, LV_PART_INDICATOR);
    lv_obj_set_style_arc_rounded(s_timing_glow, false, LV_PART_INDICATOR);
    lv_obj_set_clickable(s_timing_glow, false);
    lv_arc_set_bg_angles(s_timing_glow, 0, 360);
    lv_arc_set_angles(s_timing_glow, 0, 0);

    s_timing_arc = lv_arc_create(s_timing);
    lv_obj_set_size(s_timing_arc, kRingSize, kRingSize);
    lv_obj_set_pos(s_timing_arc, kRingX, kRingY);
    lv_obj_set_style_bg_opa(s_timing_arc, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(s_timing_arc, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(s_timing_arc, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(s_timing_arc, 0, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_timing_arc, kRingStroke, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_timing_arc, kRingStroke, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_timing_arc, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_timing_arc, lv_color_hex(kColGold), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(s_timing_arc, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(s_timing_arc, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_opa(s_timing_arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_clickable(s_timing_arc, false);
    lv_arc_set_bg_angles(s_timing_arc, 0, 360);
    lv_arc_set_angles(s_timing_arc, 0, 0);

    s_timing_cursor = lv_obj_create(s_timing);
    lv_obj_remove_style_all(s_timing_cursor);
    lv_obj_set_size(s_timing_cursor, 24, 24);
    lv_obj_set_style_bg_color(s_timing_cursor, lv_color_hex(kColText), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_timing_cursor, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(s_timing_cursor, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_border_color(s_timing_cursor, lv_color_hex(kColCyan), LV_PART_MAIN);
    lv_obj_set_style_border_width(s_timing_cursor, 2, LV_PART_MAIN);
    lv_obj_set_style_pad_all(s_timing_cursor, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(s_timing_cursor, false);
    lv_obj_set_clickable(s_timing_cursor, false);

    lv_obj_t * combo_pill = card(s_timing, 154, 200, 160, 56, kColBgSoft, 28);
    lv_obj_set_style_border_color(combo_pill, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_border_width(combo_pill, 1, LV_PART_MAIN);
    lv_obj_set_clickable(combo_pill, false);
    s_timing_combo = make_label(combo_pill, "", font_medium(), kColGold);
    lv_obj_set_width(s_timing_combo, 152);
    lv_obj_set_style_text_align(s_timing_combo, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_center(s_timing_combo);

    lv_obj_t * timing_hint = card(s_timing, 92, 362, 284, 26, kColCard, 13);
    lv_obj_set_style_border_color(timing_hint, lv_color_hex(kColCyan), LV_PART_MAIN);
    lv_obj_set_style_border_opa(timing_hint, LV_OPA_60, LV_PART_MAIN);
    lv_obj_set_style_border_width(timing_hint, 1, LV_PART_MAIN);
    lv_obj_set_clickable(timing_hint, false);
    lv_obj_t * thl = make_label(timing_hint, "TAP OR B: STRIKE  •  HOLD A: EXIT",
                                font_micro(), kColText);
    lv_obj_set_width(thl, 276);
    lv_obj_set_style_text_align(thl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_center(thl);

    lv_obj_t * timing_tap = lv_obj_create(s_timing);
    lv_obj_remove_style_all(timing_tap);
    lv_obj_set_pos(timing_tap, 0, 102);
    lv_obj_set_size(timing_tap, kScreenSize, kScreenSize - 102);
    lv_obj_set_style_bg_opa(timing_tap, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_scrollable(timing_tap, false);
    lv_obj_set_clickable(timing_tap, true);
    lv_obj_add_event_cb(timing_tap, on_timing_tapped, LV_EVENT_PRESSED, nullptr);

    // --- Retro Memory ------------------------------------------------------
    s_memory = layer(parent);
    lv_obj_set_hidden(s_memory, true);

    for (int i = 0; i < 4; ++i) {
        const lv_coord_t x = 120 + (i % 2) * 122;
        const lv_coord_t y = 108 + (i / 2) * 114;

        lv_obj_t * pad = card(s_memory, x, y, 106, 106, kColCard, LV_RADIUS_CIRCLE);
        lv_obj_set_style_bg_color(pad, lv_color_mix(lv_color_hex(kMemColors[i]),
                                                    lv_color_hex(kColCard), 112), LV_PART_MAIN);
        lv_obj_set_style_transform_pivot_x(pad, 53, LV_PART_MAIN);
        lv_obj_set_style_transform_pivot_y(pad, 53, LV_PART_MAIN);
        lv_obj_set_style_border_color(pad, lv_color_hex(kMemColors[i]), LV_PART_MAIN);
        lv_obj_set_style_border_width(pad, 3, LV_PART_MAIN);
        lv_obj_set_clickable(pad, true);
        lv_obj_add_event_cb(pad, on_pad_clicked, LV_EVENT_CLICKED, (void *)(intptr_t)i);
        s_mem_pads[i] = pad;
    }

    lv_obj_t * mem_pill = card(s_memory, 124, 340, 220, 32, kColBgSoft, 16);
    lv_obj_set_style_border_color(mem_pill, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_border_width(mem_pill, 1, LV_PART_MAIN);
    s_mem_hint = make_label(mem_pill, "", font_small(), kColText);
    lv_obj_set_width(s_mem_hint, 212);
    lv_obj_set_style_text_align(s_mem_hint, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_center(s_mem_hint);

    lv_obj_t * mem_hint = card(s_memory, 92, 378, 284, 24, kColCard, 12);
    lv_obj_set_style_border_color(mem_hint, lv_color_hex(kColCyan), LV_PART_MAIN);
    lv_obj_set_style_border_opa(mem_hint, LV_OPA_60, LV_PART_MAIN);
    lv_obj_set_style_border_width(mem_hint, 1, LV_PART_MAIN);
    lv_obj_t * mhl = make_label(mem_hint, "A: NEXT PAD  •  B: TAP  •  HOLD A: EXIT",
                                font_micro(), kColText);
    lv_obj_set_width(mhl, 276);
    lv_obj_set_style_text_align(mhl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_center(mhl);

    // --- Top overlay: HUD + Back button + Result modal --------------------
    s_root = layer(parent);

    lv_obj_t * hud = card(s_root, 106, 48, 256, 46, kColBgSoft, 23);
    lv_obj_set_style_border_color(hud, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_border_width(hud, 1, LV_PART_MAIN);

    lv_obj_t * back_btn = icon_button(hud, Icon::Back, 4, 1, 44, kColCard, on_exit_clicked, nullptr);
    if (back_btn != nullptr) {
        lv_obj_set_style_border_color(back_btn, lv_color_hex(kColCyan), LV_PART_MAIN);
        lv_obj_set_style_border_width(back_btn, 1, LV_PART_MAIN);
    }

    s_title = make_label(hud, "MINI GAME", font_sub(), kColText);
    lv_obj_set_pos(s_title, 54, 12);

    s_score = make_label(hud, "S 0", font_sub(), kColGold);
    lv_obj_set_width(s_score, 68);
    lv_obj_set_style_text_align(s_score, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_pos(s_score, 256 - 14 - 68, 12);

    // --- result modal (468 x 468 centered) --------------------------------
    s_result = card(s_root, 89, 140, 290, 188, kColCard, 36);
    lv_obj_set_style_border_color(s_result, lv_color_hex(kColGold), LV_PART_MAIN);
    lv_obj_set_style_border_width(s_result, 2, LV_PART_MAIN);
    show_result(false);

    lv_obj_set_style_transform_pivot_x(s_result, 145, LV_PART_MAIN);
    lv_obj_set_style_transform_pivot_y(s_result, 94, LV_PART_MAIN);
    lv_obj_set_style_bg_grad_color(s_result, lv_color_hex(0x15192E), LV_PART_MAIN);
    lv_obj_set_style_bg_grad_dir(s_result, LV_GRAD_DIR_VER, LV_PART_MAIN);

    s_result_title = make_label(s_result, "TIME UP!", font_large(), kColGold);
    lv_obj_set_width(s_result_title, 260);
    lv_obj_set_style_text_align(s_result_title, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align(s_result_title, LV_ALIGN_TOP_MID, 0, 14);

    for (int i = 0; i < 3; ++i) {
        const lv_coord_t edge = (i == 1) ? 34 : 28;
        s_result_stars[i] = icon_image(s_result, Icon::Star, 0, edge);
        if (s_result_stars[i] == nullptr) continue;
        lv_obj_set_clickable(s_result_stars[i], false);
        lv_obj_set_pos(s_result_stars[i], 145 - 17 + (i - 1) * 40 + (34 - edge) / 2,
                       (i == 1) ? 50 : 55);
    }

    s_result_body = make_label(s_result, "", font_small(), kColText);
    lv_obj_set_width(s_result_body, 260);
    lv_obj_set_style_text_align(s_result_body, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align(s_result_body, LV_ALIGN_TOP_MID, 0, 90);

    text_button(s_result, "OK", (290 - 148) / 2, 124, 148, 46, kColGreen, kColTextDark,
                on_result_ok, nullptr);
}

void minigame_enter(Screen screen) {
    LV_UNUSED(screen);

    const game::MiniGameState & mg = game::minigame_state();

    hide_all_games();
    show_result(false);
    s_result_shown = false;
    s_selected_pad = 0;
    s_shake_ms = 0;
    s_result_ms = 0;
    s_last_lit = -1;
    s_last_combo = game::minigame_state().combo;
    for (uint32_t & ms : s_pad_press_ms) ms = 0;
    lv_obj_set_style_translate_x(s_berry_field, 0, LV_PART_MAIN);
    lv_obj_set_style_translate_x(s_timing, 0, LV_PART_MAIN);
    lv_obj_set_style_transform_scale(s_result, 256, LV_PART_MAIN);
    ui::sprite_refresh();

    switch (mg.kind) {
        case game::MiniGameKind::BerryCatch:
            lv_obj_set_hidden(s_berry, false);
            toast_set_anchor(382);
            break;
        case game::MiniGameKind::TimingStrike:
            lv_obj_set_hidden(s_timing, false);
            toast_set_anchor(386);
            break;
        case game::MiniGameKind::RetroMemory:
            lv_obj_set_hidden(s_memory, false);
            toast_set_anchor(398);
            break;
        default:
            break;
    }

    update_header();
}

uint8_t stars_for(const game::MiniGameState & mg) {
    // Berry Catch: one item falls at a time and is only catchable near the
    // floor, so a perfect 25 s round scores about 9.
    uint32_t s = mg.score;
    uint32_t two = 4, three = 7;
    if (mg.kind == game::MiniGameKind::TimingStrike) { two = 3; three = 5; }
    if (mg.kind == game::MiniGameKind::RetroMemory) {
        // Rounds won: the engine clears combo and score on a wrong pad, so a
        // failed game counts the rounds before the failing length (start 1);
        // a finished game has won all 8.
        s = (mg.combo > 0) ? mg.combo
                           : (mg.sequence_length > 0 ? mg.sequence_length - 1u : 0u);
        two = 4;
        three = 8;
    }
    if (s >= three) return 3;
    if (s >= two) return 2;
    return (s > 0) ? 1 : 0;
}

/// Screen-space centre of the Berry Catch catcher.
lv_point_t catcher_center(const game::MiniGameState & mg) {
    const lv_coord_t span_x = kFieldW - kFieldPadX * 2 - kCatcherSize;
    lv_point_t pt;
    pt.x = kFieldX + kFieldPadX + (mg.pet_x * span_x) / 100 + kCatcherSize / 2;
    pt.y = kFieldY + kFieldH - 30 - kCatcherSize / 2;
    return pt;
}

void tick_result(uint32_t dt_ms, const game::MiniGameState & mg) {
    if (!s_result_shown) return;
    if (s_result_ms > kResultPopMs + kResultCountMs + 400u) return;
    s_result_ms += dt_ms;
    const int32_t pop = (s_result_ms >= kResultPopMs)
                            ? 1024 : static_cast<int32_t>((s_result_ms * 1024u) / kResultPopMs);
    lv_obj_set_style_transform_scale(s_result, 128 + (128 * fx_ease_back(pop)) / 1024, LV_PART_MAIN);

    // Count the rewards up, then light the stars one by one.
    const uint32_t c = (s_result_ms > kResultPopMs) ? (s_result_ms - kResultPopMs) : 0u;
    const uint32_t f = (c >= kResultCountMs) ? 1024u : (c * 1024u) / kResultCountMs;
    char buf[48];
    snprintf(buf, sizeof(buf), "XP +%lu   COINS +%lu",
             static_cast<unsigned long>((mg.xp * f) / 1024u),
             static_cast<unsigned long>((mg.coins * f) / 1024u));
    set_label_text_if_changed(s_result_body, buf);
    for (int i = 0; i < 3; ++i) {
        if (s_result_stars[i] == nullptr) continue;
        const uint32_t at = kResultPopMs + 160u * static_cast<uint32_t>(i);
        const bool lit = (i < s_stars_earned) && s_result_ms >= at;
        const bool was = (i < s_stars_earned) && (s_result_ms - dt_ms) >= at;
        lv_obj_set_style_image_recolor_opa(s_result_stars[i], lit ? LV_OPA_TRANSP : 200, LV_PART_MAIN);
        if (lit && !was) {
            lv_area_t a;
            lv_obj_get_coords(s_result_stars[i], &a);
            fx_ring((a.x1 + a.x2) / 2, (a.y1 + a.y2) / 2, kColGold, 10, 34, 380, 3);
        }
    }
}

void minigame_tick(uint32_t dt_ms) {
    const game::MiniGameState & mg = game::minigame_state();
    char buf[48];
    s_clock_ms += dt_ms;

    update_header();

    // Shake after a bomb / miss: a decaying horizontal wiggle.
    if (s_shake_ms > 0) {
        s_shake_ms = (s_shake_ms > dt_ms) ? (s_shake_ms - dt_ms) : 0;
        const int32_t t = static_cast<int32_t>(((320u - s_shake_ms) * 1024u) / 320u);
        const lv_coord_t dx = static_cast<lv_coord_t>((8 * fx_sin(t * 4) * (1024 - t)) / (1024 * 1024));
        lv_obj_t * target = (mg.kind == game::MiniGameKind::BerryCatch) ? s_berry_field : s_timing;
        lv_obj_set_style_translate_x(target, s_shake_ms > 0 ? dx : 0, LV_PART_MAIN);
    }

    tick_result(dt_ms, mg);

    // --- Berry Catch (local coordinates inside s_berry_field) -------------
    if (mg.kind == game::MiniGameKind::BerryCatch) {
        const lv_coord_t span_y = kFieldH - 64;

        if (s_berry_item != nullptr) {
            // Same horizontal span as the catcher, so equal percentages (how
            // the engine judges a catch) line the two centres up.
            const lv_coord_t cspan = kFieldW - kFieldPadX * 2 - kCatcherSize;
            lv_obj_set_pos(s_berry_item,
                           kFieldPadX + (mg.item_x * cspan) / 100 + kCatcherSize / 2 - 18,
                           8 + (mg.item_y * span_y) / 100);
            const lv_image_dsc_t * dsc = icon((mg.item_kind == 0) ? Icon::Berry : Icon::Skull);
            if (dsc != nullptr && lv_image_get_src(s_berry_item) != dsc) {
                lv_image_set_src(s_berry_item, dsc);
            }
            // Falling items sway a little (rotation in 0.1 degree units).
            const int32_t sway = (120 * fx_sin(static_cast<int32_t>((s_clock_ms % 900u) * 1024u / 900u))) / 1024;
            if (sway != s_item_spin) {
                s_item_spin = sway;
                lv_obj_set_style_transform_rotation(s_berry_item, sway, LV_PART_MAIN);
            }
        }

        if (s_berry_pet != nullptr) {
            const lv_coord_t cspan = kFieldW - kFieldPadX * 2 - kCatcherSize;
            const lv_coord_t cx = kFieldPadX + (mg.pet_x * cspan) / 100 + kCatcherSize / 2;
            const lv_coord_t cy = kFieldH - 30 - kCatcherSize / 2 + 6;
            const lv_coord_t box = lv_obj_get_style_width(s_berry_pet, LV_PART_MAIN);
            lv_obj_set_pos(s_berry_pet, cx - box / 2, cy - box / 2);
        }

        const uint32_t percent = (mg.time_left_ms * 100u) / kBerryDurationMs;
        progress_bar_set(s_berry_time, static_cast<uint8_t>(percent > 100u ? 100u : percent));
    }

    // --- Pixel Timing Strike (0 deg = 3 o'clock clockwise, matching LVGL) -
    if (mg.kind == game::MiniGameKind::TimingStrike) {
        lv_arc_set_angles(s_timing_arc, mg.sweet_start, mg.sweet_end);
        lv_arc_set_angles(s_timing_glow, mg.sweet_start, mg.sweet_end);
        // The sweet spot breathes so the eye finds it.
        const int32_t breath = fx_sin(static_cast<int32_t>((s_clock_ms % 1100u) * 1024u / 1100u));
        lv_obj_set_style_arc_opa(s_timing_glow, static_cast<lv_opa_t>(54 + (40 * breath) / 1024),
                                 LV_PART_INDICATOR);

        const float rad = (float)mg.cursor_deg * 3.14159265f / 180.0f;
        const float px = (float)kRingCx + (float)kRingRadius * cosf(rad);
        const float py = (float)kRingCy + (float)kRingRadius * sinf(rad);
        lv_obj_set_pos(s_timing_cursor, (lv_coord_t)px - 12, (lv_coord_t)py - 12);

        snprintf(buf, sizeof(buf), "ROUND %u", (unsigned)mg.round);
        set_label_text_if_changed(s_timing_combo, buf);
    }

    // --- Retro Memory ------------------------------------------------------
    if (mg.kind == game::MiniGameKind::RetroMemory) {
        if (mg.combo > s_last_combo) minigame_fx(true);   // round won
        s_last_combo = mg.combo;
        if (mg.lit_pad != s_last_lit) {
            s_last_lit = mg.lit_pad;
            // Playback only: the player's own presses ring in pad_feedback().
            if (mg.showing && mg.lit_pad >= 0 && mg.lit_pad < 4) {
                const int i = mg.lit_pad;
                const lv_coord_t px = 120 + (i % 2) * 122 + 53;
                const lv_coord_t py = 108 + (i / 2) * 114 + 53;
                fx_ring(px, py, kMemColors[i], 50, 74, 360, 4);
                s_pad_press_ms[i] = 220;
            }
        }
        for (int i = 0; i < 4; ++i) {
            if (s_mem_pads[i] == nullptr) continue;
            const bool lit = (mg.lit_pad == i);
            const lv_color_t idle = lv_color_mix(lv_color_hex(kMemColors[i]), lv_color_hex(kColCard), 112);
            lv_obj_set_style_bg_color(s_mem_pads[i], lit ? lv_color_hex(kMemColors[i]) : idle,
                                      LV_PART_MAIN);
            int32_t scale = 256;
            if (s_pad_press_ms[i] > 0) {
                s_pad_press_ms[i] = (s_pad_press_ms[i] > dt_ms) ? (s_pad_press_ms[i] - dt_ms) : 0;
                const int32_t t = static_cast<int32_t>(((220u - s_pad_press_ms[i]) * 1024u) / 220u);
                scale = 256 - (22 * fx_sin(t / 2)) / 1024;
            }
            if (lv_obj_get_style_transform_scale_x(s_mem_pads[i], LV_PART_MAIN) != scale) {
                lv_obj_set_style_transform_scale(s_mem_pads[i], scale, LV_PART_MAIN);
            }
            const bool selected = (!mg.showing && mg.active && s_selected_pad == i);
            lv_obj_set_style_border_color(s_mem_pads[i],
                                          lv_color_hex(selected ? kColText : kMemColors[i]),
                                          LV_PART_MAIN);
            lv_obj_set_style_border_width(s_mem_pads[i], selected ? 4 : 3, LV_PART_MAIN);
        }

        if (mg.showing) {
            set_label_text_if_changed(s_mem_hint, "WATCH!");
        } else if (mg.sequence_length > 0) {
            snprintf(buf, sizeof(buf), "ROUND %u", (unsigned)mg.sequence_length);
            set_label_text_if_changed(s_mem_hint, buf);
        } else {
            set_label_text_if_changed(s_mem_hint, "YOUR TURN");
        }
    }

    // --- result ------------------------------------------------------------
    if (!mg.active && !s_result_shown) {
        s_result_shown = true;
        s_result_ms = 0;
        s_stars_earned = stars_for(mg);
        lv_obj_set_style_transform_scale(s_result, 128, LV_PART_MAIN);
        set_label_text_if_changed(s_result_body, "XP +0   COINS +0");
        for (lv_obj_t * star : s_result_stars) {
            if (star == nullptr) continue;
            lv_obj_set_style_image_recolor(star, lv_color_hex(0x2A3350), LV_PART_MAIN);
            lv_obj_set_style_image_recolor_opa(star, 200, LV_PART_MAIN);
        }
        if (s_stars_earned >= 2) fx_confetti(234, 150, s_stars_earned == 3 ? 26 : 14, 160);
        const char * title = "TIME UP!";
        if (mg.kind == game::MiniGameKind::TimingStrike) {
            title = "ROUND OVER!";
        } else if (mg.kind == game::MiniGameKind::RetroMemory) {
            title = (mg.score > 0) ? "COMPLETE!" : "GAME OVER!";
        }
        set_label_text_if_changed(s_result_title, title);
        show_result(true);
        lv_obj_move_to_index(s_result, -1);
    }
}

bool minigame_key(Key key, uint32_t param) {
    LV_UNUSED(param);

    const game::MiniGameState & mg = game::minigame_state();

    if (s_result_shown) {
        if (key == Key::A || key == Key::B || key == Key::ALong ||
            key == Key::BLong || key == Key::Back) {
            on_result_ok(nullptr);
            return true;
        }
        return false;
    }

    switch (key) {
        case Key::A:
            if (mg.kind == game::MiniGameKind::BerryCatch) {
                game::minigame_input(game::Action::MiniBerryLeft, 0);
                return true;
            }
            if (mg.kind == game::MiniGameKind::RetroMemory) {
                s_selected_pad = (s_selected_pad + 1) % 4;
                return true;
            }
            return false;

        case Key::B:
            if (mg.kind == game::MiniGameKind::BerryCatch) {
                game::minigame_input(game::Action::MiniBerryRight, 0);
                return true;
            }
            if (mg.kind == game::MiniGameKind::TimingStrike) {
                on_timing_tapped(nullptr);
                return true;
            }
            if (mg.kind == game::MiniGameKind::RetroMemory) {
                // Ring first: a press that ends the round starts the next
                // playback, and pad_feedback() stays quiet during playback.
                pad_feedback(s_selected_pad);
                game::minigame_input(game::Action::MiniMemoryPad, (uint32_t)s_selected_pad);
                return true;
            }
            return false;

        case Key::ALong:
        case Key::BLong:
        case Key::Back:
            game::minigame_stop();
            ui::show(Screen::Stage);
            return true;

        default:
            return false;
    }
}

}  // namespace

void minigame_fx(bool good) {
    if (s_root == nullptr) return;
    const game::MiniGameState & mg = game::minigame_state();
    switch (mg.kind) {
        case game::MiniGameKind::BerryCatch: {
            const lv_point_t c = catcher_center(mg);
            if (good) {
                BurstSpec spec;
                spec.x = c.x;
                spec.y = c.y - 20;
                spec.count = 3;
                spec.angle_min = 230;
                spec.angle_max = 310;
                spec.speed_min = 14;
                spec.speed_max = 24;
                spec.gravity = 4;
                spec.life_ms = 700;
                spec.size = 18;
                fx_burst(Icon::Sparkle, spec);
                fx_dots(c.x, c.y - 16, 6, 0xFF8FB0, 200, 340, 28, 8, 5);
                fx_popup("+1", kColGold, c.x, c.y - 52, font_medium(), 0, 800);
            } else {
                fx_dots(c.x, c.y - 16, 8, 0x9AA3B5, 180, 360, 32, 6, 7);
                fx_popup("OUCH!", kColRed, c.x, c.y - 52, font_sub(), 0, 800);
                fx_flash(kColRed, 220, 70);
                s_shake_ms = 320;
            }
            break;
        }
        case game::MiniGameKind::TimingStrike: {
            const float rad = static_cast<float>(mg.cursor_deg) * 3.14159265f / 180.0f;
            const lv_coord_t px = static_cast<lv_coord_t>(kRingCx + kRingRadius * cosf(rad));
            const lv_coord_t py = static_cast<lv_coord_t>(kRingCy + kRingRadius * sinf(rad));
            if (good) {
                fx_ring(px, py, kColGold, 12, 52, 420, 4);
                fx_ring(kRingCx, kRingCy, kColGold, kRingSize / 2 - 4, kRingSize / 2 + 26, 480, 3);
                BurstSpec spec;
                spec.x = px;
                spec.y = py;
                spec.count = 4;
                spec.angle_min = 0;
                spec.angle_max = 359;
                spec.speed_min = 12;
                spec.speed_max = 24;
                spec.gravity = 2;
                spec.life_ms = 700;
                spec.size = 18;
                fx_burst(Icon::Star, spec);
                const char * word = (mg.combo >= 3) ? "PERFECT!" : (mg.combo == 2 ? "GREAT!" : "HIT!");
                fx_popup(word, kColGold, kRingCx, kRingCy - 46, font_medium(), 0, 760);
            } else {
                fx_ring(px, py, kColRed, 12, 40, 320, 3);
                fx_popup("MISS", kColRed, kRingCx, kRingCy - 46, font_medium(), 0, 700);
                s_shake_ms = 320;
            }
            break;
        }
        case game::MiniGameKind::RetroMemory:
            if (good) {
                fx_popup("NICE!", kColGreen, 234, 228, font_medium(), 0, 760);
                fx_confetti(234, 228, 10, 200);
            } else {
                fx_popup("OOPS!", kColRed, 234, 228, font_medium(), 0, 760);
                fx_flash(kColRed, 220, 70);
            }
            break;
        default:
            break;
    }
}

const ScreenApi & minigame_api(void) {
    static const ScreenApi api = { minigame_create, minigame_enter, minigame_tick, minigame_key };
    return api;
}

}  // namespace ui
}  // namespace stopwatch
