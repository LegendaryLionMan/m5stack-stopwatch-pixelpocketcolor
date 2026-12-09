// ---------------------------------------------------------------------------
//  ui_background.cpp — manual 2x nearest-neighbour background upscaler.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#include "ui/ui_background.h"

#include <stdlib.h>
#include <string.h>

#include "ui/ui_theme.h"

namespace stopwatch {
namespace ui {
namespace {

constexpr int kSrcEdge = 234;
constexpr int kDstEdge = 468;
constexpr int kDstStride = kDstEdge * 2;   // RGB565

uint8_t * s_pixels = nullptr;
lv_image_dsc_t s_desc = {};
lv_obj_t * s_widget = nullptr;

WATCH_HOT_FN void upscale_bg_2x(const uint8_t * src_px, int src_stride, uint8_t * dst_px) {
    for (int y = 0; y < kSrcEdge; ++y) {
        const uint16_t * srow = reinterpret_cast<const uint16_t *>(src_px + y * src_stride);
        uint8_t * drow0 = dst_px + (y * 2) * kDstStride;
        uint32_t * dwords = reinterpret_cast<uint32_t *>(drow0);

        for (int x = 0; x < kSrcEdge; ++x) {
            const uint32_t px = srow[x];
            dwords[x] = px | (px << 16);
        }

        memcpy(drow0 + kDstStride, drow0, kDstStride);
    }
}

}  // namespace

lv_obj_t * background_create(lv_obj_t * parent) {
    if (s_pixels == nullptr) {
        s_pixels = static_cast<uint8_t *>(malloc(kBackgroundBytes));
        if (s_pixels == nullptr) return nullptr;
    }

    s_desc.header.magic = LV_IMAGE_HEADER_MAGIC;
    s_desc.header.cf = LV_COLOR_FORMAT_RGB565;
    s_desc.header.flags = 0;
    s_desc.header.w = kDstEdge;
    s_desc.header.h = kDstEdge;
    s_desc.header.stride = kDstStride;
    s_desc.header.reserved_2 = 0;
    s_desc.data_size = kBackgroundBytes;
    s_desc.data = s_pixels;

    s_widget = lv_image_create(parent);
    lv_image_set_src(s_widget, &s_desc);
    lv_image_set_antialias(s_widget, false);
    lv_obj_set_size(s_widget, kDstEdge, kDstEdge);

    background_set(assets::Bg::Day);
    return s_widget;
}

void background_set(assets::Bg which) {
    if (s_widget == nullptr || s_pixels == nullptr) return;

    const lv_image_dsc_t * src = static_cast<const lv_image_dsc_t *>(assets::bg(which));
    if (src == nullptr || src->data == nullptr) return;

    upscale_bg_2x(src->data, static_cast<int>(src->header.stride), s_pixels);

    // Variable image sources are aliased by LVGL, so rewriting the buffer
    // in place and invalidating the widget is enough.
    lv_obj_invalidate(s_widget);
}

lv_obj_t * background_widget(void) { return s_widget; }

void background_destroy(void) {
    // Delete the widget first: it aliases s_desc / s_pixels, so freeing the
    // buffer under a live widget would be a use-after-free on the next draw.
    if (s_widget != nullptr) lv_obj_delete(s_widget);
    s_widget = nullptr;
    if (s_pixels != nullptr) {
        free(s_pixels);
        s_pixels = nullptr;
    }
    s_desc = lv_image_dsc_t();
}

}  // namespace ui
}  // namespace stopwatch
