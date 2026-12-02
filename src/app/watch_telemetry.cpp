#include "app/watch_telemetry.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

namespace app {

void clamp_config(DeviceConfig & cfg) {
    if (cfg.aod_timeout_s != 0 && cfg.aod_timeout_s < 5) {
        cfg.aod_timeout_s = 5;
    } else if (cfg.aod_timeout_s > 300) {
        cfg.aod_timeout_s = 300;
    }

    if (cfg.sleep_timeout_s < 15) {
        cfg.sleep_timeout_s = 15;
    } else if (cfg.sleep_timeout_s > 600) {
        cfg.sleep_timeout_s = 600;
    }

    if (cfg.aod_timeout_s > 0 && cfg.sleep_timeout_s < cfg.aod_timeout_s + 5) {
        cfg.sleep_timeout_s = static_cast<uint16_t>(cfg.aod_timeout_s + 5);
    }
}

bool is_quiet_hour(uint8_t hour) {
    return hour >= 22u || hour < 7u;
}

bool parse_config_patch(JsonObjectConst obj, DeviceConfig & cfg) {
    bool changed = false;

    if (obj["aod_timeout_s"].is<int>()) {
        const int v = obj["aod_timeout_s"].as<int>();
        const uint16_t clamped = static_cast<uint16_t>(v < 0 ? 0 : (v > 300 ? 300 : v));
        if (cfg.aod_timeout_s != clamped) {
            cfg.aod_timeout_s = clamped;
            changed = true;
        }
    }
    if (obj["sleep_timeout_s"].is<int>()) {
        const int v = obj["sleep_timeout_s"].as<int>();
        const uint16_t clamped = static_cast<uint16_t>(v < 15 ? 15 : (v > 600 ? 600 : v));
        if (cfg.sleep_timeout_s != clamped) {
            cfg.sleep_timeout_s = clamped;
            changed = true;
        }
    }
    if (obj["tilt_wake_enabled"].is<bool>()) {
        const bool v = obj["tilt_wake_enabled"].as<bool>();
        if (cfg.tilt_wake_enabled != v) {
            cfg.tilt_wake_enabled = v;
            changed = true;
        }
    }
    if (obj["quiet_hours_enabled"].is<bool>()) {
        const bool v = obj["quiet_hours_enabled"].as<bool>();
        if (cfg.quiet_hours_enabled != v) {
            cfg.quiet_hours_enabled = v;
            changed = true;
        }
    }

    clamp_config(cfg);
    return changed;
}

void write_config_json(const DeviceConfig & cfg, JsonObject obj) {
    obj["aod_timeout_s"] = cfg.aod_timeout_s;
    obj["sleep_timeout_s"] = cfg.sleep_timeout_s;
    obj["tilt_wake_enabled"] = cfg.tilt_wake_enabled;
    obj["quiet_hours_enabled"] = cfg.quiet_hours_enabled;
}

void LogRing::clear() {
    head_ = 0;
    count_ = 0;
}

void LogRing::push(uint32_t ts_ms, const char * msg) {
    if (!msg) return;
    Entry & dst = entries_[head_];
    dst.ts_ms = ts_ms;
    strncpy(dst.msg, msg, kLineBytes - 1);
    dst.msg[kLineBytes - 1] = '\0';

    head_ = (head_ + 1) % kCapacity;
    if (count_ < kCapacity) {
        ++count_;
    }
}

void LogRing::pushf(uint32_t ts_ms, const char * fmt, ...) {
    if (!fmt) return;
    char buf[kLineBytes];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    push(ts_ms, buf);
}

const LogRing::Entry & LogRing::at(size_t index) const {
    if (count_ == 0 || index >= count_) {
        static const Entry kEmpty{};
        return kEmpty;
    }
    const size_t oldest = (head_ + kCapacity - count_) % kCapacity;
    return entries_[(oldest + index) % kCapacity];
}

void write_logs_json(const LogRing & ring, JsonArray arr) {
    for (size_t i = 0; i < ring.count(); ++i) {
        const LogRing::Entry & entry = ring.at(i);
        JsonObject item = arr.add<JsonObject>();
        item["ts"] = entry.ts_ms;
        item["msg"] = entry.msg;
    }
}

}  // namespace app
