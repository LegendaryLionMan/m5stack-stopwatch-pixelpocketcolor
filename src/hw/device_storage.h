#pragma once

#include <esp_system.h>
#include <stdint.h>

#include "app/watch_telemetry.h"

namespace stopwatch {
namespace hw {

struct BootHealth {
    uint8_t boot_strikes = 0;
    bool safe_mode = false;
    bool coredump_present = false;
    char coredump_summary[64] = {};
};

BootHealth begin_boot_health(esp_reset_reason_t reason);
void mark_boot_healthy();
void reset_boot_strikes();
bool erase_coredump();

bool load_device_config(app::DeviceConfig * out);
bool save_device_config(const app::DeviceConfig & cfg);

}  // namespace hw
}  // namespace stopwatch
