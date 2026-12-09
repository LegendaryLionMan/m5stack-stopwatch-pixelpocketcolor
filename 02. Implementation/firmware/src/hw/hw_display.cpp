// ---------------------------------------------------------------------------
//  hw_display.cpp — M5Unified display / touch glue for the M5Stack StopWatch
//
//  Hardware rules honoured here:
//    * M5IOE1 power rails (gpio4/5/8) brought up before M5.begin()
//    * M5Unified + M5GFX only (no standalone M5PM1 / M5IOE1 libraries)
//    * OPI PSRAM is mandatory (board_build.arduino.memory_type = qio_opi)
// ---------------------------------------------------------------------------
#include "hw_display.h"

#include <Arduino.h>
#include <M5Unified.h>
#include <driver/gpio.h>
#include <esp_heap_caps.h>
#if STOPWATCH_BENCH
#include <esp_timer.h>
#endif
#include <lvgl.h>
#include <utility/M5IOE1_Class.hpp>

#include "perf_bench.h"

namespace stopwatch {
namespace hw {
namespace {

/// Number of scan lines kept in each PSRAM draw buffer.
constexpr int kBufferLines = 48;
constexpr uint8_t kExpanderProbeAttempts = 20;
constexpr uint32_t kExpanderProbeDelayMs = 50;

lv_display_t * s_display = nullptr;
lv_indev_t * s_touch = nullptr;
lv_color_t * s_buf1 = nullptr;
lv_color_t * s_buf2 = nullptr;
bool s_flush_logged = false;
DisplayDiag s_diag{};

void flush_cb(lv_display_t * disp, const lv_area_t * area, uint8_t * px_map) {
#if STOPWATCH_BENCH
    const int64_t t0 = esp_timer_get_time();
#endif
    const int32_t w = area->x2 - area->x1 + 1;
    const int32_t h = area->y2 - area->y1 + 1;
    const uint32_t px_count = (w > 0 && h > 0)
        ? static_cast<uint32_t>(w) * static_cast<uint32_t>(h)
        : 0u;
    const uint16_t * px16 = reinterpret_cast<const uint16_t *>(px_map);
    if (px_count > 0u && s_diag.first_nonzero_rgb == 0u) {
        const uint16_t samples[3] = {
            px16[0],
            px16[px_count / 2u],
            px16[px_count - 1u]
        };
        for (uint16_t px : samples) {
            if (px != 0u) {
                s_diag.first_nonzero_rgb = px;
                break;
            }
        }
    }
    ++s_diag.flush_count;
    s_diag.flush_pixels += px_count;
    s_diag.last_nonzero_px = px_count;
    s_diag.last_x1 = static_cast<int16_t>(area->x1);
    s_diag.last_y1 = static_cast<int16_t>(area->y1);
    s_diag.last_x2 = static_cast<int16_t>(area->x2);
    s_diag.last_y2 = static_cast<int16_t>(area->y2);

    auto * panel = M5.Display.panel();
    auto * bus = (panel != nullptr) ? panel->getBus() : nullptr;
    if (bus != nullptr) {
        bus->beginTransaction();
    }

    M5.Display.pushImage(area->x1, area->y1, w, h,
                         reinterpret_cast<const lgfx::rgb565_t *>(px_map));
    if (bus != nullptr) {
        bus->wait();
        gpio_set_level(GPIO_NUM_39, 1);
        bus->endTransaction();
    }
#if STOPWATCH_BENCH
    stopwatch::bench::record_flush(
        static_cast<uint32_t>(esp_timer_get_time() - t0),
        static_cast<uint32_t>(w) * static_cast<uint32_t>(h),
        lv_display_flush_is_last(disp));
#endif
    if (!s_flush_logged) {
        Serial.println("First LVGL flush reached the StopWatch display.");
        s_flush_logged = true;
    }
    lv_display_flush_ready(disp);
}

void touch_cb(lv_indev_t * indev, lv_indev_data_t * data) {
    LV_UNUSED(indev);

    const auto & detail = M5.Touch.getDetail();
    if (detail.isPressed()) {
        data->point.x = detail.x;
        data->point.y = detail.y;
        data->state = LV_INDEV_STATE_PRESSED;
        ++s_diag.touch_events;
        s_diag.last_touch_x = detail.x;
        s_diag.last_touch_y = detail.y;
    } else {
        data->state = LV_INDEV_STATE_RELEASED;
    }
}

lv_color_t * alloc_buffer(size_t bytes) {
    void * ptr = heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (ptr == nullptr) {
        ptr = heap_caps_malloc(bytes, MALLOC_CAP_8BIT);
    }
    return static_cast<lv_color_t *>(ptr);
}

bool enable_panel_power(m5::M5IOE1_Class & expander) {
    const uint8_t panel_pins[] = {
        m5::M5IOE1_Class::gpio4,
        m5::M5IOE1_Class::gpio5,
        m5::M5IOE1_Class::gpio8
    };
    for (uint8_t pin : panel_pins) {
        if (!expander.setHighImpedance(pin, false) ||
            !expander.setDirection(pin, true) ||
            !expander.digitalWrite(pin, true)) {
            Serial.printf("Could not enable StopWatch display GPIO %u.\n",
                          static_cast<unsigned>(pin));
            return false;
        }
    }
    return true;
}

bool prepare_panel_power() {
    delay(100);
    if (!m5::In_I2C.begin(I2C_NUM_0, 47, 48)) {
        Serial.println("Could not start the StopWatch internal I2C bus.");
        return false;
    }

    m5::M5IOE1_Class primary;
    m5::M5IOE1_Class secondary(0x6F);
    for (uint8_t attempt = 1; attempt <= kExpanderProbeAttempts; ++attempt) {
        if (primary.begin()) {
            s_diag.expander_addr = 0x4F;
            Serial.printf("Found primary StopWatch IO expander on probe %u.\n",
                          static_cast<unsigned>(attempt));
            return enable_panel_power(primary);
        }
        if (secondary.begin()) {
            s_diag.expander_addr = 0x6F;
            Serial.printf("Found secondary StopWatch IO expander on probe %u.\n",
                          static_cast<unsigned>(attempt));
            return enable_panel_power(secondary);
        }
        if (attempt < kExpanderProbeAttempts) delay(kExpanderProbeDelayMs);
    }
    Serial.println("Could not find the StopWatch IO expander after retries.");
    return false;
}

}  // namespace

// ---------------------------------------------------------------------------
bool begin(void) {
    if (!prepare_panel_power()) {
        return false;
    }
    delay(50);

    auto cfg = M5.config();
    M5.begin(cfg);

    const int width = M5.Display.width();
    const int height = M5.Display.height();
    Serial.printf("StopWatch display: board=%u, panel=%d x %d\n",
                  static_cast<unsigned>(M5.getBoard()), width, height);
    if (width <= 0 || height <= 0) {
        return false;
    }

    lv_init();
    // Note: lv_tick_inc() is driven explicitly once per loop in main_esp32.cpp
    // so there is only one monotonic LVGL timebase.

    const size_t bytes = sizeof(lv_color_t) * static_cast<size_t>(width) * kBufferLines;

    s_buf1 = alloc_buffer(bytes);
    s_buf2 = alloc_buffer(bytes);
    if (s_buf1 == nullptr || s_buf2 == nullptr) {
        return false;
    }

    s_display = lv_display_create(width, height);
    if (s_display == nullptr) {
        return false;
    }
    lv_display_set_buffers(s_display, s_buf1, s_buf2, static_cast<uint32_t>(bytes),
                           LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(s_display, flush_cb);

    s_touch = lv_indev_create();
    if (s_touch == nullptr) {
        return false;
    }
    lv_indev_set_type(s_touch, LV_INDEV_TYPE_POINTER);
    lv_indev_set_display(s_touch, s_display);
    lv_indev_set_read_cb(s_touch, touch_cb);

    M5.Display.setBrightness(160);
    if (auto * panel = M5.Display.panel()) {
        if (auto * bus = panel->getBus()) {
            bus->wait();
            gpio_set_level(GPIO_NUM_39, 1);
        }
    }

    return true;
}

void poll(void) {
    M5.update();
}

int panel_width(void) {
    return M5.Display.width();
}

int panel_height(void) {
    return M5.Display.height();
}

void get_display_diag(DisplayDiag * out) {
    if (out != nullptr) {
        *out = s_diag;
    }
}

}  // namespace hw
}  // namespace stopwatch
