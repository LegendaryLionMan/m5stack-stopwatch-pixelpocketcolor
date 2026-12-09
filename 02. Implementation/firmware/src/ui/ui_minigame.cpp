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

    // During the pause between rounds the engine ignores the strike; only
    // report a result when the strike was actually scored.
    const uint32_t score_before = mg.score;
    const uint8_t round_before = mg.round;
    game::minigame_input(game::Action::MiniTimingHit, 0);
    const bool scored = mg.score != score_before;
    const bool counted = scored || mg.round != round_before || !mg.active;
    if (counted) toast(scored ? "PERFECT!" : "MISS", scored ? kColGold : kColRed);
}

void on_pad_clicked(lv_event_t * e) {
    const intptr_t pad = (intptr_t)lv_event_get_user_data(e);
    s_selected_pad = static_cast<int>(pad & 0x03);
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

    s_berry_field = card(s_berry, kFieldX, kFieldY, kFieldW, kFieldH, kColBgSoft, 34);
    lv_obj_set_style_clip_corner(s_berry_field, true, LV_PART_MAIN);
    lv_obj_set_style_border_color(s_berry_field, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_border_width(s_berry_field, 2, LV_PART_MAIN);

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
    s_berry_item = icon_image(s_berry_field, Icon::Sparkle, 0, 36);
    if (s_berry_item != nullptr) {
        lv_obj_set_clickable(s_berry_item, false);
    }

    s_berry_pet = icon_image(s_berry_field, Icon::Star, 0, kFieldIconSize);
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

    s_result_title = make_label(s_result, "TIME UP!", font_large(), kColGold);
    lv_obj_set_width(s_result_title, 260);
    lv_obj_set_style_text_align(s_result_title, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align(s_result_title, LV_ALIGN_TOP_MID, 0, 22);

    s_result_body = make_label(s_result, "", font_small(), kColText);
    lv_obj_set_width(s_result_body, 260);
    lv_obj_set_style_text_align(s_result_body, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align(s_result_body, LV_ALIGN_TOP_MID, 0, 64);

    text_button(s_result, "OK", (290 - 148) / 2, 118, 148, 46, kColGreen, kColTextDark,
                on_result_ok, nullptr);
}

void minigame_enter(Screen screen) {
    LV_UNUSED(screen);

    const game::MiniGameState & mg = game::minigame_state();

    hide_all_games();
    show_result(false);
    s_result_shown = false;
    s_selected_pad = 0;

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

void minigame_tick(uint32_t dt_ms) {
    LV_UNUSED(dt_ms);

    const game::MiniGameState & mg = game::minigame_state();
    char buf[48];

    update_header();

    // --- Berry Catch (local coordinates inside s_berry_field) -------------
    if (mg.kind == game::MiniGameKind::BerryCatch) {
        const lv_coord_t span_x = kFieldW - kFieldPadX * 2 - kFieldIconSize;
        const lv_coord_t span_y = kFieldH - 54;

        if (s_berry_item != nullptr) {
            lv_obj_set_pos(s_berry_item,
                           kFieldPadX + (mg.item_x * span_x) / 100,
                           8 + (mg.item_y * span_y) / 100);
            const lv_image_dsc_t * dsc = icon((mg.item_kind == 0) ? Icon::Sparkle : Icon::Skull);
            if (dsc != nullptr && lv_image_get_src(s_berry_item) != dsc) {
                lv_image_set_src(s_berry_item, dsc);
            }
        }

        if (s_berry_pet != nullptr) {
            lv_obj_set_pos(s_berry_pet,
                           kFieldPadX + (mg.pet_x * span_x) / 100,
                           kFieldH - kFieldIconSize - 6);
        }

        const uint32_t percent = (mg.time_left_ms * 100u) / kBerryDurationMs;
        progress_bar_set(s_berry_time, static_cast<uint8_t>(percent > 100u ? 100u : percent));
    }

    // --- Pixel Timing Strike (0 deg = 3 o'clock clockwise, matching LVGL) -
    if (mg.kind == game::MiniGameKind::TimingStrike) {
        lv_arc_set_angles(s_timing_arc, mg.sweet_start, mg.sweet_end);

        const float rad = (float)mg.cursor_deg * 3.14159265f / 180.0f;
        const float px = (float)kRingCx + (float)kRingRadius * cosf(rad);
        const float py = (float)kRingCy + (float)kRingRadius * sinf(rad);
        lv_obj_set_pos(s_timing_cursor, (lv_coord_t)px - 12, (lv_coord_t)py - 12);

        snprintf(buf, sizeof(buf), "ROUND %u", (unsigned)mg.round);
        set_label_text_if_changed(s_timing_combo, buf);
    }

    // --- Retro Memory ------------------------------------------------------
    if (mg.kind == game::MiniGameKind::RetroMemory) {
        for (int i = 0; i < 4; ++i) {
            if (s_mem_pads[i] == nullptr) continue;
            const bool lit = (mg.lit_pad == i);
            lv_obj_set_style_bg_color(s_mem_pads[i],
                                      lv_color_hex(lit ? kMemColors[i] : kColCard), LV_PART_MAIN);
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
        snprintf(buf, sizeof(buf), "XP +%lu   COINS +%lu",
                 (unsigned long)mg.xp, (unsigned long)mg.coins);
        set_label_text_if_changed(s_result_body, buf);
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

const ScreenApi & minigame_api(void) {
    static const ScreenApi api = { minigame_create, minigame_enter, minigame_tick, minigame_key };
    return api;
}

}  // namespace ui
}  // namespace stopwatch
