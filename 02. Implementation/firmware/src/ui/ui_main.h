// ---------------------------------------------------------------------------
//  ui_main.h — the PIXELPOCKET COLOR screen manager.
//
//  It owns the widget tree of the LVGL screen, switches between the screens
//  declared in ui_screens.h and bridges the game engine to the UI.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#pragma once

#include "lvgl.h"

#include "assets/assets.h"
#include "game/game.h"
#include "ui/ui_screens.h"

namespace stopwatch {
namespace ui {

/// Build the whole UI on `parent` (the LVGL screen object).
void create(lv_obj_t * parent);

/// Show a screen.  The screen is built the first time it is needed.
void show(Screen screen);

/// The screen that is currently visible.
Screen current(void);

/// Advance the visible screen.  Call once per animation frame.
void tick(uint32_t dt_ms);

/// React to an event the game engine pushed (level up, evolution, ...).
void on_event(const game::Event & ev);

/// Deliver a hardware button / key press to the visible screen.
void on_key(Key key, uint32_t param);

/// Switch the full screen background (day / sunset / night / ...).
void set_background(assets::Bg which);

/// Update the battery indicator of the HUD (0..100).
void set_battery(uint8_t percent);

/// The last battery percentage the platform layer reported.
uint8_t battery(void);

/// Notify the player that startup restored a backup or rejected invalid saves.
void notify_save_recovery(bool backup_restored);

/// Update the digital wall clock shown on the HUD and burn-in-safe AOD screen.
void set_clock(uint8_t hour, uint8_t minute, bool valid);
uint8_t clock_hour(void);
uint8_t clock_minute(void);
bool clock_valid(void);

/// Enter or leave pure-black Always-On Display mode with subtle burn-in drift.
void set_aod(bool active, uint8_t hour, uint8_t minute, bool time_valid);
bool is_aod(void);
void aod_debug(bool * out_active, bool * out_hidden,
               uint32_t * out_enter_cnt, uint32_t * out_exit_cnt);

using WakeCallback = void (*)(void);
void set_wake_callback(WakeCallback cb);

}  // namespace ui
}  // namespace stopwatch
