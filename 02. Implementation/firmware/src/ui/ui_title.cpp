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

namespace stopwatch {
namespace ui {
namespace {

lv_obj_t * s_portrait = nullptr;
lv_obj_t * s_name = nullptr;
lv_obj_t * s_type = nullptr;
lv_obj_t * s_passive = nullptr;
int s_index = 0;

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
    refresh();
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
    lv_obj_t * portrait_frame = card(root, 177, 110, 114, 114, kColBgSoft, LV_RADIUS_CIRCLE);
    lv_obj_set_style_bg_opa(portrait_frame, 230, LV_PART_MAIN);
    lv_obj_set_style_border_color(portrait_frame, lv_color_hex(kColCyan), LV_PART_MAIN);
    lv_obj_set_style_border_width(portrait_frame, 2, LV_PART_MAIN);

    s_portrait = lv_image_create(portrait_frame);
    lv_image_set_antialias(s_portrait, false);
    lv_obj_set_size(s_portrait, 96, 96);
    lv_image_set_inner_align(s_portrait, LV_IMAGE_ALIGN_STRETCH);
    lv_obj_center(s_portrait);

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
}

void title_tick(uint32_t dt_ms) {
    LV_UNUSED(dt_ms);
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
