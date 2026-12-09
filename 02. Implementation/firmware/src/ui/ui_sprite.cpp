// ---------------------------------------------------------------------------
//  ui_sprite.cpp — manual 5x nearest-neighbour sprite upscaler.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#include "ui/ui_sprite.h"

#include <stdlib.h>
#include <string.h>

#include "game/game.h"
#include "ui/ui_theme.h"

namespace stopwatch {
namespace ui {
namespace {

constexpr int kSrcEdge = 32;                               // engine sprite edge
constexpr int kScale = 5;                                  // integer pixel scale
constexpr int kDstEdge = kSpriteEdge;                      // 160
constexpr int kRgbStride = kDstEdge * 2;                   // RGB565 bytes per row
constexpr int kAlphaStride = kDstEdge;                     // A8 bytes per row
constexpr int kRgbBytes = kRgbStride * kDstEdge;           // 51,200 bytes
constexpr int kAlphaBytes = kAlphaStride * kDstEdge;       // 25,600 bytes
constexpr int kDstBytes = kRgbBytes + kAlphaBytes;         // 76,800 bytes planar RGB565A8

uint8_t * s_pixels = nullptr;
lv_image_dsc_t s_desc = {};

/// Several screens show the pet at the same time (the live stage and the
/// evolution cinematic), so a small registry of widgets shares the one
/// frame buffer.
constexpr int kMaxSpriteWidgets = 4;
lv_obj_t * s_widgets[kMaxSpriteWidgets] = {nullptr};
int s_widget_count = 0;

/// Expand one row of 32 ARGB8888 pixels into planar RGB565 + A8 at 5x scale.
WATCH_HOT_FN void upscale_sprite_5x(const uint32_t * src, uint8_t * dst) {
    uint8_t * rgb_plane = dst;
    uint8_t * alpha_plane = dst + kRgbBytes;

    uint16_t rgb_row[kDstEdge];
    uint8_t alpha_row[kDstEdge];

    for (int y = 0; y < kSrcEdge; ++y) {
        const uint32_t * src_row = src + y * kSrcEdge;

        for (int x = 0; x < kSrcEdge; ++x) {
            const uint32_t v = src_row[x];
            const uint32_t b = v & 0xFFu;
            const uint32_t g = (v >> 8) & 0xFFu;
            const uint32_t r = (v >> 16) & 0xFFu;
            const uint8_t a = static_cast<uint8_t>((v >> 24) & 0xFFu);

            const uint16_t c565 = static_cast<uint16_t>(
                ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
            const int dst_x = x * kScale;
            for (int rep = 0; rep < kScale; ++rep) {
                rgb_row[dst_x + rep] = c565;
                alpha_row[dst_x + rep] = a;
            }
        }

        uint8_t * dst_rgb = rgb_plane + y * kScale * kRgbStride;
        uint8_t * dst_alpha = alpha_plane + y * kScale * kAlphaStride;
        for (int rep = 0; rep < kScale; ++rep) {
            memcpy(dst_rgb, rgb_row, kRgbStride);
            memcpy(dst_alpha, alpha_row, kAlphaStride);
            dst_rgb += kRgbStride;
            dst_alpha += kAlphaStride;
        }
    }
}

}  // namespace

lv_obj_t * sprite_create(lv_obj_t * parent) {
    if (s_pixels == nullptr) {
        s_pixels = static_cast<uint8_t *>(malloc(kDstBytes));
        if (s_pixels == nullptr) return nullptr;
        memset(s_pixels, 0, kDstBytes);

        s_desc.header.magic = LV_IMAGE_HEADER_MAGIC;
        s_desc.header.cf = LV_COLOR_FORMAT_RGB565A8;
        s_desc.header.flags = 0;
        s_desc.header.w = kDstEdge;
        s_desc.header.h = kDstEdge;
        s_desc.header.stride = kRgbStride;
        s_desc.header.reserved_2 = 0;
        s_desc.data_size = kDstBytes;
        s_desc.data = s_pixels;
    }

    if (s_widget_count >= kMaxSpriteWidgets) return nullptr;

    lv_obj_t * widget = lv_image_create(parent);
    lv_image_set_src(widget, &s_desc);
    lv_image_set_antialias(widget, false);
    lv_obj_set_size(widget, kDstEdge, kDstEdge);
    lv_obj_set_style_image_opa(widget, LV_OPA_COVER, LV_PART_MAIN);

    s_widgets[s_widget_count++] = widget;

    sprite_refresh();
    return widget;
}

lv_obj_t * sprite_widget(void) {
    return (s_widget_count > 0) ? s_widgets[0] : nullptr;
}

void sprite_refresh(void) {
    if (s_widget_count == 0 || s_pixels == nullptr) return;

    const uint32_t * src = game::sprite_pixels();
    if (src == nullptr) return;

    upscale_sprite_5x(src, s_pixels);

    // Variable image sources are aliased by LVGL (no cache), so mutating the
    // buffer in place is enough to make the new frame appear.
    for (int i = 0; i < s_widget_count; ++i) {
        if (s_widgets[i] != nullptr) lv_obj_invalidate(s_widgets[i]);
    }
}

void sprite_destroy(void) {
    // Delete the widgets first: they alias s_desc / s_pixels.
    for (int i = 0; i < kMaxSpriteWidgets; ++i) {
        if (s_widgets[i] != nullptr) lv_obj_delete(s_widgets[i]);
        s_widgets[i] = nullptr;
    }
    s_widget_count = 0;
    if (s_pixels != nullptr) {
        free(s_pixels);
        s_pixels = nullptr;
    }
    s_desc = lv_image_dsc_t();
}

}  // namespace ui
}  // namespace stopwatch
