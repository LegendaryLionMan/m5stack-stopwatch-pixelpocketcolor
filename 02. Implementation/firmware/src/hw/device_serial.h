#pragma once

#include <stdint.h>

#include "app/watch_telemetry.h"
#include "hw/device_power.h"
#include "hw/device_storage.h"

namespace stopwatch {
namespace hw {

struct SerialRuntimeContext {
    app::DeviceConfig * config = nullptr;
    app::LogRing * logs = nullptr;
    const PowerState * power = nullptr;
    const BootHealth * boot_health = nullptr;
    const char * reset_reason = nullptr;
    uint32_t step_count = 0;
    uint8_t time_hour = 12;
    uint8_t time_minute = 0;
    bool time_valid = false;
    bool aod_active = false;
    bool imu_available = false;
};

struct SerialPollResult {
    bool wake_requested = false;
    bool config_changed = false;
    bool time_updated = false;
    bool save_dirty = false;
    bool bench_mode_changed = false;
    bool bench_active = false;
    bool exit_aod_requested = false;
};

SerialPollResult poll_serial(const SerialRuntimeContext & ctx);

}  // namespace hw
}  // namespace stopwatch
