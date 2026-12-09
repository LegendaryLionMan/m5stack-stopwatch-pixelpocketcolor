// ---------------------------------------------------------------------------
//  ui_stage.cpp — the live pet HUD and the evolution cinematic.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#include "ui/ui_screens.h"

#include <stdio.h>
#include <string.h>

#include "assets/assets.h"
#include "game/game.h"
#include "ui/ui_icons.h"
#include "ui/ui_main.h"
#include "ui/ui_sprite.h"
#include "ui/ui_theme.h"
#include "ui/ui_widgets.h"

namespace stopwatch {
namespace ui {
namespace {

// ---------------------------------------------------------------------------
//  Layout (468 x 468 circular chord-safe geometry)
// ---------------------------------------------------------------------------

constexpr lv_coord_t kHudX = 107;
constexpr lv_coord_t kHudY = 48;
constexpr lv_coord_t kHudW = 254;
constexpr lv_coord_t kHudH = 44;

constexpr lv_coord_t kDomeSize = 202;
constexpr lv_coord_t kDomeX = (kScreenSize - kDomeSize) / 2;     // 133
constexpr lv_coord_t kDomeY = 94;
constexpr lv_coord_t kDomeCx = kScreenSize / 2;                   // 234
constexpr lv_coord_t kDomeCy = kDomeY + kDomeSize / 2;            // 195

constexpr lv_coord_t kSpriteX = (kScreenSize - kSpriteSize) / 2;  // 154
constexpr lv_coord_t kSpriteY = kDomeCy - kSpriteSize / 2;        // 115

constexpr lv_coord_t kEggX = (kScreenSize - 104) / 2;             // 182
constexpr lv_coord_t kEggY = 132;

constexpr lv_coord_t kBarY = 298;
constexpr lv_coord_t kBarW = 62;
constexpr lv_coord_t kBarH = 20;
constexpr lv_coord_t kBarX0 = 104;
constexpr lv_coord_t kBarStep = 66;

constexpr lv_coord_t kArcSize = 460;
constexpr lv_coord_t kArcX = (kScreenSize - kArcSize) / 2;        // 4
constexpr lv_coord_t kArcY = (kScreenSize - kArcSize) / 2;        // 4

// LVGL v9 arc angles: 0 deg = 3 o'clock, 90 = 6 o'clock, 180 = 9 o'clock,
// 270 = 12 o'clock clockwise.
// Left XP rim: 142 deg (bottom-left) -> 218 deg (top-left), 76 deg sweep.
// Right Care rim: 322 deg (top-right) -> 38 deg (bottom-right), filled upward
// from 38 deg toward 322 deg cleanly using modular start computation.
constexpr int32_t kXpStart = 142;
constexpr int32_t kXpEnd = 218;
constexpr int32_t kCareStart = 322;
constexpr int32_t kCareEnd = 38;
constexpr int32_t kCareSpan = 76;

struct DockButton {
    lv_coord_t x;
    lv_coord_t y;
    Icon id;
    uint32_t color;
};

constexpr lv_coord_t kDockBtnSize = 52;

// Bottom radial 52x52 dock hugging the lower circular bezel at R = 172 px
// (angles 138, 118.8, 99.6, 80.4, 61.2, 42 deg -> >= 5.4 px clear gap).
const DockButton kDock[6] = {
    {  80, 323, Icon::Feed,  kColGreen  },
    { 125, 359, Icon::Clean, kColBlue   },
    { 179, 378, Icon::Play,  kColPink   },
    { 237, 378, Icon::Heal,  kColRed    },
    { 291, 359, Icon::Sleep, kColPurple },
    { 336, 323, Icon::More,  kColOrange },
};

// ---------------------------------------------------------------------------
//  Widgets & render cache
// ---------------------------------------------------------------------------

lv_obj_t * s_content = nullptr;
lv_obj_t * s_evo = nullptr;

lv_obj_t * s_xp_arc = nullptr;
lv_obj_t * s_care_arc = nullptr;

lv_obj_t * s_name = nullptr;
lv_obj_t * s_level = nullptr;
lv_obj_t * s_stage = nullptr;
lv_obj_t * s_clock = nullptr;
lv_obj_t * s_coins = nullptr;
lv_obj_t * s_battery = nullptr;

lv_obj_t * s_sprite = nullptr;
lv_obj_t * s_egg = nullptr;
lv_obj_t * s_hatch = nullptr;
lv_obj_t * s_poop[3] = {nullptr, nullptr, nullptr};
lv_obj_t * s_sick = nullptr;
lv_obj_t * s_zzz = nullptr;

lv_obj_t * s_bars[4] = {nullptr, nullptr, nullptr, nullptr};

lv_obj_t * s_evo_sprite = nullptr;
lv_obj_t * s_evo_title = nullptr;
lv_obj_t * s_evo_sub = nullptr;

uint32_t s_evo_ms = 0;
uint32_t s_pet_hug_ms = 0;
bool s_evo_active = false;
bool s_pet_hold_fired = false;
assets::Bg s_bg = assets::Bg::Day;

struct StageRenderCache {
    uint8_t species = 0xFF;
    uint8_t stage = 0xFF;
    uint8_t level = 0xFF;
    uint32_t xp = 0xFFFFFFFFu;
    uint32_t coins = 0xFFFFFFFFu;
    uint8_t battery = 0xFF;
    uint8_t sound_on = 0xFF;
    uint8_t hatched = 0xFF;
    uint8_t hatch_progress = 0xFF;
    uint8_t poop = 0xFF;
    uint8_t sick = 0xFF;
    uint8_t asleep = 0xFF;
    uint8_t care_score = 0xFF;
    uint8_t clock_key = 0xFF;
    uint8_t clock_min = 0xFF;
    bool clock_valid = false;
    int32_t xp_frac = -1;

