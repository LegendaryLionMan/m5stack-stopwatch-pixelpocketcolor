// ---------------------------------------------------------------------------
//  ui_fx.h — tick-driven visual effects: particle bursts, confetti, floating
//  text, expanding rings and screen flashes.
//
//  Every effect is advanced by fx_tick() with the UI frame time (never the
//  wall clock), so the simulator's pixel-exact QA stays deterministic.  All
//  objects come from fixed pools created once in fx_init(): showing an effect
//  allocates nothing, and the pools cap the per-frame redraw cost on the
//  ESP32-S3.  fx_clear() runs on every screen change so effects never leak
//  onto another screen.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>

#include "lvgl.h"
#include "ui/ui_icons.h"

namespace stopwatch {
namespace ui {

/// A burst of pixel-art icons flung out from one point.
struct BurstSpec {
    lv_coord_t x = 234;          ///< screen-space origin (centre of the icons)
    lv_coord_t y = 200;
    uint8_t count = 6;
    int16_t angle_min = 200;     ///< launch directions in degrees, 0 = right,
    int16_t angle_max = 340;     ///< 90 = down (LVGL / screen convention)
    uint8_t speed_min = 18;      ///< launch speed in px per 100 ms
    uint8_t speed_max = 34;
    uint8_t gravity = 6;         ///< downward pull in px per 100 ms per 100 ms
    uint16_t life_ms = 1100;
    uint8_t size = 24;           ///< icon edge in px (scaled from 32)
};

void fx_init(lv_obj_t * overlay);
void fx_tick(uint32_t dt_ms);
void fx_clear(void);

/// Pixel-art icon burst (hearts, sparkles, stars ...).
void fx_burst(Icon id, const BurstSpec & spec);

/// Coloured confetti squares that pop up and rain down.
void fx_confetti(lv_coord_t x, lv_coord_t y, uint8_t count, uint16_t spread = 150);

/// Small round dots (bubbles, crumbs, dust) with one colour.
void fx_dots(lv_coord_t x, lv_coord_t y, uint8_t count, uint32_t color,
             int16_t angle_min, int16_t angle_max, uint8_t speed, int8_t gravity,
             uint8_t size = 7, bool hollow = false);

/// Floating text that rises and fades ("+10C", "PERFECT!", "z").
void fx_popup(const char * text, uint32_t color, lv_coord_t x, lv_coord_t y,
              const lv_font_t * font = nullptr, int8_t drift_x = 0, uint16_t life_ms = 1000);

/// An outline ring that expands from r0 to r1 and fades out.
void fx_ring(lv_coord_t x, lv_coord_t y, uint32_t color, lv_coord_t r0, lv_coord_t r1,
             uint16_t ms = 520, uint8_t width = 4);

/// A full-screen colour flash that fades out (white for hatch / evolution).
void fx_flash(uint32_t color, uint16_t ms = 320, uint8_t peak_opa = 210);

/// Deterministic pseudo random value in [0, n).  Shared so screens can add
/// variety without touching rand() (which the engine's seeded games use).
uint32_t fx_rand(uint32_t n);

/// Ease-out cubic on 0..1024 fixed point (used by several screens).
int32_t fx_ease_out(int32_t t1024);

/// Damped "back" ease with a small overshoot, 0..1024 -> about 0..1100..1024.
int32_t fx_ease_back(int32_t t1024);

/// Integer sine: angle in 1/1024 turns -> -1024..1024.
int32_t fx_sin(int32_t turn1024);

}  // namespace ui
}  // namespace stopwatch
