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

namespace {

/// Read a timeout in seconds.  Any JSON number is accepted (3000000000 or
/// 25.5 used to be dropped silently by is<int>()) and clamped to [lo, hi].
/// Returns false when the key is present but not a number.
bool read_seconds(JsonObjectConst obj, const char * key, long lo, long hi,
                  bool * present, uint16_t * out) {
    const JsonVariantConst v = obj[key];
    *present = !v.isNull();
    if (!*present) return true;
    if (!v.is<double>()) return false;
    double d = v.as<double>();
    if (!(d == d)) return false;  // NaN
    if (d < static_cast<double>(lo)) d = static_cast<double>(lo);
    if (d > static_cast<double>(hi)) d = static_cast<double>(hi);
    *out = static_cast<uint16_t>(d + 0.5);
    return true;
}

/// Read a flag: true / false, or the integers 0 / 1.
bool read_flag(JsonObjectConst obj, const char * key, bool * present, bool * out) {
    const JsonVariantConst v = obj[key];
    *present = !v.isNull();
    if (!*present) return true;
    if (v.is<bool>()) {
        *out = v.as<bool>();
        return true;
    }
    if (v.is<int>() && (v.as<int>() == 0 || v.as<int>() == 1)) {
        *out = v.as<int>() == 1;
        return true;
    }
    return false;
}

bool same_config(const DeviceConfig & a, const DeviceConfig & b) {
    return a.aod_timeout_s == b.aod_timeout_s && a.sleep_timeout_s == b.sleep_timeout_s &&
           a.tilt_wake_enabled == b.tilt_wake_enabled &&
           a.quiet_hours_enabled == b.quiet_hours_enabled;
}

}  // namespace

namespace {
bool is_json_space(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}
}  // namespace

bool is_single_json_object(const char * payload) {
    if (payload == nullptr) return false;
    const char * p = payload;
    while (is_json_space(*p)) ++p;
    if (*p != '{') return false;
    int depth = 0;
    bool in_string = false;
    bool escaped = false;
    for (; *p != '\0'; ++p) {
        const char c = *p;
        if (in_string) {
            if (escaped) {
                escaped = false;
            } else if (c == '\\') {
                escaped = true;
            } else if (c == '"') {
                in_string = false;
            }
            continue;
        }
        if (c == '"') {
            in_string = true;
        } else if (c == '{' || c == '[') {
            ++depth;
        } else if (c == '}' || c == ']') {
            if (--depth == 0) {
                ++p;
                break;
            }
            if (depth < 0) return false;
        }
    }
    if (depth != 0) return false;
    while (is_json_space(*p)) ++p;
    return *p == '\0';
}

bool parse_object_payload(const char * payload, JsonDocument & doc) {
    if (!is_single_json_object(payload)) return false;
    return !deserializeJson(doc, payload) && doc.is<JsonObjectConst>();
}

bool parse_config_patch(JsonObjectConst obj, DeviceConfig & cfg, bool * invalid) {
    if (invalid != nullptr) *invalid = false;

    // Validate everything into a copy first: a patch with one bad value is
    // rejected whole instead of being half applied.
    DeviceConfig next = cfg;
    bool present = false;
    bool ok = true;
    uint16_t seconds = 0;
    bool flag = false;

    seconds = next.aod_timeout_s;
    ok = read_seconds(obj, "aod_timeout_s", 0, 300, &present, &seconds) && ok;
    if (present) next.aod_timeout_s = seconds;

    seconds = next.sleep_timeout_s;
    ok = read_seconds(obj, "sleep_timeout_s", 15, 600, &present, &seconds) && ok;
    if (present) next.sleep_timeout_s = seconds;

    flag = next.tilt_wake_enabled;
    ok = read_flag(obj, "tilt_wake_enabled", &present, &flag) && ok;
    if (present) next.tilt_wake_enabled = flag;

    flag = next.quiet_hours_enabled;
    ok = read_flag(obj, "quiet_hours_enabled", &present, &flag) && ok;
    if (present) next.quiet_hours_enabled = flag;

    if (!ok) {
        if (invalid != nullptr) *invalid = true;
        return false;
    }

    clamp_config(next);
    // "changed" covers clamp_config() too (it can rewrite sleep_timeout_s),
    // so the caller persists exactly what is now in RAM.
    const bool changed = !same_config(next, cfg);
    cfg = next;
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
        // Pass a pointer, not the char array: ArduinoJson stores a const
        // char[N] as a static (linked) string, which would alias the mutable
        // ring buffer instead of copying the message.
        item["msg"] = static_cast<const char *>(entry.msg);
    }
}

}  // namespace app
