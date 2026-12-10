// ---------------------------------------------------------------------------
//  ui_screens.h — the screen catalogue shared by the UI layer.
//
//  Every screen of PIXELPOCKET COLOR lives in its own module and is driven
//  through the small ScreenApi v-table below, so the screen manager in
//  ui_main.cpp never has to know the internals of a screen.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#pragma once

#include "lvgl.h"

namespace stopwatch {
namespace ui {

// ---------------------------------------------------------------------------
//  Screens
// ---------------------------------------------------------------------------

enum class Screen : uint8_t {
    Title = 0,      ///< egg carousel, new game / continue
    Stage,          ///< the live pet HUD
    Feed,           ///< feed menu
    Play,           ///< mini-game menu
    More,           ///< hub: shop, wardrobe, stats, settings
    Shop,           ///< buy hats and vitamins
    Wardrobe,       ///< equip owned hats
    Stats,          ///< stats, evolution progress, trophy dex
    Settings,       ///< brightness, sound, voice, chiptune, haptics, reset
    Debug,          ///< hidden test mode
    MiniGame,       ///< one of the three playable mini-games
    Evolution,      ///< full screen evolution cinematic
    Count,
};

// ---------------------------------------------------------------------------
//  Hardware / keyboard input
// ---------------------------------------------------------------------------

enum class Key : uint8_t {
    None = 0,
    A,           ///< BtnA  (GPIO 2): cycle selection, left
    B,           ///< BtnB  (GPIO 1): confirm, right, quick action
    ALong,       ///< BtnA held down: back / return
    BLong,       ///< BtnB held down
    Back,        ///< Hierarchical back navigation
    Shake,       ///< IMU shake burst
    PetHug,      ///< native preview / QA pet-hug interaction
    Debug,       ///< hidden debug menu hot key
    Day,         ///< force time of day (PC simulator)
    Sunset,
    Night,
    Steps,       ///< simulate a burst of steps (PC simulator)
};

// ---------------------------------------------------------------------------
//  Screen API
// ---------------------------------------------------------------------------

/// The v-table every screen module implements.
struct ScreenApi {
    /// Build the widget tree.  Called once, lazily, the first time the
    /// screen is shown.
    void (*create)(lv_obj_t * parent);

    /// Called every time the screen becomes visible.  `screen` tells the
    /// module which of its own sub-screens should be presented.
    void (*enter)(Screen screen);

    /// Called every animation frame while the screen is visible.
    void (*tick)(uint32_t dt_ms);

    /// Called when a hardware button / key arrives.  Return true when the
    /// key was consumed.
    bool (*key)(Key key, uint32_t param);
};

/// Stage effects triggered by game events and by other screens.
enum class StageFx : uint8_t {
    Hatch,
    LevelUp,
    Happy,
    Hug,
    Feed,
    Clean,
    Heal,
};

/// Play a stage effect now (the stage must be the visible screen).
void stage_fx(StageFx fx);

/// Queue a stage effect for the next time the stage is shown (e.g. the pet
/// chomps the food that was picked in the Feed menu).
void stage_queue_fx(StageFx fx);

/// Mini-game hit feedback (a catch / strike, or a bomb / miss).
void minigame_fx(bool good);

const ScreenApi & title_api(void);
const ScreenApi & stage_api(void);
const ScreenApi & menus_api(void);
const ScreenApi & minigame_api(void);

}  // namespace ui
}  // namespace stopwatch
