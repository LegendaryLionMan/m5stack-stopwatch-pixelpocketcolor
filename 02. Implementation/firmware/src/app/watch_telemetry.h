#pragma once

#include <stddef.h>
#include <stdint.h>

#include <ArduinoJson.h>

namespace app {

/**
 * Device-side power and convenience settings shared between the native test
 * runner, NVS persistence, and the USB Web Serial configuration console.
 */
struct DeviceConfig {
    uint16_t aod_timeout_s = 25;     ///< Seconds of idle before AOD dim (0 = never)
    uint16_t sleep_timeout_s = 90;   ///< Seconds of idle before screen/light sleep
    bool tilt_wake_enabled = true;   ///< Raise-to-wake via BMI270 wrist pitch
    bool quiet_hours_enabled = true; ///< Suppress non-urgent audio from 22:00..06:59
};

void clamp_config(DeviceConfig & cfg);
bool is_quiet_hour(uint8_t hour);

/// Apply a JSON patch to `cfg`.  Returns true when `cfg` changed (including
/// clamp_config() adjustments).  A patch holding a value of the wrong type is
/// rejected whole: `cfg` is untouched and `*invalid` (if given) is set.
bool parse_config_patch(JsonObjectConst obj, DeviceConfig & cfg, bool * invalid = nullptr);
void write_config_json(const DeviceConfig & cfg, JsonObject obj);

/// True when `payload` is exactly one JSON object, optionally surrounded by
/// whitespace.  deserializeJson() stops at the end of the first value and
/// ignores what follows, so `{"a":1}junk` or two objects on one line would
/// otherwise be applied as if valid.  Only the framing is checked here.
bool is_single_json_object(const char * payload);

/// Parse a command payload that must be a single JSON object.
bool parse_object_payload(const char * payload, JsonDocument & doc);

/**
 * Zero-allocation ring buffer retaining the most recent diagnostic log lines
 * so USB serial inspection can retrieve recent boot/power/game events on demand.
 */
class LogRing {
public:
    static constexpr size_t kCapacity = 24;
    static constexpr size_t kLineBytes = 96;

    struct Entry {
        uint32_t ts_ms = 0;
        char msg[kLineBytes] = {};
    };

    void clear();
    void push(uint32_t ts_ms, const char * msg);
    void pushf(uint32_t ts_ms, const char * fmt, ...);

    size_t count() const { return count_; }
    const Entry & at(size_t index) const;

private:
    Entry entries_[kCapacity] = {};
    size_t head_ = 0;
    size_t count_ = 0;
};

void write_logs_json(const LogRing & ring, JsonArray arr);

}  // namespace app