    void invalidate() { *this = StageRenderCache(); }
};

StageRenderCache s_cache;

// ---------------------------------------------------------------------------
//  Helpers
// ---------------------------------------------------------------------------

void update_background(bool force) {
    if (s_evo_active) return;

    const game::State & st = game::state();
    assets::Bg want = assets::Bg::Day;
    switch (static_cast<game::TimeOfDay>(st.time_of_day)) {
        case game::TimeOfDay::Sunset: want = assets::Bg::Sunset; break;
        case game::TimeOfDay::Night:  want = assets::Bg::Night; break;
        default:                      want = assets::Bg::Day; break;
    }
    if (force || want != s_bg) {
        s_bg = want;
        ui::set_background(want);
    }
}

/// A stretched pixel-art badge that can be shown or hidden cleanly.
lv_obj_t * badge(lv_obj_t * parent, Icon id, lv_coord_t x, lv_coord_t y, lv_coord_t size) {
    lv_obj_t * img = icon_image(parent, id, 0, size);
    if (img == nullptr) return nullptr;
    lv_obj_set_pos(img, x, y);
    lv_obj_set_clickable(img, false);
    return img;
}

void sync_stage_widgets(bool force) {
    if (force) s_cache.invalidate();

    const game::State & st = game::state();
    const uint8_t bat = ui::battery();
    const uint8_t clk_h = ui::clock_hour();
    const uint8_t clk_m = ui::clock_minute();
    const bool clk_v = ui::clock_valid();
    char buf[32];

    const bool species_changed = (s_cache.species != static_cast<uint8_t>(st.species));
    if (species_changed) {
        s_cache.species = static_cast<uint8_t>(st.species);
        set_label_text_if_changed(s_name, game::species_info(st.species).name);
    }

    if (s_cache.level != st.level) {
        s_cache.level = st.level;
        snprintf(buf, sizeof(buf), "LV.%u", (unsigned)st.level);
        set_label_text_if_changed(s_level, buf);
    }

    if (species_changed ||
        s_cache.stage != static_cast<uint8_t>(st.stage) ||
        s_cache.sound_on != st.sound_on ||
        s_cache.hatched != st.hatched) {
        s_cache.sound_on = st.sound_on;
        s_cache.stage = static_cast<uint8_t>(st.stage);
        if (!st.sound_on) {
            set_label_text_if_changed(s_stage, "MUTED");
            lv_obj_set_style_text_color(s_stage, lv_color_hex(kColRed), LV_PART_MAIN);
        } else if (!st.hatched) {
            set_label_text_if_changed(s_stage, "EGG");
            lv_obj_set_style_text_color(s_stage, lv_color_hex(kColGold), LV_PART_MAIN);
        } else {
            set_label_text_if_changed(s_stage, game::stage_name(st.species, st.stage));
            lv_obj_set_style_text_color(s_stage, lv_color_hex(kColTextDim), LV_PART_MAIN);
        }
    }

    if (s_cache.clock_valid != clk_v || s_cache.clock_key != clk_h || s_cache.clock_min != clk_m) {
        s_cache.clock_valid = clk_v;
        s_cache.clock_key = clk_h;
        s_cache.clock_min = clk_m;
        if (clk_v) {
            snprintf(buf, sizeof(buf), "%02u:%02u", (unsigned)(clk_h % 24u), (unsigned)(clk_m % 60u));
            set_label_text_if_changed(s_clock, buf);
            lv_obj_set_hidden(s_clock, false);
        } else {
            lv_obj_set_hidden(s_clock, true);
        }
    }

    if (s_cache.coins != st.stats.coins) {
        s_cache.coins = st.stats.coins;
        snprintf(buf, sizeof(buf), "%luC", (unsigned long)st.stats.coins);
        set_label_text_if_changed(s_coins, buf);
    }

    if (s_cache.battery != bat) {
        s_cache.battery = bat;
        lv_bar_set_value(s_battery, bat, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(s_battery,
                                  lv_color_hex(bat > 30 ? kColGreen : kColRed),
                                  LV_PART_INDICATOR);
    }

    const uint32_t need = game::xp_to_next(st.level);
    int32_t xp_frac = (need > 0u) ? (int32_t)((st.xp * 100u) / need) : 100;
    if (xp_frac > 100) xp_frac = 100;
    if (s_cache.xp_frac != xp_frac) {
        s_cache.xp_frac = xp_frac;
        lv_arc_set_angles(s_xp_arc, kXpStart, kXpStart + ((kXpEnd - kXpStart) * xp_frac) / 100);
    }

    if (s_cache.care_score != st.stats.care_score) {
        s_cache.care_score = st.stats.care_score;
        int32_t care = st.stats.care_score;
        if (care > 100) care = 100;
        const int32_t sweep = (kCareSpan * care) / 100;
        const int32_t start = (kCareEnd + 360 - sweep) % 360;
        lv_arc_set_angles(s_care_arc, start, kCareEnd);
        lv_obj_set_style_arc_color(s_care_arc, lv_color_hex(care_color(st.stats.care_score)),
                                    LV_PART_INDICATOR);
    }

    stat_bar_set(s_bars[0], st.stats.hunger);
    stat_bar_set(s_bars[1], st.stats.happiness);
    stat_bar_set(s_bars[2], st.stats.energy);
    stat_bar_set(s_bars[3], st.stats.hygiene);

    if (s_cache.hatched != st.hatched || s_cache.hatch_progress != st.hatch_progress) {
        s_cache.hatched = st.hatched;
        s_cache.hatch_progress = st.hatch_progress;
        if (st.hatched) {
            lv_obj_set_hidden(s_egg, true);
            lv_obj_set_hidden(s_hatch, true);
            lv_obj_set_hidden(s_sprite, false);
        } else {
            lv_obj_set_hidden(s_egg, false);
            lv_obj_set_hidden(s_hatch, false);
            lv_obj_set_hidden(s_sprite, true);
            progress_bar_set(s_hatch, st.hatch_progress);
        }
    }

    if (s_cache.poop != st.stats.poop) {
        s_cache.poop = st.stats.poop;
        for (int i = 0; i < 3; ++i) {
            if (s_poop[i] == nullptr) continue;
            lv_obj_set_hidden(s_poop[i], i >= st.stats.poop);
        }
    }

    if (s_cache.sick != st.stats.sick || s_cache.asleep != st.asleep) {
        s_cache.sick = st.stats.sick;
        s_cache.asleep = st.asleep;
        if (st.stats.sick) {
            lv_obj_set_hidden(s_sick, false);
            lv_obj_set_hidden(s_zzz, true);
        } else if (st.asleep) {
            lv_obj_set_hidden(s_sick, true);
            lv_obj_set_hidden(s_zzz, false);
        } else {
            lv_obj_set_hidden(s_sick, true);
            lv_obj_set_hidden(s_zzz, true);
        }
    }
}

// ---------------------------------------------------------------------------
//  Callbacks
// ---------------------------------------------------------------------------

void on_dock_clicked(lv_event_t * e) {
    const int index = (int)(intptr_t)lv_event_get_user_data(e);
    switch (index) {
        case 0:
            ui::show(Screen::Feed);
            break;

        case 1:
            if (game::apply(game::Action::Clean, 0)) {
                toast("SPLASH!", kColBlue);
                particle_spawn(Icon::Sparkle, kColBlue);
            } else {
                toast("ALREADY CLEAN", kColTextDim);
            }
            break;

        case 2:
            ui::show(Screen::Play);
            break;

        case 3:
            if (game::apply(game::Action::Heal, 0)) {
                toast("ALL BETTER!", kColGreen);
                particle_spawn(Icon::Sparkle, kColGreen);
            } else {
                toast("NOT SICK", kColTextDim);
            }
            break;

        case 4:
            if (game::apply(game::Action::SleepToggle, 0)) {
                if (game::state().asleep) {
                    toast("GOOD NIGHT", kColPurple);
                } else {
                    toast("LIGHTS ON", kColGold);
                }
            } else {
                toast("HATCH EGG FIRST", kColTextDim);
            }
            break;

        case 5:
            ui::show(Screen::More);
            break;

        default:
            break;
    }
}

void on_pet_tapped(lv_event_t * e) {
    LV_UNUSED(e);
    if (s_pet_hold_fired) {
        s_pet_hold_fired = false;
        return;
    }

    const game::State & st = game::state();

    if (!st.hatched) {
        game::apply(game::Action::HatchTap, 0);
        if (!game::state().hatched) toast("TAP TO HATCH!", kColGold);
        return;
    }

    if (game::apply(game::Action::Pet, 0)) {
        particle_spawn(Icon::Heart, kColPink);
    }
}

void hug_pet() {
    if (!game::state().hatched) return;

    s_pet_hug_ms = 480;
    lv_obj_set_style_transform_zoom(s_sprite, 312, LV_PART_MAIN);
    particle_spawn(Icon::Heart, kColPink);
    toast("BIG HUG!", kColPink);
}

void on_pet_pressed(lv_event_t * e) {
    LV_UNUSED(e);
    s_pet_hold_fired = false;
}

void on_pet_held(lv_event_t * e) {
    LV_UNUSED(e);
    hug_pet();
    s_pet_hold_fired = true;
}

void on_level_long_press(lv_event_t * e) {
    LV_UNUSED(e);
    toast("TEST MODE", kColOrange);
    ui::show(Screen::Debug);
}

void on_evo_tapped(lv_event_t * e) {
    LV_UNUSED(e);
    if (s_evo_active) {
        s_evo_active = false;
        ui::show(Screen::Stage);
    }
}

// ---------------------------------------------------------------------------
//  Screen API
// ---------------------------------------------------------------------------

void stage_create(lv_obj_t * parent) {
    s_content = layer(parent);

    // --- outer rim arcs ---------------------------------------------------
    s_xp_arc = lv_arc_create(s_content);
    lv_obj_set_size(s_xp_arc, kArcSize, kArcSize);
    lv_obj_set_pos(s_xp_arc, kArcX, kArcY);
    lv_obj_set_style_bg_opa(s_xp_arc, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(s_xp_arc, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(s_xp_arc, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(s_xp_arc, 0, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_xp_arc, kRimWidth, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_xp_arc, kRimWidth, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_xp_arc, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_xp_arc, lv_color_hex(kColCyan), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(s_xp_arc, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(s_xp_arc, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_opa(s_xp_arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_clickable(s_xp_arc, false);
    lv_arc_set_bg_angles(s_xp_arc, kXpStart, kXpEnd);
    lv_arc_set_angles(s_xp_arc, kXpStart, kXpStart);

    s_care_arc = lv_arc_create(s_content);
    lv_obj_set_size(s_care_arc, kArcSize, kArcSize);
    lv_obj_set_pos(s_care_arc, kArcX, kArcY);
    lv_obj_set_style_bg_opa(s_care_arc, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(s_care_arc, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(s_care_arc, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(s_care_arc, 0, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_care_arc, kRimWidth, LV_PART_MAIN);
    lv_obj_set_style_arc_width(s_care_arc, kRimWidth, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(s_care_arc, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_arc_color(s_care_arc, lv_color_hex(kColGreen), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(s_care_arc, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_arc_opa(s_care_arc, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_opa(s_care_arc, LV_OPA_TRANSP, LV_PART_KNOB);
    lv_obj_set_clickable(s_care_arc, false);
    lv_arc_set_bg_angles(s_care_arc, kCareStart, kCareEnd);
    lv_arc_set_angles(s_care_arc, kCareEnd, kCareEnd);

    // --- pill HUD (chord-safe inside round bezel) -------------------------
    lv_obj_t * hud = card(s_content, kHudX, kHudY, kHudW, kHudH, kColBgSoft, 23);
    lv_obj_set_style_border_color(hud, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_border_width(hud, 1, LV_PART_MAIN);

    s_name = make_label(hud, "", font_sub(), kColText);
    lv_obj_set_pos(s_name, 16, 4);

    s_level = make_label(hud, "LV.1", font_sub(), kColGold);
    lv_obj_set_width(s_level, 72);
    lv_obj_set_style_text_align(s_level, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_pos(s_level, kHudW - 16 - 72, 4);

    s_stage = make_label(hud, "", font_micro(), kColTextDim);
    lv_obj_set_pos(s_stage, 16, 26);

    s_clock = make_label(hud, "", font_micro(), kColCyan);
    lv_obj_set_width(s_clock, 42);
    lv_obj_set_style_text_align(s_clock, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_pos(s_clock, kHudW - 16 - 24 - 6 - 50 - 44, 26);
    lv_obj_set_hidden(s_clock, true);

    s_coins = make_label(hud, "0C", font_micro(), kColGold);
    lv_obj_set_width(s_coins, 50);
    lv_obj_set_style_text_align(s_coins, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_pos(s_coins, kHudW - 16 - 24 - 6 - 50, 26);

    s_battery = lv_bar_create(hud);
    lv_obj_set_size(s_battery, 24, 8);
    lv_obj_set_pos(s_battery, kHudW - 16 - 24, 29);
    lv_bar_set_range(s_battery, 0, 100);
    lv_bar_set_value(s_battery, 100, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(s_battery, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_battery, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(s_battery, 4, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_battery, lv_color_hex(kColGreen), LV_PART_INDICATOR);
    lv_obj_set_style_radius(s_battery, 4, LV_PART_INDICATOR);

    // The hidden test mode is opened by holding the level badge.
    lv_obj_set_clickable(s_level, true);
    lv_obj_add_event_cb(s_level, on_level_long_press, LV_EVENT_LONG_PRESSED, nullptr);

    // --- circular pet habitat dome ----------------------------------------
    lv_obj_t * pet_dome = card(s_content, kDomeX, kDomeY, kDomeSize, kDomeSize,
                               kColBg, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(pet_dome, 130, LV_PART_MAIN);
    lv_obj_set_style_border_color(pet_dome, lv_color_hex(kColCyan), LV_PART_MAIN);
    lv_obj_set_style_border_opa(pet_dome, LV_OPA_40, LV_PART_MAIN);
    lv_obj_set_style_border_width(pet_dome, 2, LV_PART_MAIN);
    lv_obj_set_clickable(pet_dome, false);

    s_sprite = sprite_create(s_content);
    lv_obj_set_pos(s_sprite, kSpriteX, kSpriteY);
    lv_obj_set_style_transform_pivot_x(s_sprite, kSpriteSize / 2, LV_PART_MAIN);
    lv_obj_set_style_transform_pivot_y(s_sprite, kSpriteSize / 2, LV_PART_MAIN);
    lv_obj_set_clickable(s_sprite, true);
    lv_obj_add_event_cb(s_sprite, on_pet_pressed, LV_EVENT_PRESSED, nullptr);
    lv_obj_add_event_cb(s_sprite, on_pet_tapped, LV_EVENT_CLICKED, nullptr);
    lv_obj_add_event_cb(s_sprite, on_pet_held, LV_EVENT_LONG_PRESSED, nullptr);

    // --- egg --------------------------------------------------------------
    s_egg = lv_obj_create(s_content);
    lv_obj_remove_style_all(s_egg);
    lv_obj_set_size(s_egg, 104, 124);
    lv_obj_set_pos(s_egg, kEggX, kEggY);
    lv_obj_set_style_bg_color(s_egg, lv_color_hex(0xF2E9BC), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_egg, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(s_egg, 52, LV_PART_MAIN);
    lv_obj_set_style_border_width(s_egg, 3, LV_PART_MAIN);
    lv_obj_set_style_border_color(s_egg, lv_color_hex(0xD4B483), LV_PART_MAIN);
    lv_obj_set_style_pad_all(s_egg, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(s_egg, false);
    lv_obj_set_clickable(s_egg, true);
    lv_obj_add_event_cb(s_egg, on_pet_tapped, LV_EVENT_CLICKED, nullptr);
    lv_obj_set_hidden(s_egg, true);

    lv_obj_t * egg_icon = icon_image(s_egg, Icon::Egg, 0, 48);
    if (egg_icon != nullptr) {
        lv_obj_set_clickable(egg_icon, false);
        lv_obj_center(egg_icon);
    }

    s_hatch = progress_bar(s_content, 154, 258, 160, 10, kColGold);
    lv_obj_set_hidden(s_hatch, true);

    // --- floor decorations inside the dome --------------------------------
    const lv_coord_t poop_x[3] = { 174, 222, 270 };
    const lv_coord_t poop_y[3] = { 260, 266, 260 };
    for (int i = 0; i < 3; ++i) {
        s_poop[i] = badge(s_content, Icon::Poop, poop_x[i], poop_y[i], 24);
        if (s_poop[i] != nullptr) lv_obj_set_hidden(s_poop[i], true);
    }

    s_sick = badge(s_content, Icon::Skull, 296, 114, 28);
    if (s_sick != nullptr) lv_obj_set_hidden(s_sick, true);

    s_zzz = badge(s_content, Icon::Zzz, 296, 114, 28);
    if (s_zzz != nullptr) lv_obj_set_hidden(s_zzz, true);

    // --- stat bars --------------------------------------------------------
    const Icon bar_icons[4] = { Icon::Feed, Icon::Heart, Icon::Energy, Icon::Clean };
    for (int i = 0; i < 4; ++i) {
        s_bars[i] = stat_bar(s_content, bar_icons[i], kBarX0 + i * kBarStep, kBarY,
                             kBarW, kBarH, kColGreen);
    }

    // --- radial 52x52 dock ------------------------------------------------
    for (int i = 0; i < 6; ++i) {
        icon_button(s_content, kDock[i].id, kDock[i].x, kDock[i].y, kDockBtnSize,
                    kDock[i].color, on_dock_clicked, (void *)(intptr_t)i);
    }

    // --- evolution cinematic ----------------------------------------------
    s_evo = layer(parent);
    lv_obj_set_clickable(s_evo, true);
    lv_obj_add_event_cb(s_evo, on_evo_tapped, LV_EVENT_CLICKED, nullptr);
    lv_obj_set_hidden(s_evo, true);

    lv_obj_t * evo_top = card(s_evo, 94, 58, 280, 48, kColBg, 24);
    lv_obj_set_style_bg_opa(evo_top, 225, LV_PART_MAIN);
    lv_obj_set_style_border_color(evo_top, lv_color_hex(kColGold), LV_PART_MAIN);
    lv_obj_set_style_border_width(evo_top, 2, LV_PART_MAIN);

    s_evo_title = make_label(evo_top, "EVOLVED!", font_display(), kColGold);
    lv_obj_set_width(s_evo_title, 264);
    lv_obj_set_style_text_align(s_evo_title, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_center(s_evo_title);

    lv_obj_t * evo_halo = card(s_evo, (kScreenSize - 214) / 2, 118, 214, 214,
                               kColBg, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(evo_halo, 185, LV_PART_MAIN);
    lv_obj_set_style_border_color(evo_halo, lv_color_hex(kColGold), LV_PART_MAIN);
    lv_obj_set_style_border_width(evo_halo, 2, LV_PART_MAIN);
    lv_obj_set_clickable(evo_halo, false);

    s_evo_sprite = sprite_create(s_evo);
    lv_obj_set_pos(s_evo_sprite, kSpriteX, 145);

    lv_obj_t * evo_bot = card(s_evo, 94, 338, 280, 42, kColBg, 21);
    lv_obj_set_style_bg_opa(evo_bot, 225, LV_PART_MAIN);
    lv_obj_set_style_border_color(evo_bot, lv_color_hex(kColGold), LV_PART_MAIN);
    lv_obj_set_style_border_width(evo_bot, 1, LV_PART_MAIN);

    s_evo_sub = make_label(evo_bot, "", font_small(), kColText);
    lv_obj_set_width(s_evo_sub, 264);
    lv_obj_set_style_text_align(s_evo_sub, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_center(s_evo_sub);
}

void stage_enter(Screen screen) {
    if (screen == Screen::Evolution) {
        const game::State & st = game::state();
        lv_obj_set_hidden(s_content, true);
        lv_obj_set_hidden(s_evo, false);
        s_evo_active = true;
        s_evo_ms = 2800;
        set_label_text_if_changed(s_evo_title, (st.level >= 100) ? "LEGEND!" : "EVOLVED!");
        set_label_text_if_changed(s_evo_sub, game::stage_name(st.species, st.stage));
        s_bg = assets::Bg::Evolve;
        ui::set_background(assets::Bg::Evolve);
        ui::sprite_refresh();
        toast_set_anchor(344);
    } else {
        lv_obj_set_hidden(s_content, false);
        lv_obj_set_hidden(s_evo, true);
        s_evo_active = false;
        s_pet_hug_ms = 0;
        lv_obj_set_style_transform_zoom(s_sprite, 256, LV_PART_MAIN);
        update_background(true);
        ui::sprite_refresh();
        sync_stage_widgets(true);
        toast_set_anchor(95);
    }
}

void stage_tick(uint32_t dt_ms) {
    if (s_pet_hug_ms > 0) {
        s_pet_hug_ms = (s_pet_hug_ms > dt_ms) ? (s_pet_hug_ms - dt_ms) : 0;
        if (s_pet_hug_ms == 0) {
            lv_obj_set_style_transform_zoom(s_sprite, 256, LV_PART_MAIN);
        }
    }

    if (game::sprite_tick(dt_ms)) ui::sprite_refresh();

    if (s_evo_active) {
        s_evo_ms = (s_evo_ms > dt_ms) ? (s_evo_ms - dt_ms) : 0;
        const bool bright = ((s_evo_ms / 110u) & 1u) != 0u;
        lv_obj_set_style_opa(s_evo_sprite, bright ? LV_OPA_COVER : LV_OPA_40, LV_PART_MAIN);
        if (s_evo_ms == 0u) {
            s_evo_active = false;
            ui::show(Screen::Stage);
        }
        return;
    }

    update_background(false);
    sync_stage_widgets(false);
}

bool stage_key(Key key, uint32_t param) {
    LV_UNUSED(param);
    if (s_evo_active) {
        if (key == Key::B || key == Key::ALong || key == Key::Back) {
            s_evo_active = false;
            ui::show(Screen::Stage);
            return true;
        }
        return false;
    }

    switch (key) {
        case Key::A:
            ui::show(Screen::More);
            return true;

        case Key::B:
            if (!game::state().hatched) {
                game::apply(game::Action::HatchTap, 0);
                if (!game::state().hatched) toast("TAP TO HATCH!", kColGold);
            } else if (game::apply(game::Action::FeedFavorite, 0)) {
                toast("YUMMY!", kColGold);
                particle_spawn(Icon::Heart, kColPink);
            } else {
                toast("NOT ENOUGH COINS", kColRed);
            }
            return true;

        case Key::ALong:
        case Key::Back:
            ui::show(Screen::Stage);
            return true;

        case Key::Shake:
            if (game::apply(game::Action::Clean, 0)) {
                toast("SPLASH!", kColBlue);
                particle_spawn(Icon::Sparkle, kColBlue);
            }
            return true;

        case Key::PetHug:
            hug_pet();
            return true;

        default:
            return false;
    }
}

}  // namespace

const ScreenApi & stage_api(void) {
    static const ScreenApi api = { stage_create, stage_enter, stage_tick, stage_key };
    return api;
}

}  // namespace ui
}  // namespace stopwatch
