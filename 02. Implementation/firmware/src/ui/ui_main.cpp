// ---------------------------------------------------------------------------
//  ui_main.cpp — the PIXELPOCKET COLOR screen manager.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#include "ui/ui_main.h"

#include <stdio.h>
#include <string.h>

#include "game/game.h"
#include "ui/ui_background.h"
#include "ui/ui_theme.h"
#include "ui/ui_widgets.h"

namespace stopwatch {
namespace ui {
namespace {

lv_obj_t * s_root = nullptr;
lv_obj_t * s_screens = nullptr;
lv_obj_t * s_overlay = nullptr;
lv_obj_t * s_aod = nullptr;
lv_obj_t * s_aod_time = nullptr;
lv_obj_t * s_aod_meta = nullptr;

uint8_t s_battery = 100;
uint8_t s_clock_hour = 12;
uint8_t s_clock_minute = 0;
bool s_clock_valid = false;
bool s_aod_active = false;
uint32_t s_aod_enter_cnt = 0;
uint32_t s_aod_exit_cnt = 0;
WakeCallback s_wake_cb = nullptr;

// --- Module slots ---------------------------------------------------------
//
//  Every screen module owns one container.  ui_main decides which container
//  is visible, the module decides which of its own sub-screens is shown.

constexpr int kModuleCount = 4;

struct ModuleSlot {
    const ScreenApi * api = nullptr;
    lv_obj_t * container = nullptr;
    bool built = false;
};

ModuleSlot s_modules[kModuleCount];

Screen s_current = Screen::Title;
bool s_ready = false;

int module_index(Screen screen) {
    switch (screen) {
        case Screen::Title:
            return 0;
        case Screen::Stage:
        case Screen::Evolution:
            return 1;
        case Screen::MiniGame:
            return 3;
        default:
            return 2;
    }
}

const ScreenApi * api_for(Screen screen) {
    switch (screen) {
        case Screen::Title:
            return &title_api();
        case Screen::Stage:
        case Screen::Evolution:
            return &stage_api();
        case Screen::MiniGame:
            return &minigame_api();
        default:
            return &menus_api();
    }
}

/// A transparent, non interactive container that covers the whole panel.
lv_obj_t * make_container(lv_obj_t * parent) {
    lv_obj_t * obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, kScreenSize, kScreenSize);
    lv_obj_set_pos(obj, 0, 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_pad_all(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
    return obj;
}

void update_aod_contents() {
    if (s_aod == nullptr || !s_aod_active) return;

    char buf[32];
    if (s_clock_valid) {
        snprintf(buf, sizeof(buf), "%02u:%02u",
                 (unsigned)(s_clock_hour % 24u), (unsigned)(s_clock_minute % 60u));
    } else {
        snprintf(buf, sizeof(buf), "PIXELPOCKET");
    }
    set_label_text_if_changed(s_aod_time, buf);

    const game::State & st = game::state();
    if (st.hatched) {
        snprintf(buf, sizeof(buf), "%s  LV.%u  %s",
                 game::species_info(st.species).name,
                 (unsigned)st.level,
                 st.asleep ? "ZZZ" : "IDLE");
    } else {
        snprintf(buf, sizeof(buf), "EGG  %u%%  TAP TO WAKE", (unsigned)st.hatch_progress);
    }
    set_label_text_if_changed(s_aod_meta, buf);

    // Subtle burn-in pixel shift driven by current minute.
    const int slot = (s_clock_valid ? (int)(s_clock_minute % 5u) : 2) - 2;
    const lv_coord_t dx = static_cast<lv_coord_t>(slot * 3);
    const lv_coord_t dy = static_cast<lv_coord_t>(((slot + 1) % 3 - 1) * 3);
    lv_obj_align(s_aod_time, LV_ALIGN_CENTER, dx, -18 + dy);
    lv_obj_align(s_aod_meta, LV_ALIGN_CENTER, dx, 24 + dy);
}

void on_aod_tapped(lv_event_t * e) {
    LV_UNUSED(e);
    set_aod(false, s_clock_hour, s_clock_minute, s_clock_valid);
    if (s_wake_cb != nullptr) {
        s_wake_cb();
    }
}

}  // namespace

// ---------------------------------------------------------------------------
void create(lv_obj_t * parent) {
    if (parent == nullptr) return;
    s_root = parent;

    lv_obj_set_style_bg_color(parent, lv_color_hex(kColBg), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(parent, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_pad_all(parent, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(parent, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(parent, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(parent, false);

#ifdef STOPWATCH_NATIVE_PREVIEW
    // On the square desktop window / PNG captures, clip to the bezel circle.
    // On hardware the CO5300 glass is physically round; avoiding root
    // clip_corner skips creating full-screen ARGB8888 offscreen layers.
    lv_obj_set_style_radius(parent, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_clip_corner(parent, true, LV_PART_MAIN);
#endif

    // The background sits at the very bottom of the z-order.
    background_create(parent);

    s_screens = make_container(parent);

    const ScreenApi * apis[kModuleCount] = {
        &title_api(), &stage_api(), &menus_api(), &minigame_api()
    };
    for (int i = 0; i < kModuleCount; ++i) {
        s_modules[i].api = apis[i];
        s_modules[i].container = make_container(s_screens);
        lv_obj_set_hidden(s_modules[i].container, true);
    }

    s_overlay = make_container(parent);
    widgets_init(s_overlay);

    // Pure black OLED Always-On Display layer (top of z-order when active).
    s_aod = lv_obj_create(parent);
    lv_obj_remove_style_all(s_aod);
    lv_obj_set_size(s_aod, kScreenSize, kScreenSize);
    lv_obj_set_pos(s_aod, 0, 0);
    lv_obj_set_style_bg_color(s_aod, lv_color_black(), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_aod, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_scrollable(s_aod, false);
    lv_obj_set_clickable(s_aod, true);
    lv_obj_add_event_cb(s_aod, on_aod_tapped, LV_EVENT_CLICKED, nullptr);
    lv_obj_set_hidden(s_aod, true);

    s_aod_time = make_label(s_aod, "12:00", font_huge(), 0x5B6E8C);
    lv_obj_set_width(s_aod_time, 320);
    lv_obj_set_style_text_align(s_aod_time, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align(s_aod_time, LV_ALIGN_CENTER, 0, -18);

    s_aod_meta = make_label(s_aod, "PIXELPOCKET COLOUR", font_sub(), 0x3D4C63);
    lv_obj_set_width(s_aod_meta, 300);
    lv_obj_set_style_text_align(s_aod_meta, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align(s_aod_meta, LV_ALIGN_CENTER, 0, 24);

    s_ready = true;

    // set_aod() before create() only records the request: apply it now so
    // is_aod() and the visible layer (and its counters) agree.
    if (s_aod_active) {
        s_aod_active = false;
        set_aod(true, s_clock_hour, s_clock_minute, s_clock_valid);
    }
}

// ---------------------------------------------------------------------------
void show(Screen screen) {
    if (!s_ready) return;

    // Leaving the mini-game screen ends the game.  Otherwise a navigation
    // (e.g. a Web Serial "screen:" command) leaves the engine locked in a
    // Timing / Memory game that never ends: care actions are refused and
    // the watch never dims or sleeps.
    if (s_current == Screen::MiniGame && screen != Screen::MiniGame &&
        game::in_minigame()) {
        game::minigame_stop();
    }

    const int index = module_index(screen);
    ModuleSlot & slot = s_modules[index];

    if (!slot.built) {
        slot.api->create(slot.container);
        slot.built = true;
    }

    // Effects belong to the screen that started them.
    if (screen != s_current) particles_clear();

    for (int i = 0; i < kModuleCount; ++i) {
        if (i == index) continue;
        lv_obj_set_hidden(s_modules[i].container, true);
    }
    lv_obj_set_hidden(slot.container, false);

    slot.api->enter(screen);
    s_current = screen;
}

// ---------------------------------------------------------------------------
Screen current(void) { return s_current; }

// ---------------------------------------------------------------------------
void tick(uint32_t dt_ms) {
    if (!s_ready) return;

    widgets_tick(dt_ms);

    const int index = module_index(s_current);
    ModuleSlot & slot = s_modules[index];
    if (slot.built && slot.api->tick != nullptr) slot.api->tick(dt_ms);
}

// ---------------------------------------------------------------------------
void on_event(const game::Event & ev) {
    const bool on_stage = (s_current == Screen::Stage);
    switch (ev.kind) {
        case game::EventKind::VoiceHatch:
            toast("HATCHED!", kColGold);
            if (on_stage) stage_fx(StageFx::Hatch);
            break;

        case game::EventKind::VoiceLevelUp:
        {
            char msg[24];
            snprintf(msg, sizeof(msg), "LEVEL %u!", static_cast<unsigned>(game::state().level));
            toast(msg, kColGold);
        }
            if (on_stage) stage_fx(StageFx::LevelUp);
            break;

        case game::EventKind::VoiceEvolve:
        case game::EventKind::VoiceLegend:
            show(Screen::Evolution);
            break;

        case game::EventKind::VoiceHappy:
            if (on_stage) stage_fx(StageFx::Happy);
            break;

        case game::EventKind::VoiceSick:
            toast("I FEEL SICK!", kColRed);
            break;

        case game::EventKind::VoiceAlert:
            toast("PLAY WITH ME!", kColOrange);
            break;

        case game::EventKind::ToneCoin:
            if (s_current == Screen::MiniGame) minigame_fx(true);
            break;

        case game::EventKind::ToneFail:
            if (s_current == Screen::MiniGame) minigame_fx(false);
            break;

        default:
            break;
    }
}

// ---------------------------------------------------------------------------
void on_key(Key key, uint32_t param) {
    if (!s_ready) return;

    switch (key) {
        case Key::Debug:
            show(Screen::Debug);
            return;

        case Key::Day:
            game::apply(game::Action::DebugTimeOfDay, 0);
            set_background(assets::Bg::Day);
            return;

        case Key::Sunset:
            game::apply(game::Action::DebugTimeOfDay, 1);
            set_background(assets::Bg::Sunset);
            return;

        case Key::Night:
            game::apply(game::Action::DebugTimeOfDay, 2);
            set_background(assets::Bg::Night);
            return;

        case Key::Steps:
            game::add_steps(100);
            return;

        default:
            break;
    }

    const int index = module_index(s_current);
    ModuleSlot & slot = s_modules[index];
    if (slot.built && slot.api->key != nullptr) slot.api->key(key, param);
}

// ---------------------------------------------------------------------------
void set_background(assets::Bg which) {
    background_set(which);
}

// ---------------------------------------------------------------------------
void set_battery(uint8_t percent) {
    s_battery = percent > 100u ? 100u : percent;
}

// ---------------------------------------------------------------------------
uint8_t battery(void) { return s_battery; }

void notify_save_recovery(bool backup_restored) {
    if (backup_restored) {
        toast("BACKUP SAVE RESTORED", kColGold);
    } else {
        toast("SAVE DAMAGED - START NEW PET", kColRed);
    }
}

void set_clock(uint8_t hour, uint8_t minute, bool valid) {
    s_clock_hour = hour;
    s_clock_minute = minute;
    s_clock_valid = valid;
    if (s_aod_active) {
        update_aod_contents();
    }
}

uint8_t clock_hour(void) { return s_clock_hour; }
uint8_t clock_minute(void) { return s_clock_minute; }
bool clock_valid(void) { return s_clock_valid; }

void set_aod(bool active, uint8_t hour, uint8_t minute, bool time_valid) {
    s_clock_hour = hour;
    s_clock_minute = minute;
    s_clock_valid = time_valid;
    if (!s_ready || s_aod == nullptr) {
        s_aod_active = active;
        return;
    }
    const bool changed = (s_aod_active != active);
    s_aod_active = active;
    if (active) {
        if (changed) ++s_aod_enter_cnt;
        update_aod_contents();
        lv_obj_set_hidden(s_aod, false);
        if (changed) {
            lv_obj_move_to_index(s_aod, -1);
            lv_obj_invalidate(s_aod);
        }
    } else {
        if (changed) ++s_aod_exit_cnt;
        lv_obj_set_hidden(s_aod, true);
    }
}

bool is_aod(void) { return s_aod_active; }

void aod_debug(bool * out_active, bool * out_hidden,
               uint32_t * out_enter_cnt, uint32_t * out_exit_cnt) {
    if (out_active != nullptr) *out_active = s_aod_active;
    if (out_hidden != nullptr) *out_hidden = (s_aod == nullptr) || lv_obj_is_hidden(s_aod);
    if (out_enter_cnt != nullptr) *out_enter_cnt = s_aod_enter_cnt;
    if (out_exit_cnt != nullptr) *out_exit_cnt = s_aod_exit_cnt;
}

void set_wake_callback(WakeCallback cb) { s_wake_cb = cb; }

}  // namespace ui
}  // namespace stopwatch
