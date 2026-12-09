#include "hw/device_storage.h"

#include <Arduino.h>
#include <Preferences.h>
#include <esp_core_dump.h>
#include <stdio.h>

namespace stopwatch {
namespace hw {
namespace {

constexpr const char * kBootNs = "pp_boot";
constexpr const char * kCfgNs = "pp_cfg";
constexpr uint8_t kSafeModeStrikeThreshold = 3;

bool s_boot_marked_healthy = false;
uint8_t s_strikes = 0;

bool is_crash_reset(esp_reset_reason_t reason) {
    return reason == ESP_RST_PANIC || reason == ESP_RST_INT_WDT ||
           reason == ESP_RST_TASK_WDT || reason == ESP_RST_WDT;
}

}  // namespace

BootHealth begin_boot_health(esp_reset_reason_t reason) {
    BootHealth health{};
    s_boot_marked_healthy = false;

    Preferences prefs;
    if (prefs.begin(kBootNs, false)) {
        s_strikes = prefs.getUChar("strikes", 0);
        if (is_crash_reset(reason)) {
            if (s_strikes < 250) ++s_strikes;
            prefs.putUChar("strikes", s_strikes);
        } else if (reason == ESP_RST_POWERON || reason == ESP_RST_EXT) {
            s_strikes = 0;
            prefs.putUChar("strikes", 0);
        }
        prefs.end();
    }

    health.boot_strikes = s_strikes;
    health.safe_mode = (s_strikes >= kSafeModeStrikeThreshold);

    if (esp_core_dump_image_check() == ESP_OK) {
        health.coredump_present = true;
        esp_core_dump_summary_t summary{};
        if (esp_core_dump_get_summary(&summary) == ESP_OK) {
            snprintf(health.coredump_summary, sizeof(health.coredump_summary),
                     "task=%s pc=0x%08lx",
                     summary.exc_task,
                     static_cast<unsigned long>(summary.exc_pc));
        } else {
            snprintf(health.coredump_summary, sizeof(health.coredump_summary),
                     "%s", "coredump stored in flash");
        }
    }
    return health;
}

void mark_boot_healthy() {
    if (s_boot_marked_healthy) return;
    s_boot_marked_healthy = true;
    if (s_strikes == 0) return;
    s_strikes = 0;
    Preferences prefs;
    if (prefs.begin(kBootNs, false)) {
        prefs.putUChar("strikes", 0);
        prefs.end();
    }
}

void reset_boot_strikes() {
    s_strikes = 0;
    Preferences prefs;
    if (prefs.begin(kBootNs, false)) {
        prefs.putUChar("strikes", 0);
        prefs.end();
    }
}

bool erase_coredump() {
    return esp_core_dump_image_erase() == ESP_OK;
}

bool load_device_config(app::DeviceConfig * out) {
    if (out == nullptr) return false;
    *out = app::DeviceConfig{};

    Preferences prefs;
    if (!prefs.begin(kCfgNs, true)) {
        return false;
    }
    out->aod_timeout_s = prefs.getUShort("aod_s", out->aod_timeout_s);
    out->sleep_timeout_s = prefs.getUShort("sleep_s", out->sleep_timeout_s);
    out->tilt_wake_enabled = prefs.getBool("tilt_wake", out->tilt_wake_enabled);
    out->quiet_hours_enabled = prefs.getBool("quiet_hrs", out->quiet_hours_enabled);
    prefs.end();

    app::clamp_config(*out);
    return true;
}

bool save_device_config(const app::DeviceConfig & cfg) {
    app::DeviceConfig clamped = cfg;
    app::clamp_config(clamped);

    Preferences prefs;
    if (!prefs.begin(kCfgNs, false)) {
        return false;
    }
    prefs.putUShort("aod_s", clamped.aod_timeout_s);
    prefs.putUShort("sleep_s", clamped.sleep_timeout_s);
    prefs.putBool("tilt_wake", clamped.tilt_wake_enabled);
    prefs.putBool("quiet_hrs", clamped.quiet_hours_enabled);
    prefs.end();
    return true;
}

}  // namespace hw
}  // namespace stopwatch
