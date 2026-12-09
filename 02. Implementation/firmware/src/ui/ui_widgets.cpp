// ---------------------------------------------------------------------------
//  ui_widgets.cpp — the shared widget vocabulary.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#include "ui/ui_widgets.h"

#include <string.h>

namespace stopwatch {
namespace ui {
namespace {

// ---------------------------------------------------------------------------
//  Shared overlay (toast + particles)
// ---------------------------------------------------------------------------

lv_obj_t * s_overlay = nullptr;

lv_obj_t * s_toast = nullptr;
uint32_t s_toast_ms = 0;
lv_coord_t s_toast_anchor = 100;

// The banner sits inside the circular chord band below the top HUD card.
constexpr lv_coord_t kToastWidth = 256;

// ---------------------------------------------------------------------------
//  Particles
// ---------------------------------------------------------------------------

constexpr int kMaxParticles = 10;

struct Particle {
    lv_obj_t * obj = nullptr;
    float x = 0.0f;
    float y = 0.0f;
    float vx = 0.0f;
    float vy = 0.0f;
    uint32_t life_ms = 0;
    uint32_t total_ms = 0;
    bool used = false;
};

Particle s_particles[kMaxParticles];

/// Spawn counter: seeds each particle's offset and drift.  The old code
/// derived them from life_ms, which is always 0 for a free slot, so every
/// particle of a burst spawned on the same spot with the same velocity.
uint32_t s_spawn_seq = 0;

// ---------------------------------------------------------------------------
//  List rows
// ---------------------------------------------------------------------------

constexpr lv_coord_t kRowIcon = 32;

/// Build one (empty) list row.  Child 0 is the icon, child 1 the title and
/// child 2 the right hand value.
lv_obj_t * build_row(List * list) {
    lv_obj_t * row = lv_obj_create(list->container);
    lv_obj_remove_style_all(row);
    lv_obj_set_style_bg_color(row, lv_color_hex(kColCard), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(row, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(row, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_pad_all(row, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(row, 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(row, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_shadow_width(row, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(row, false);
    lv_obj_set_clickable(row, true);

    lv_obj_t * ico = icon_image(row, Icon::Count, 0);
    if (ico != nullptr) {
        lv_obj_set_size(ico, kRowIcon, kRowIcon);
        lv_obj_set_clickable(ico, false);
    }

    lv_obj_t * title = lv_label_create(row);
    lv_label_set_text(title, "");
    lv_obj_set_style_text_font(title, font_small(), LV_PART_MAIN);
    lv_obj_set_style_text_color(title, lv_color_hex(kColText), LV_PART_MAIN);
    lv_obj_set_clickable(title, false);

    lv_obj_t * value = lv_label_create(row);
    lv_label_set_text(value, "");
    lv_obj_set_style_text_font(value, font_small(), LV_PART_MAIN);
    lv_obj_set_style_text_color(value, lv_color_hex(kColTextDim), LV_PART_MAIN);
    lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_clickable(value, false);

    return row;
}

/// Size a row and place its three children.
///
/// The row width comes from `list->width` rather than from the container:
/// LVGL only measures an object during its layout pass, so a container that
/// was created a moment ago still reports a width of zero.
void layout_row(List * list, lv_obj_t * row) {
    if (list == nullptr || row == nullptr) return;

    const lv_coord_t h = list->row_height;
    lv_obj_set_width(row, list->width);
    lv_obj_set_height(row, h);

    lv_obj_t * ico = lv_obj_get_child(row, 0);
    if (ico != nullptr) lv_obj_set_pos(ico, 14, (h - kRowIcon) / 2);

    lv_obj_t * title = lv_obj_get_child(row, 1);
    if (title != nullptr) lv_obj_set_pos(title, 54, (h - 26) / 2);

    lv_obj_t * value = lv_obj_get_child(row, 2);
    if (value != nullptr) lv_obj_align(value, LV_ALIGN_RIGHT_MID, -16, 0);
}

}  // namespace

// ---------------------------------------------------------------------------
//  Panels
// ---------------------------------------------------------------------------

lv_obj_t * card(lv_obj_t * parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                uint32_t color, lv_coord_t radius) {
    lv_obj_t * obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, w, h);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, radius, LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(obj, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(obj, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(obj, false);
    lv_obj_set_clickable(obj, false);
    return obj;
}

lv_obj_t * layer(lv_obj_t * parent) {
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

// ---------------------------------------------------------------------------
//  Buttons
// ---------------------------------------------------------------------------

lv_obj_t * icon_button(lv_obj_t * parent, Icon id, lv_coord_t x, lv_coord_t y,
                       lv_coord_t size, uint32_t disc_color, lv_event_cb_t cb, void * user_data) {
    lv_obj_t * btn = lv_button_create(parent);
    lv_obj_set_size(btn, size, size);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_style_radius(btn, LV_RADIUS_CIRCLE, LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn, lv_color_hex(disc_color), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn, 3, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_border_color(btn, lv_color_hex(kColText), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn, LV_OPA_80, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(btn, 8);
    if (cb != nullptr) lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user_data);

    const lv_coord_t icon_px = (size >= 50) ? 34 : ((size <= 46) ? 28 : kIconSize);
    lv_obj_t * img = icon_image(btn, id, 0, icon_px);
    if (img != nullptr) {
        lv_obj_set_clickable(img, false);
        lv_obj_center(img);
    }
    return btn;
}

lv_obj_t * text_button(lv_obj_t * parent, const char * caption, lv_coord_t x, lv_coord_t y,
                       lv_coord_t w, lv_coord_t h, uint32_t bg_color, uint32_t text_color,
                       lv_event_cb_t cb, void * user_data) {
    lv_obj_t * btn = lv_button_create(parent);
    lv_obj_set_size(btn, w, h);
    lv_obj_set_pos(btn, x, y);
    lv_obj_set_style_radius(btn, h / 2, LV_PART_MAIN);
    lv_obj_set_style_bg_color(btn, lv_color_hex(bg_color), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(btn, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(btn, 3, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_border_color(btn, lv_color_hex(kColText), LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(btn, LV_OPA_80, LV_PART_MAIN | LV_STATE_PRESSED);
    lv_obj_set_style_shadow_width(btn, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(btn, 0, LV_PART_MAIN);
    lv_obj_set_ext_click_area(btn, 6);
    if (cb != nullptr) lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, user_data);

    lv_obj_t * label = lv_label_create(btn);
    lv_label_set_text(label, caption);
    lv_obj_set_style_text_font(label, font_small(), LV_PART_MAIN);
    lv_obj_set_style_text_color(label, lv_color_hex(text_color), LV_PART_MAIN);
    lv_obj_set_clickable(label, false);
    lv_obj_center(label);
    return btn;
}

// ---------------------------------------------------------------------------
//  Lists
// ---------------------------------------------------------------------------

void list_create(List * list, lv_obj_t * parent, lv_coord_t x, lv_coord_t y,
                 lv_coord_t w, lv_coord_t h) {
    if (list == nullptr) return;

    list->count = 0;
    for (int i = 0; i < kMaxListRows; ++i) {
        list->rows[i] = nullptr;
        list->cbs[i] = nullptr;
        list->args[i] = nullptr;
    }

    lv_obj_t * container = lv_obj_create(parent);
    lv_obj_set_size(container, w, h);
    lv_obj_set_pos(container, x, y);
    lv_obj_set_style_bg_opa(container, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_border_width(container, 0, LV_PART_MAIN);
    lv_obj_set_style_radius(container, 0, LV_PART_MAIN);
    lv_obj_set_style_pad_all(container, 0, LV_PART_MAIN);
    lv_obj_set_style_shadow_width(container, 0, LV_PART_MAIN);
    lv_obj_set_scroll_dir(container, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(container, LV_SCROLLBAR_MODE_OFF);
    // Stack the rows in a column with a small vertical gap so borders stay crisp.
    lv_obj_set_flex_flow(container, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(container, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(container, 4, LV_PART_MAIN);
    lv_obj_set_style_width(container, 4, LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_color(container, lv_color_hex(kColTrack), LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(container, LV_OPA_COVER, LV_PART_SCROLLBAR);
    lv_obj_set_style_pad_all(container, 0, LV_PART_SCROLLBAR);
    lv_obj_set_style_radius(container, 2, LV_PART_SCROLLBAR);

    list->container = container;
    list->width = w;
    list->row_height = kRowHeight;
}

void list_set_row_height(List * list, lv_coord_t row_height) {
    if (list == nullptr) return;
    list->row_height = row_height;
    for (int i = 0; i < list->count; ++i) {
        layout_row(list, list->rows[i]);
    }
}

void list_clear(List * list) {
    if (list == nullptr) return;
    for (int i = 0; i < list->count; ++i) {
        if (list->rows[i] != nullptr) {
            if (list->cbs[i] != nullptr) lv_obj_remove_event_cb(list->rows[i], list->cbs[i]);
            lv_obj_set_style_border_width(list->rows[i], 0, LV_PART_MAIN);
            lv_obj_set_hidden(list->rows[i], true);
        }
        list->cbs[i] = nullptr;
        list->args[i] = nullptr;
    }
    list->count = 0;
    if (list->container != nullptr) {
        lv_obj_scroll_to_y(list->container, 0, LV_ANIM_OFF);
    }
}

lv_obj_t * list_add(List * list, Icon id, const char * title, const char * value,
                    uint32_t value_color, lv_event_cb_t cb, void * user_data) {
    if (list == nullptr || list->container == nullptr) return nullptr;
    if (list->count >= kMaxListRows) return nullptr;

    const int index = list->count;
    lv_obj_t * row = list->rows[index];

    if (row == nullptr) {
        row = build_row(list);
        list->rows[index] = row;
    }
    else {
        if (list->cbs[index] != nullptr) lv_obj_remove_event_cb(row, list->cbs[index]);
        lv_obj_set_style_border_width(row, 0, LV_PART_MAIN);
        lv_obj_set_hidden(row, false);
    }
    layout_row(list, row);

    lv_obj_t * ico = lv_obj_get_child(row, 0);
    if (ico != nullptr) {
        const lv_image_dsc_t * dsc = icon(id);
        if (dsc != nullptr) lv_image_set_src(ico, dsc);
    }

    lv_obj_t * title_label = lv_obj_get_child(row, 1);
    if (title_label != nullptr) set_label_text_if_changed(title_label, title);

    lv_obj_t * value_label = lv_obj_get_child(row, 2);
    if (value_label != nullptr) {
        set_label_text_if_changed(value_label, value);
        lv_obj_set_style_text_color(value_label, lv_color_hex(value_color), LV_PART_MAIN);
    }

    if (cb != nullptr) lv_obj_add_event_cb(row, cb, LV_EVENT_CLICKED, user_data);
    list->cbs[index] = cb;
    list->args[index] = user_data;

    list->count = index + 1;
    return row;
}

void list_set_value(lv_obj_t * row, const char * value, uint32_t color) {
    if (row == nullptr) return;
    lv_obj_t * value_label = lv_obj_get_child(row, 2);
    if (value_label == nullptr) return;
    const bool text_changed = set_label_text_if_changed(value_label, value);
    const lv_color_t want = lv_color_hex(color);
    // Apply the colour even when the text is unchanged ("50" can go from
    // gold to red); skip the style write only when nothing differs.
    if (text_changed ||
        !lv_color_eq(lv_obj_get_style_text_color(value_label, LV_PART_MAIN), want)) {
        lv_obj_set_style_text_color(value_label, want, LV_PART_MAIN);
    }
}

void list_set_selected(List * list, int selected_index) {
    if (list == nullptr) return;
    for (int i = 0; i < list->count; ++i) {
        lv_obj_t * row = list->rows[i];
        if (row == nullptr) continue;
        lv_obj_t * title = lv_obj_get_child(row, 1);
        if (i == selected_index) {
            lv_obj_set_style_bg_color(row, lv_color_hex(kColCardHi), LV_PART_MAIN);
            lv_obj_set_style_border_color(row, lv_color_hex(kColCyan), LV_PART_MAIN);
            lv_obj_set_style_border_width(row, 3, LV_PART_MAIN);
            if (title != nullptr) {
                lv_obj_set_style_text_color(title, lv_color_hex(kColGold), LV_PART_MAIN);
            }
            lv_obj_scroll_to_view(row, LV_ANIM_OFF);
        } else {
            lv_obj_set_style_bg_color(row, lv_color_hex(kColCard), LV_PART_MAIN);
            lv_obj_set_style_border_color(row, lv_color_hex(kColTrack), LV_PART_MAIN);
            lv_obj_set_style_border_width(row, 1, LV_PART_MAIN);
            if (title != nullptr) {
                lv_obj_set_style_text_color(title, lv_color_hex(kColText), LV_PART_MAIN);
            }
        }
    }
}

// ---------------------------------------------------------------------------
//  Bars
// ---------------------------------------------------------------------------

lv_obj_t * stat_bar(lv_obj_t * parent, Icon id, lv_coord_t x, lv_coord_t y,
                    lv_coord_t w, lv_coord_t h, uint32_t fallback_color) {
    lv_obj_t * container = lv_obj_create(parent);
    lv_obj_remove_style_all(container);
    lv_obj_set_size(container, w, h);
    lv_obj_set_pos(container, x, y);
    lv_obj_set_style_bg_opa(container, LV_OPA_TRANSP, LV_PART_MAIN);
    lv_obj_set_style_pad_all(container, 0, LV_PART_MAIN);
    lv_obj_set_style_border_width(container, 0, LV_PART_MAIN);
    lv_obj_set_scrollable(container, false);
    lv_obj_set_clickable(container, false);

    lv_obj_t * ico = icon_image(container, id, 0, 20);
    if (ico != nullptr) {
        lv_obj_set_pos(ico, 0, (h - 20) / 2);
    }

    lv_obj_t * bar = lv_bar_create(container);
    lv_obj_set_size(bar, w - 24, h - 8);
    lv_obj_set_pos(bar, 24, 4);
    lv_bar_set_range(bar, 0, 100);
    lv_bar_set_value(bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, (h - 8) / 2, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(fallback_color), LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar, (h - 8) / 2, LV_PART_INDICATOR);

    return container;
}

void stat_bar_set(lv_obj_t * container, uint8_t percent) {
    if (container == nullptr) return;
    lv_obj_t * bar = lv_obj_get_child(container, 1);
    if (bar == nullptr) return;
    const uintptr_t tag = static_cast<uintptr_t>(percent) + 1u;
    const uintptr_t prev_tag = reinterpret_cast<uintptr_t>(lv_obj_get_user_data(bar));
    if (prev_tag == tag) return;
    lv_obj_set_user_data(bar, reinterpret_cast<void *>(tag));
    lv_bar_set_value(bar, percent, LV_ANIM_OFF);
    const uint32_t col = stat_color(percent);
    if (prev_tag == 0u || stat_color(static_cast<uint8_t>(prev_tag - 1u)) != col) {
        lv_obj_set_style_bg_color(bar, lv_color_hex(col), LV_PART_INDICATOR);
    }
}

lv_obj_t * progress_bar(lv_obj_t * parent, lv_coord_t x, lv_coord_t y, lv_coord_t w,
                         lv_coord_t h, uint32_t color) {
    lv_obj_t * bar = lv_bar_create(parent);
    lv_obj_set_size(bar, w, h);
    lv_obj_set_pos(bar, x, y);
    lv_bar_set_range(bar, 0, 100);
    lv_bar_set_value(bar, 0, LV_ANIM_OFF);
    lv_obj_set_style_bg_color(bar, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(bar, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(bar, h / 2, LV_PART_MAIN);
    lv_obj_set_style_bg_color(bar, lv_color_hex(color), LV_PART_INDICATOR);
    lv_obj_set_style_radius(bar, h / 2, LV_PART_INDICATOR);
    return bar;
}

void progress_bar_set(lv_obj_t * bar, uint8_t percent) {
    if (bar == nullptr) return;
    lv_bar_set_value(bar, percent, LV_ANIM_OFF);
}

// ---------------------------------------------------------------------------
//  Toast
// ---------------------------------------------------------------------------

void toast(const char * text, uint32_t color) {
    if (s_overlay == nullptr || text == nullptr) return;

    if (s_toast == nullptr) {
        s_toast = lv_label_create(s_overlay);
        lv_obj_set_style_text_font(s_toast, font_sub(), LV_PART_MAIN);
        lv_obj_set_style_text_color(s_toast, lv_color_hex(kColText), LV_PART_MAIN);
        lv_obj_set_style_text_align(s_toast, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_set_style_bg_color(s_toast, lv_color_hex(kColCard), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(s_toast, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(s_toast, 14, LV_PART_MAIN);
        lv_obj_set_style_border_color(s_toast, lv_color_hex(kColTrack), LV_PART_MAIN);
        lv_obj_set_style_border_width(s_toast, 1, LV_PART_MAIN);
        lv_obj_set_style_shadow_width(s_toast, 0, LV_PART_MAIN);
        lv_obj_set_style_pad_hor(s_toast, 10, LV_PART_MAIN);
        lv_obj_set_style_pad_ver(s_toast, 6, LV_PART_MAIN);
        lv_obj_set_width(s_toast, kToastWidth);
        lv_obj_set_clickable(s_toast, false);
        lv_obj_set_scrollable(s_toast, false);
    }

    lv_obj_set_hidden(s_toast, false);
    set_label_text_if_changed(s_toast, text);
    lv_obj_set_style_text_color(s_toast, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_opa(s_toast, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_pos(s_toast, (kScreenSize - kToastWidth) / 2, s_toast_anchor);
    lv_obj_move_to_index(s_toast, -1);
    s_toast_ms = 1700;
}

void toast_set_anchor(lv_coord_t y) {
    s_toast_anchor = y;
    if (s_toast != nullptr) {
        lv_obj_set_pos(s_toast, (kScreenSize - kToastWidth) / 2, s_toast_anchor);
    }
}

// ---------------------------------------------------------------------------
//  Particles
// ---------------------------------------------------------------------------

void particle_spawn(Icon id, uint32_t color) {
    (void)color;
    if (s_overlay == nullptr) return;

    Particle * slot = nullptr;
    for (int i = 0; i < kMaxParticles; ++i) {
        if (!s_particles[i].used) {
            slot = &s_particles[i];
            break;
        }
    }
    if (slot == nullptr) {
        slot = &s_particles[0];
        if (slot->obj != nullptr) lv_obj_delete(slot->obj);
        slot->obj = nullptr;
    }

    if (slot->obj == nullptr) {
        slot->obj = lv_obj_create(s_overlay);
        lv_obj_remove_style_all(slot->obj);
        lv_obj_set_size(slot->obj, 24, 24);
        lv_obj_set_style_bg_opa(slot->obj, LV_OPA_TRANSP, LV_PART_MAIN);
        lv_obj_set_style_pad_all(slot->obj, 0, LV_PART_MAIN);
        lv_obj_set_style_border_width(slot->obj, 0, LV_PART_MAIN);
        lv_obj_set_scrollable(slot->obj, false);
        lv_obj_set_clickable(slot->obj, false);
        lv_obj_t * img = icon_image(slot->obj, id, 0, 24);
        if (img != nullptr) {
            lv_obj_center(img);
        }
    }
    else {
        lv_obj_t * img = lv_obj_get_child(slot->obj, 0);
        if (img != nullptr) {
            const lv_image_dsc_t * dsc = icon(id);
            if (dsc != nullptr) lv_image_set_src(img, dsc);
        }
        lv_obj_set_hidden(slot->obj, false);
    }

    const uint32_t h = (++s_spawn_seq) * 2654435761u;  // Knuth hash, deterministic
    slot->x = 222.0f + (float)((h >> 8) % 80u) - 40.0f;
    slot->y = 212.0f;
    slot->vx = ((float)((h >> 16) % 30u) - 15.0f) * 0.35f;
    slot->vy = -1.35f - (float)((h >> 24) % 5u) * 0.08f;
    slot->total_ms = 1400;
    slot->life_ms = 1400;
    slot->used = true;
    // Place it now: a reused object would otherwise flash at its old
    // position until the next widgets_tick().
    lv_obj_set_pos(slot->obj, (lv_coord_t)slot->x, (lv_coord_t)slot->y);
    lv_obj_set_style_opa(slot->obj, LV_OPA_COVER, LV_PART_MAIN);
}

void particles_clear(void) {
    for (int i = 0; i < kMaxParticles; ++i) {
        if (s_particles[i].obj != nullptr) {
            lv_obj_set_hidden(s_particles[i].obj, true);
        }
        s_particles[i].used = false;
        s_particles[i].life_ms = 0;
    }
}

// ---------------------------------------------------------------------------
//  Frame updates
// ---------------------------------------------------------------------------

void widgets_init(lv_obj_t * overlay) {
    s_overlay = overlay;
    s_toast = nullptr;
    s_spawn_seq = 0;
    for (int i = 0; i < kMaxParticles; ++i) {
        s_particles[i] = Particle();
    }
}

void widgets_tick(uint32_t dt_ms) {
    if (s_toast != nullptr && s_toast_ms > 0) {
        s_toast_ms = (s_toast_ms > dt_ms) ? (s_toast_ms - dt_ms) : 0;
        if (s_toast_ms == 0) {
            lv_obj_set_hidden(s_toast, true);
        }
        else if (s_toast_ms < 400) {
            lv_opa_t opa = (lv_opa_t)((s_toast_ms * 255u) / 400u);
            lv_obj_set_style_opa(s_toast, opa, LV_PART_MAIN);
        }
    }

    for (int i = 0; i < kMaxParticles; ++i) {
        Particle * p = &s_particles[i];
        if (!p->used || p->obj == nullptr) continue;

        p->life_ms = (p->life_ms > dt_ms) ? (p->life_ms - dt_ms) : 0;
        if (p->life_ms == 0) {
            lv_obj_set_hidden(p->obj, true);
            p->used = false;
            continue;
        }

        const float step = (float)dt_ms * 0.06f;
        p->x += p->vx * step;
        p->y += p->vy * step;
        p->vy += 0.012f * step;

        lv_obj_set_pos(p->obj, (lv_coord_t)p->x, (lv_coord_t)p->y);

        if (p->life_ms < 500) {
            lv_obj_set_style_opa(p->obj, (lv_opa_t)((p->life_ms * 255u) / 500u), LV_PART_MAIN);
        }
    }
}

}  // namespace ui
}  // namespace stopwatch
