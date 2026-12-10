// ---------------------------------------------------------------------------
//  ui_title.cpp — the new game screen with the species carousel.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#include "ui/ui_screens.h"

#include <stdio.h>

#include "assets/assets.h"
#include "game/game.h"
#include "ui/ui_icons.h"
#include "ui/ui_main.h"
#include "ui/ui_theme.h"
#include "ui/ui_widgets.h"
#include "ui/ui_fx.h"

namespace stopwatch {
namespace ui {
namespace {

lv_obj_t * s_portrait = nullptr;
lv_obj_t * s_name = nullptr;
lv_obj_t * s_type = nullptr;
lv_obj_t * s_passive = nullptr;
lv_obj_t * s_frame = nullptr;
lv_obj_t * s_halo = nullptr;
int s_index = 0;

// --- animation --------------------------------------------------------------
constexpr int kTwinkles = 10;
constexpr uint32_t kSwapOutMs = 120;
constexpr uint32_t kSwapInMs = 300;
constexpr lv_coord_t kMedalCx = 234;
constexpr lv_coord_t kMedalCy = 167;
// Points of light around the dial (outside the cards, inside the round glass).
const lv_coord_t kTwinkle[kTwinkles][2] = {
    {66, 150}, {396, 134}, {54, 236}, {410, 226}, {116, 112},
    {354, 104}, {72, 300}, {398, 302}, {150, 210}, {318, 214},
};
lv_obj_t * s_twinkles[kTwinkles] = {nullptr};
uint32_t s_clock_ms = 0;
uint32_t s_swap_ms = 0;          // carousel transition, counts up
int s_swap_dir = 0;              // -1 / +1 while a transition runs
bool s_swapped = false;          // the new species has been applied
uint32_t s_halo_ms = 0;
int32_t s_bob_px = 0x7FFF;

void refresh() {
    const game::SpeciesInfo & info = game::species_info(static_cast<game::Species>(s_index));

    lv_label_set_text(s_name, info.name);
    lv_label_set_text(s_type, info.type_name);
    lv_label_set_text(s_passive, game::passive_name(info.passive));

    const lv_image_dsc_t * dsc = static_cast<const lv_image_dsc_t *>(assets::portrait(s_index));
    if (dsc != nullptr) {
        lv_image_set_src(s_portrait, dsc);
        lv_image_set_antialias(s_portrait, false);
    }
}

void move(int delta) {
    s_index += delta;
    while (s_index < 0) s_index += game::kSpeciesCount;
    while (s_index >= game::kSpeciesCount) s_index -= game::kSpeciesCount;
    // Shrink the old portrait away, then pop the new one in (title_tick).
    s_swap_dir = (delta < 0) ? -1 : 1;
    s_swap_ms = 0;
    s_swapped = false;
}

void set_card_offset(lv_coord_t dx, lv_opa_t opa) {
    lv_obj_t * labels[3] = { s_name, s_type, s_passive };
    for (lv_obj_t * l : labels) {
        lv_obj_set_style_translate_x(l, dx, LV_PART_MAIN);
        lv_obj_set_style_text_opa(l, opa, LV_PART_MAIN);
    }
}

void on_left(lv_event_t * e) {
    LV_UNUSED(e);
    move(-1);
}

void on_right(lv_event_t * e) {
    LV_UNUSED(e);
    move(1);
}

void hatch() {
    const game::Species species = static_cast<game::Species>(s_index);
    if (game::state().level >= 100u) {
        // Prestige: adopt a fresh egg but keep the permanent progress.
        game::reset_keeping_progress(species);
    }
    else {
        game::reset(species);
    }
    ui::show(Screen::Stage);
}

void on_hatch(lv_event_t * e) {
    LV_UNUSED(e);
    hatch();
}

void title_create(lv_obj_t * parent) {
    lv_obj_t * root = layer(parent);

    // Curved top pill header matching the circular dial bezel.
    lv_obj_t * header = card(root, 108, 42, 252, 62, kColBg, 31);
    lv_obj_set_style_bg_opa(header, 215, LV_PART_MAIN);
    lv_obj_set_style_border_color(header, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_border_width(header, 1, LV_PART_MAIN);

    lv_obj_t * logo = make_label(header, "PIXELPOCKET", font_medium(), kColText);
    lv_obj_set_width(logo, 252);
    lv_obj_set_style_text_align(logo, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align(logo, LV_ALIGN_TOP_MID, 0, 5);

    lv_obj_t * logo2 = make_label(header, "COLOUR", font_large(), kColGold);
    lv_obj_set_width(logo2, 252);
    lv_obj_set_style_text_align(logo2, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_align(logo2, LV_ALIGN_TOP_MID, 0, 29);

    // Circular 114x114 portrait medallion showcasing a 2x-scaled 96x96 companion.
    // Soft halo ring that pulses out from the medallion.
    s_halo = card(root, kMedalCx - 57, kMedalCy - 57, 114, 114, kColBg, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(s_halo, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_color(s_halo, lv_color_hex(kColCyan), LV_PART_MAIN);
    lv_obj_set_style_border_width(s_halo, 3, LV_PART_MAIN);
    lv_obj_set_style_border_opa(s_halo, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_clickable(s_halo, false);

    for (int i = 0; i < kTwinkles; ++i) {
        lv_obj_t * tw = card(root, kTwinkle[i][0] - 3, kTwinkle[i][1] - 3, 6, 6,
                             (i % 3 == 0) ? kColGold : 0xDDE8FF, 1);
        lv_obj_set_clickable(tw, false);
        s_twinkles[i] = tw;
    }

    lv_obj_t * portrait_frame = card(root, 177, 110, 114, 114, kColBgSoft, LV_RADIUS_CIRCLE);
    s_frame = portrait_frame;
    lv_obj_set_style_bg_opa(portrait_frame, 230, LV_PART_MAIN);
    lv_obj_set_style_border_color(portrait_frame, lv_color_hex(kColCyan), LV_PART_MAIN);
    lv_obj_set_style_border_width(portrait_frame, 2, LV_PART_MAIN);

    s_portrait = lv_image_create(portrait_frame);
    lv_image_set_antialias(s_portrait, false);
    lv_obj_set_size(s_portrait, 96, 96);
    lv_image_set_inner_align(s_portrait, LV_IMAGE_ALIGN_STRETCH);
    lv_obj_center(s_portrait);
    lv_obj_set_style_transform_pivot_x(s_portrait, 48, LV_PART_MAIN);
    lv_obj_set_style_transform_pivot_y(s_portrait, 48, LV_PART_MAIN);

    lv_obj_t * pet_card = card(root, 90, 232, 288, 72, kColBgSoft, 36);
    lv_obj_set_style_bg_opa(pet_card, 230, LV_PART_MAIN);
    lv_obj_set_style_border_color(pet_card, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_border_width(pet_card, 1, LV_PART_MAIN);
    lv_obj_set_clickable(pet_card, false);

    s_name = make_label(pet_card, "", font_large(), kColText);
    lv_obj_set_width(s_name, 260);
    lv_obj_set_height(s_name, 30);
    lv_obj_set_style_text_align(s_name, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_long_mode(s_name, LV_LABEL_LONG_CLIP);
    lv_obj_align(s_name, LV_ALIGN_TOP_MID, 0, 4);

    s_type = make_label(pet_card, "", font_tiny(), kColTextDim);
    lv_obj_set_width(s_type, 260);
    lv_obj_set_height(s_type, 18);
    lv_obj_set_style_text_align(s_type, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_long_mode(s_type, LV_LABEL_LONG_CLIP);
    lv_obj_align(s_type, LV_ALIGN_TOP_MID, 0, 33);

    s_passive = make_label(pet_card, "", font_tiny(), kColGreen);
    lv_obj_set_width(s_passive, 260);
    lv_obj_set_height(s_passive, 18);
    lv_obj_set_style_text_align(s_passive, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_label_set_long_mode(s_passive, LV_LABEL_LONG_CLIP);
    lv_obj_align(s_passive, LV_ALIGN_TOP_MID, 0, 51);

    icon_button(root, Icon::ArrowLeft, 84, 314, 54, kColCard, on_left, nullptr);
    text_button(root, "HATCH!", 150, 313, 168, 56, kColGreen, kColTextDark, on_hatch, nullptr);
    icon_button(root, Icon::ArrowRight, 330, 314, 54, kColCard, on_right, nullptr);

    lv_obj_t * hint_bg = card(root, 114, 378, 240, 24, kColBg, 12);
    lv_obj_set_style_bg_opa(hint_bg, LV_OPA_80, LV_PART_MAIN);
    lv_obj_t * hint = make_label(hint_bg, "A: NEXT   •   B: HATCH!", font_tiny(), kColText);
    lv_obj_set_width(hint, 240);
    lv_obj_set_style_text_align(hint, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    lv_obj_center(hint);

    refresh();
}

void title_enter(Screen screen) {
    LV_UNUSED(screen);
    ui::set_background(assets::Bg::Title);
    refresh();
    s_swap_dir = 0;
    s_halo_ms = 0;
    s_bob_px = 0x7FFF;
    lv_obj_set_style_transform_scale(s_portrait, 256, LV_PART_MAIN);
    lv_obj_set_style_image_opa(s_portrait, LV_OPA_COVER, LV_PART_MAIN);
    set_card_offset(0, LV_OPA_COVER);
}

void title_tick(uint32_t dt_ms) {
    s_clock_ms += dt_ms;

    // --- carousel transition ------------------------------------------------
    if (s_swap_dir != 0) {
        s_swap_ms += dt_ms;
        if (s_swap_ms < kSwapOutMs) {
            const int32_t t = static_cast<int32_t>((s_swap_ms * 1024u) / kSwapOutMs);
            lv_obj_set_style_transform_scale(s_portrait, 256 - (106 * t) / 1024, LV_PART_MAIN);
            lv_obj_set_style_image_opa(s_portrait, static_cast<lv_opa_t>(255 - (200 * t) / 1024),
                                       LV_PART_MAIN);
            set_card_offset(static_cast<lv_coord_t>((-s_swap_dir * 24 * t) / 1024),
                            static_cast<lv_opa_t>(255 - (255 * t) / 1024));
        } else {
            if (!s_swapped) {
                s_swapped = true;
                refresh();
            }
            const uint32_t in = s_swap_ms - kSwapOutMs;
            const int32_t t = (in >= kSwapInMs) ? 1024 : static_cast<int32_t>((in * 1024u) / kSwapInMs);
            const int32_t e = fx_ease_back(t);
            lv_obj_set_style_transform_scale(s_portrait, 150 + (106 * e) / 1024, LV_PART_MAIN);
            lv_obj_set_style_image_opa(s_portrait, static_cast<lv_opa_t>(55 + (200 * (t > 1024 ? 1024 : t)) / 1024),
                                       LV_PART_MAIN);
            set_card_offset(static_cast<lv_coord_t>((s_swap_dir * 24 * (1024 - fx_ease_out(t))) / 1024),
                            static_cast<lv_opa_t>((255 * t) / 1024));
            if (t >= 1024) {
                s_swap_dir = 0;
                lv_obj_set_style_transform_scale(s_portrait, 256, LV_PART_MAIN);
                lv_obj_set_style_image_opa(s_portrait, LV_OPA_COVER, LV_PART_MAIN);
                set_card_offset(0, LV_OPA_COVER);
                s_halo_ms = 0;   // greet the new companion with a pulse
            }
        }
    }

    // --- portrait bob (whole pixels only, so idle frames stay cheap) -------
    const int32_t bob = (3 * fx_sin(static_cast<int32_t>((s_clock_ms % 2200u) * 1024u / 2200u))) / 1024;
    if (bob != s_bob_px) {
        s_bob_px = bob;
        lv_obj_set_style_translate_y(s_portrait, bob, LV_PART_MAIN);
    }

    // --- halo pulse every 2.4 s --------------------------------------------
    s_halo_ms += dt_ms;
    if (s_halo_ms >= 2400u) s_halo_ms = 0;
    if (s_halo_ms < 900u) {
        const int32_t t = static_cast<int32_t>((s_halo_ms * 1024u) / 900u);
        const lv_coord_t r = static_cast<lv_coord_t>(57 + (20 * fx_ease_out(t)) / 1024);
        lv_obj_set_size(s_halo, r * 2, r * 2);
        lv_obj_set_pos(s_halo, kMedalCx - r, kMedalCy - r);
        lv_obj_set_style_border_opa(s_halo, static_cast<lv_opa_t>((170 * (1024 - t)) / 1024),
                                    LV_PART_MAIN);
    } else if (lv_obj_get_style_border_opa(s_halo, LV_PART_MAIN) != LV_OPA_TRANSP) {
        lv_obj_set_style_border_opa(s_halo, LV_OPA_TRANSP, LV_PART_MAIN);
    }

    // --- twinkling points of light -----------------------------------------
    for (int i = 0; i < kTwinkles; ++i) {
        const uint32_t period = 1700u + static_cast<uint32_t>(i) * 230u;
        const int32_t w = fx_sin(static_cast<int32_t>(((s_clock_ms + i * 397u) % period) * 1024u / period));
        const lv_opa_t opa = static_cast<lv_opa_t>((w > 0 ? 60 + (192 * w) / 1024 : 60) & 0xF0);
        if (lv_obj_get_style_bg_opa(s_twinkles[i], LV_PART_MAIN) != opa) {
            lv_obj_set_style_bg_opa(s_twinkles[i], opa, LV_PART_MAIN);
        }
    }
}

bool title_key(Key key, uint32_t param) {
    LV_UNUSED(param);
    switch (key) {
        case Key::A:
            move(1);
            return true;

        case Key::B:
            hatch();
            return true;

        default:
            return false;
    }
}

}  // namespace

const ScreenApi & title_api(void) {
    static const ScreenApi api = { title_create, title_enter, title_tick, title_key };
    return api;
}

}  // namespace ui
}  // namespace stopwatch
