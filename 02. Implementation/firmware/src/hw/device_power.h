#pragma once

#include <stdint.h>

namespace stopwatch {
namespace hw {

enum class WakeCause : uint8_t {
    None = 0,
    Button = 1,
    Timer = 2,
};

struct PowerState {
    bool battery_valid = false;
    uint8_t battery_percent = 100;
    bool battery_charging = false;
    uint16_t battery_mv = 0;
    uint16_t vbus_mv = 0;
    uint16_t free_dram_kb = 0;
    uint16_t free_psram_kb = 0;
    uint16_t stack_hwm_words = 0;
    uint16_t cpu_mhz = 240;
};

void sample_power_and_memory(PowerState * state);
void set_cpu_mhz(uint32_t mhz);

/// Sleep the AMOLED + ESP32-S3 when running on battery only (never sleeps when
/// USB VBUS is attached so Web Serial / COM port stays online).
WakeCause enter_battery_light_sleep(uint8_t restore_brightness_raw,
                                    uint32_t wake_timer_seconds = 0);

}  // namespace hw
}  // namespace stopwatch
