// ---------------------------------------------------------------------------
//  ui_fx.cpp — tick-driven particle, text, ring and flash effects.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#include "ui/ui_fx.h"

#include <string.h>

#include "ui/ui_theme.h"

namespace stopwatch {
namespace ui {
namespace {

constexpr int kIcons = 16;
constexpr int kDots = 40;
constexpr int kPopups = 6;
constexpr int kRings = 4;
constexpr int kPopupBgOpa = 190;

// Opacity changes use the part-specific properties (image / bg / text /
// border opa): a whole-object `opa` below 255 would make LVGL render the
// object through an intermediate layer, which is far slower on the device.

struct Mover {
    lv_obj_t * obj = nullptr;
    float x = 0.0f, y = 0.0f;     // top-left in screen space
    float vx = 0.0f, vy = 0.0f;   // px per ms
    float g = 0.0f;               // px per ms^2
    uint16_t life_ms = 0;
    uint16_t total_ms = 0;
    uint8_t size = 0;
    uint8_t kind = 0;             // dots: 0 solid, 1 hollow; popups: unused
};

struct Ring {
    lv_obj_t * obj = nullptr;
    int16_t cx = 0, cy = 0, r0 = 0, r1 = 0;
    uint16_t life_ms = 0, total_ms = 0;
};

lv_obj_t * s_overlay = nullptr;
Mover s_icons[kIcons];
Mover s_dots[kDots];
Mover s_popups[kPopups];
Ring s_rings[kRings];
lv_obj_t * s_flash = nullptr;
uint16_t s_flash_ms = 0;
uint16_t s_flash_total = 0;
uint8_t s_flash_peak = 0;
uint32_t s_seed = 0x9E3779B9u;
int s_next_icon = 0;
int s_next_dot = 0;
int s_next_popup = 0;
int s_next_ring = 0;

constexpr uint32_t kConfetti[] = {
    kColGold, kColPink, kColCyan, kColGreen, kColPurple, kColOrange, 0xFFFFFF,
};

float sin_f(int32_t deg) { return static_cast<float>(fx_sin((deg * 1024) / 360)) / 1024.0f; }
float cos_f(int32_t deg) { return sin_f(deg + 90); }

lv_obj_t * plain_obj(lv_obj_t * parent) {
    lv_obj_t * o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_scrollable(o, false);
    lv_obj_set_clickable(o, false);
    lv_obj_add_flag(o, LV_OBJ_FLAG_IGNORE_LAYOUT);
    lv_obj_set_hidden(o, true);
    return o;
}

void launch(Mover & m, float cx, float cy, int16_t angle_min, int16_t angle_max,
            uint8_t speed_min, uint8_t speed_max, float gravity, uint16_t life) {
    const int span = (angle_max >= angle_min) ? (angle_max - angle_min) : 0;
    const int32_t a = angle_min + static_cast<int32_t>(fx_rand(static_cast<uint32_t>(span) + 1u));
    const int sp_span = (speed_max >= speed_min) ? (speed_max - speed_min) : 0;
    const float speed = static_cast<float>(speed_min + fx_rand(static_cast<uint32_t>(sp_span) + 1u)) / 100.0f;
    m.vx = cos_f(a) * speed;
    m.vy = sin_f(a) * speed;
    m.g = gravity;
    m.x = cx - m.size / 2.0f;
    m.y = cy - m.size / 2.0f;
    m.life_ms = life;
    m.total_ms = life;
}

/// Shared integration; returns the fade-out opacity or -1 once expired.
int step_mover(Mover & m, uint32_t dt) {
    if (m.life_ms == 0) return -1;
    m.life_ms = (m.life_ms > dt) ? static_cast<uint16_t>(m.life_ms - dt) : 0;
    if (m.life_ms == 0) {
        lv_obj_set_hidden(m.obj, true);
        return -1;
    }
    const float t = static_cast<float>(dt);
    m.vy += m.g * t;
    m.x += m.vx * t;
    m.y += m.vy * t;
    lv_obj_set_pos(m.obj, static_cast<lv_coord_t>(m.x), static_cast<lv_coord_t>(m.y));
    const uint32_t fade = m.total_ms / 3u;
    if (m.life_ms >= fade || fade == 0u) return LV_OPA_COVER;
    return static_cast<int>((m.life_ms * 255u) / fade);
}

}  // namespace

// ---------------------------------------------------------------------------
uint32_t fx_rand(uint32_t n) {
    // xorshift32: tiny, deterministic and independent of the engine's RNG.
    s_seed ^= s_seed << 13;
    s_seed ^= s_seed >> 17;
    s_seed ^= s_seed << 5;
    return (n == 0u) ? 0u : (s_seed % n);
}

int32_t fx_ease_out(int32_t t) {
    if (t <= 0) return 0;
    if (t >= 1024) return 1024;
    const int64_t inv = 1024 - t;
    return static_cast<int32_t>(1024 - (inv * inv * inv) / (1024 * 1024));
}

int32_t fx_ease_back(int32_t t) {
    if (t <= 0) return 0;
    if (t >= 1024) return 1024;
    // easeOutBack with c1 = 1.2: 1 + c3 (t-1)^3 + c1 (t-1)^2, c3 = c1 + 1.
    const int64_t u = t - 1024;
    const int64_t u2 = (u * u) / 1024;
    const int64_t u3 = (u2 * u) / 1024;
    return static_cast<int32_t>(1024 + (22 * u3) / 10 + (12 * u2) / 10);
}

int32_t fx_sin(int32_t turn) {
    // Bhaskara I approximation in integers: deterministic on every platform.
    turn %= 1024;
    if (turn < 0) turn += 1024;
    const int64_t h = (turn < 512) ? turn : (turn - 512);
    const int64_t p = h * (512 - h);
    const int64_t v = (16 * p * 1024) / (5 * 512 * 512 - 4 * p);
    return static_cast<int32_t>((turn < 512) ? v : -v);
}

// ---------------------------------------------------------------------------
void fx_init(lv_obj_t * overlay) {
    s_overlay = overlay;
    for (int i = 0; i < kIcons; ++i) {
        s_icons[i] = Mover();
        lv_obj_t * img = lv_image_create(overlay);
        lv_obj_set_scrollable(img, false);
        lv_obj_set_clickable(img, false);
        lv_obj_add_flag(img, LV_OBJ_FLAG_IGNORE_LAYOUT);
        lv_image_set_inner_align(img, LV_IMAGE_ALIGN_STRETCH);
        lv_image_set_antialias(img, false);
        lv_obj_set_hidden(img, true);
        s_icons[i].obj = img;
    }
    for (int i = 0; i < kDots; ++i) {
        s_dots[i] = Mover();
        s_dots[i].obj = plain_obj(overlay);
    }
    for (int i = 0; i < kPopups; ++i) {
        s_popups[i] = Mover();
        lv_obj_t * label = lv_label_create(overlay);
        lv_obj_set_clickable(label, false);
        lv_obj_add_flag(label, LV_OBJ_FLAG_IGNORE_LAYOUT);
        lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        // A dark pill keeps coloured text readable on the bright scenery.
        lv_obj_set_style_bg_color(label, lv_color_hex(kColBg), LV_PART_MAIN);
        lv_obj_set_style_radius(label, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(label, 10, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(label, 2, LV_PART_MAIN);
        lv_obj_set_hidden(label, true);
        s_popups[i].obj = label;
    }
    for (int i = 0; i < kRings; ++i) {
        s_rings[i] = Ring();
        lv_obj_t * o = plain_obj(overlay);
        lv_obj_set_style_radius(o, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_opa(o, LV_OPA_TRANSP, LV_PART_MAIN);
        s_rings[i].obj = o;
    }
    s_flash = plain_obj(overlay);
    lv_obj_set_size(s_flash, kScreenSize, kScreenSize);
    lv_obj_set_pos(s_flash, 0, 0);
    s_flash_ms = 0;
}

void fx_clear(void) {
    for (Mover & m : s_icons) { m.life_ms = 0; if (m.obj) lv_obj_set_hidden(m.obj, true); }
    for (Mover & m : s_dots) { m.life_ms = 0; if (m.obj) lv_obj_set_hidden(m.obj, true); }
    for (Mover & m : s_popups) { m.life_ms = 0; if (m.obj) lv_obj_set_hidden(m.obj, true); }
    for (Ring & r : s_rings) { r.life_ms = 0; if (r.obj) lv_obj_set_hidden(r.obj, true); }
    s_flash_ms = 0;
    if (s_flash) lv_obj_set_hidden(s_flash, true);
}

// ---------------------------------------------------------------------------
void fx_burst(Icon id, const BurstSpec & spec) {
    if (s_overlay == nullptr) return;
    const lv_image_dsc_t * dsc = icon(id);
    if (dsc == nullptr) return;
    for (int n = 0; n < spec.count; ++n) {
        Mover & m = s_icons[s_next_icon];
        s_next_icon = (s_next_icon + 1) % kIcons;
        const uint8_t jitter = static_cast<uint8_t>(fx_rand(9));
        m.size = static_cast<uint8_t>(spec.size + jitter - 4);
        lv_image_set_src(m.obj, dsc);
        lv_obj_set_size(m.obj, m.size, m.size);
        const uint16_t life = static_cast<uint16_t>(spec.life_ms - fx_rand(spec.life_ms / 4u + 1u));
        launch(m, spec.x, spec.y, spec.angle_min, spec.angle_max, spec.speed_min, spec.speed_max,
               spec.gravity / 10000.0f, life);
        lv_obj_set_style_image_opa(m.obj, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_pos(m.obj, static_cast<lv_coord_t>(m.x), static_cast<lv_coord_t>(m.y));
        lv_obj_set_hidden(m.obj, false);
        lv_obj_move_to_index(m.obj, -1);
    }
}

void fx_dots(lv_coord_t x, lv_coord_t y, uint8_t count, uint32_t color,
             int16_t angle_min, int16_t angle_max, uint8_t speed, int8_t gravity,
             uint8_t size, bool hollow) {
    if (s_overlay == nullptr) return;
    for (int n = 0; n < count; ++n) {
        Mover & m = s_dots[s_next_dot];
        s_next_dot = (s_next_dot + 1) % kDots;
        m.size = static_cast<uint8_t>(size + fx_rand(4));
        m.kind = hollow ? 1 : 0;
        lv_obj_set_size(m.obj, m.size, m.size);
        lv_obj_set_style_radius(m.obj, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        if (hollow) {
            lv_obj_set_style_bg_color(m.obj, lv_color_hex(0xFFFFFF), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(m.obj, 60, LV_PART_MAIN);
            lv_obj_set_style_border_color(m.obj, lv_color_hex(color), LV_PART_MAIN);
            lv_obj_set_style_border_width(m.obj, 2, LV_PART_MAIN);
            lv_obj_set_style_border_opa(m.obj, LV_OPA_COVER, LV_PART_MAIN);
        } else {
            lv_obj_set_style_bg_color(m.obj, lv_color_hex(color), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(m.obj, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_border_width(m.obj, 0, LV_PART_MAIN);
        }
        const uint8_t lo = static_cast<uint8_t>(speed / 2u);
        launch(m, x, y, angle_min, angle_max, lo, speed, gravity / 10000.0f,
               static_cast<uint16_t>(700 + fx_rand(500)));
        lv_obj_set_pos(m.obj, static_cast<lv_coord_t>(m.x), static_cast<lv_coord_t>(m.y));
        lv_obj_set_hidden(m.obj, false);
        lv_obj_move_to_index(m.obj, -1);
    }
}

void fx_confetti(lv_coord_t x, lv_coord_t y, uint8_t count, uint16_t spread) {
    if (s_overlay == nullptr) return;
    const int16_t half = static_cast<int16_t>(spread / 2u);
    for (int n = 0; n < count; ++n) {
        Mover & m = s_dots[s_next_dot];
        s_next_dot = (s_next_dot + 1) % kDots;
        const bool tall = fx_rand(2) != 0u;
        m.size = 6;
        m.kind = 0;
        lv_obj_set_size(m.obj, tall ? 5 : 8, tall ? 9 : 5);
        lv_obj_set_style_radius(m.obj, 1, LV_PART_MAIN);
        lv_obj_set_style_border_width(m.obj, 0, LV_PART_MAIN);
        lv_obj_set_style_bg_color(m.obj, lv_color_hex(kConfetti[fx_rand(7)]), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(m.obj, LV_OPA_COVER, LV_PART_MAIN);
        launch(m, x, y, static_cast<int16_t>(270 - half), static_cast<int16_t>(270 + half),
               22, 46, 9 / 10000.0f, static_cast<uint16_t>(1100 + fx_rand(600)));
        lv_obj_set_pos(m.obj, static_cast<lv_coord_t>(m.x), static_cast<lv_coord_t>(m.y));
        lv_obj_set_hidden(m.obj, false);
        lv_obj_move_to_index(m.obj, -1);
    }
}

void fx_popup(const char * text, uint32_t color, lv_coord_t x, lv_coord_t y,
              const lv_font_t * font, int8_t drift_x, uint16_t life_ms) {
    if (s_overlay == nullptr || text == nullptr) return;
    Mover & m = s_popups[s_next_popup];
    s_next_popup = (s_next_popup + 1) % kPopups;
    const lv_font_t * f = (font != nullptr) ? font : font_small();
    lv_obj_set_style_text_font(m.obj, f, LV_PART_MAIN);
    lv_obj_set_style_text_color(m.obj, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_text_opa(m.obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(m.obj, kPopupBgOpa, LV_PART_MAIN);
    lv_label_set_text(m.obj, text);
    lv_point_t size;
    lv_text_get_size(&size, text, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    size.x += 20;   // horizontal padding
    size.y += 4;
    m.size = 0;
    m.x = static_cast<float>(x - size.x / 2);
    m.y = static_cast<float>(y - size.y / 2);
    m.vx = drift_x / 1000.0f;
    m.vy = -0.055f;
    m.g = 0.00004f;   // decelerate as it rises
    m.life_ms = life_ms;
    m.total_ms = life_ms;
    lv_obj_set_pos(m.obj, static_cast<lv_coord_t>(m.x), static_cast<lv_coord_t>(m.y));
    lv_obj_set_hidden(m.obj, false);
    lv_obj_move_to_index(m.obj, -1);
}

void fx_ring(lv_coord_t x, lv_coord_t y, uint32_t color, lv_coord_t r0, lv_coord_t r1,
             uint16_t ms, uint8_t width) {
    if (s_overlay == nullptr) return;
    Ring & r = s_rings[s_next_ring];
    s_next_ring = (s_next_ring + 1) % kRings;
    r.cx = x; r.cy = y; r.r0 = r0; r.r1 = r1;
    r.life_ms = ms; r.total_ms = ms;
    lv_obj_set_style_border_color(r.obj, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_border_width(r.obj, width, LV_PART_MAIN);
    lv_obj_set_style_border_opa(r.obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_size(r.obj, r0 * 2, r0 * 2);
    lv_obj_set_pos(r.obj, x - r0, y - r0);
    lv_obj_set_hidden(r.obj, false);
    lv_obj_move_to_index(r.obj, -1);
}

void fx_flash(uint32_t color, uint16_t ms, uint8_t peak_opa) {
    if (s_flash == nullptr) return;
    lv_obj_set_style_bg_color(s_flash, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s_flash, peak_opa, LV_PART_MAIN);
    s_flash_ms = ms;
    s_flash_total = ms;
    s_flash_peak = peak_opa;
    lv_obj_set_hidden(s_flash, false);
    lv_obj_move_to_index(s_flash, -1);
}

// ---------------------------------------------------------------------------
void fx_tick(uint32_t dt) {
    for (Mover & m : s_icons) {
        const int opa = step_mover(m, dt);
        if (opa >= 0) lv_obj_set_style_image_opa(m.obj, static_cast<lv_opa_t>(opa), LV_PART_MAIN);
    }
    for (Mover & m : s_dots) {
        const int opa = step_mover(m, dt);
        if (opa < 0) continue;
        if (m.kind == 1) {
            lv_obj_set_style_border_opa(m.obj, static_cast<lv_opa_t>(opa), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(m.obj, static_cast<lv_opa_t>(opa / 4), LV_PART_MAIN);
        } else {
            lv_obj_set_style_bg_opa(m.obj, static_cast<lv_opa_t>(opa), LV_PART_MAIN);
        }
    }
    for (Mover & m : s_popups) {
        if (m.life_ms == 0) continue;
        // Popups rise and slow down: clamp the velocity at a gentle drift.
        const int opa = step_mover(m, dt);
        if (opa < 0) continue;
        if (m.vy > -0.008f) m.vy = -0.008f;
        lv_obj_set_style_text_opa(m.obj, static_cast<lv_opa_t>(opa), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(m.obj, static_cast<lv_opa_t>((opa * kPopupBgOpa) / 255), LV_PART_MAIN);
    }
    for (Ring & r : s_rings) {
        if (r.life_ms == 0) continue;
        r.life_ms = (r.life_ms > dt) ? static_cast<uint16_t>(r.life_ms - dt) : 0;
        if (r.life_ms == 0) {
            lv_obj_set_hidden(r.obj, true);
            continue;
        }
        const int32_t t = static_cast<int32_t>(((r.total_ms - r.life_ms) * 1024u) / r.total_ms);
        const int32_t e = fx_ease_out(t);
        const lv_coord_t rad = static_cast<lv_coord_t>(r.r0 + ((r.r1 - r.r0) * e) / 1024);
        lv_obj_set_size(r.obj, rad * 2, rad * 2);
        lv_obj_set_pos(r.obj, r.cx - rad, r.cy - rad);
        lv_obj_set_style_border_opa(r.obj, static_cast<lv_opa_t>((255 * (1024 - t)) / 1024),
                                    LV_PART_MAIN);
    }
    if (s_flash_ms > 0) {
        s_flash_ms = (s_flash_ms > dt) ? static_cast<uint16_t>(s_flash_ms - dt) : 0;
        if (s_flash_ms == 0) {
            lv_obj_set_hidden(s_flash, true);
        } else {
            const uint32_t opa = (static_cast<uint32_t>(s_flash_peak) * s_flash_ms) / s_flash_total;
            lv_obj_set_style_bg_opa(s_flash, static_cast<lv_opa_t>(opa), LV_PART_MAIN);
        }
    }
}

}  // namespace ui
}  // namespace stopwatch
