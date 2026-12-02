#pragma once

#include <stdint.h>

namespace app {

enum class ButtonId : uint8_t {
    UpperRight = 0,
    LowerRight = 1,
    Power = 2,
};

enum class ButtonEvent : uint8_t {
    Press = 0,
    ShortRelease = 1,
    LongHold = 2,
    HoldEnd = 3,
};

struct AppContext {
    uint32_t now_ms = 0;
    uint32_t step_count = 0;
    uint8_t battery_pct = 100;
    bool usb_power = false;
    bool aod_active = false;
};

/**
 * Pure platform-agnostic interface mirrored from the StopWatch reference template.
 * Allows state/logic modules to decouple cleanly from LVGL, SDL2, and ESP32 HALs.
 */
class WatchApp {
public:
    virtual ~WatchApp() = default;
    virtual const char * name() const = 0;
    virtual void on_start(const AppContext & ctx) = 0;
    virtual void on_tick(const AppContext & ctx, uint32_t dt_ms) = 0;
    virtual void on_button(ButtonId btn, ButtonEvent ev, const AppContext & ctx) = 0;
};

}  // namespace app
