// ---------------------------------------------------------------------------
//  hw_esp32.cpp — M5Stack StopWatch device HAL.
//
//  Board: ESP32-S3R8 (16 MB flash / 8 MB OPI PSRAM)
//         468 x 468 round AMOLED (CO5300), CST820B touch
//         ES8311 codec + I2S speaker, BMI270 IMU, RX8130CE RTC, M5PM1 PMIC.
//
//  M5.begin() and M5.update() are owned by src/hw/hw_display.cpp (single
//  update per frame; poll_input() must NOT call M5.update() again).
// ---------------------------------------------------------------------------
#include "hw/hw_hal.h"

#include <Arduino.h>
#include <M5Unified.h>
#include <Preferences.h>

#include <math.h>

namespace hw {
namespace {

constexpr int kToneChannel = 0;
constexpr int kVoiceChannel = 1;

constexpr const char * kNvsNamespace = "pixelpocket";
constexpr const char * kNvsKey = "save";
constexpr const char * kNvsBackupKey = "save_backup";

constexpr uint8_t kDefaultVolume = 156;
constexpr uint8_t kMinBrightnessPercent = 10;

// Throttled IMU & gesture tuning ported from verified StopWatch hardware profile.
constexpr uint32_t kImuPollIntervalMs = 45;
constexpr uint32_t kMinStepIntervalMs = 260;
constexpr uint32_t kMaxStepIntervalMs = 1400;
constexpr uint32_t kShakeCooldownMs = 1500;
constexpr uint32_t kMinTiltAwayMs = 350;
constexpr uint32_t kTiltCooldownMs = 2200;
constexpr uint32_t kArcadeRepeatStartMs = 160;
constexpr uint32_t kArcadeRepeatIntervalMs = 95;

constexpr size_t kEventQueueSize = 16;

int64_t days_from_civil(int year, int month, int day) {
    year -= (month <= 2) ? 1 : 0;
    const int64_t era = (year >= 0 ? year : year - 399) / 400;
    const unsigned yoe = static_cast<unsigned>(year - era * 400);
    const unsigned doy = (153u * (month + (month > 2 ? -3 : 9)) + 2u) / 5u +
                         static_cast<unsigned>(day) - 1u;
    const unsigned doe = yoe * 365u + yoe / 4u - yoe / 100u + doy;
    return era * 146097LL + static_cast<int64_t>(doe) - 719468LL;
}

float to_degrees(float radians) {
    return radians * (180.0f / 3.14159265358979f);
}

struct EventQueue {
    InputEvent items[kEventQueueSize];
    size_t head = 0;
    size_t count = 0;

    void push(const InputEvent & ev) {
        if (count >= kEventQueueSize) {
            head = (head + 1) % kEventQueueSize;
            --count;
        }
        items[(head + count) % kEventQueueSize] = ev;
        ++count;
    }

    bool pop(InputEvent * out) {
        if (count == 0 || out == nullptr) return false;
        *out = items[head];
        head = (head + 1) % kEventQueueSize;
        --count;
        return true;
    }
};

EventQueue s_queue;

bool s_draining = false;
bool s_suppress_until_release = false;
bool s_arcade_buttons = false;
bool s_arcade_exit_latched = false;
bool s_a_held_long = false;
bool s_b_held_long = false;
uint32_t s_a_next_repeat_ms = 0;
uint32_t s_b_next_repeat_ms = 0;

bool s_touch_down = false;
int16_t s_touch_x = 0;
int16_t s_touch_y = 0;
bool s_move_pending = false;
int16_t s_move_x = 0;
int16_t s_move_y = 0;

float s_tilt_x = 0.0f;
float s_tilt_y = 0.0f;

// IMU step/shake/tilt-wake state
uint32_t s_last_imu_poll_ms = 0;
float s_lp_mag = 1.0f;
bool s_step_armed = false;
uint32_t s_last_step_ms = 0;
uint8_t s_stride_confirm = 0;

uint8_t s_shake_peaks = 0;
uint32_t s_first_shake_ms = 0;
uint32_t s_last_shake_ms = 0;

bool s_tilt_wake_enabled = true;
bool s_was_tilted_away = false;
uint32_t s_tilted_away_since_ms = 0;
uint32_t s_last_tilt_wake_ms = 0;
bool s_tilt_wake_pending = false;

bool s_vib_on = false;
uint32_t s_vib_off_ms = 0;

void push_event(InputKind kind, int16_t x = 0, int16_t y = 0, uint32_t param = 0) {
    InputEvent ev;
    ev.kind = kind;
    ev.x = x;
    ev.y = y;
    ev.param = param;
    s_queue.push(ev);
}

void sample_buttons(uint32_t now) {
    if (s_suppress_until_release) {
        if (M5.BtnA.isPressed() || M5.BtnB.isPressed()) return;
        s_suppress_until_release = false;
        s_a_held_long = false;
        s_b_held_long = false;
        s_arcade_exit_latched = false;
        return;  // this frame's release edge belongs to the suppressed press
    }

    if (s_arcade_buttons) {
        const bool a_down = M5.BtnA.isPressed();
        const bool b_down = M5.BtnB.isPressed();
        if (a_down && b_down) {
            if (!s_arcade_exit_latched) {
                s_arcade_exit_latched = true;
                push_event(InputKind::ButtonALong);
            }
            s_a_held_long = false;
            s_b_held_long = false;
            return;
        }
        if (!a_down && !b_down) {
            s_arcade_exit_latched = false;
        } else if (s_arcade_exit_latched) {
            s_a_held_long = false;
            s_b_held_long = false;
            return;
        }

        if (M5.BtnA.wasPressed()) {
            push_event(InputKind::ButtonA);
            s_a_next_repeat_ms = now + kArcadeRepeatStartMs;
        } else if (a_down &&
                   static_cast<int32_t>(now - s_a_next_repeat_ms) >= 0) {
            push_event(InputKind::ButtonA);
            s_a_next_repeat_ms = now + kArcadeRepeatIntervalMs;
        }

        if (M5.BtnB.wasPressed()) {
            push_event(InputKind::ButtonB);
            s_b_next_repeat_ms = now + kArcadeRepeatStartMs;
        } else if (b_down &&
                   static_cast<int32_t>(now - s_b_next_repeat_ms) >= 0) {
            push_event(InputKind::ButtonB);
            s_b_next_repeat_ms = now + kArcadeRepeatIntervalMs;
        }
        s_a_held_long = false;
        s_b_held_long = false;
        return;
    }

    // Menu/Stage mode: BtnA supports clean tap (< 380 ms) or hold (>= 380 ms)
    // without moving a menu selection before firing Long; BtnB fires at
    // zero latency on press and also reports hold for universal Hold-to-Exit.
    if (M5.BtnA.wasPressed()) {
        s_a_held_long = false;
    }
    if (!s_a_held_long && M5.BtnA.wasHold()) {
        s_a_held_long = true;
        push_event(InputKind::ButtonALong);
    }
    if (M5.BtnA.wasReleased()) {
        if (!s_a_held_long) {
            push_event(InputKind::ButtonA);
        }
        s_a_held_long = false;
    }

    if (M5.BtnB.wasPressed()) {
        s_b_held_long = false;
        push_event(InputKind::ButtonB);
    }
    if (!s_b_held_long && M5.BtnB.wasHold()) {
        s_b_held_long = true;
        push_event(InputKind::ButtonBLong);
    }
    if (M5.BtnB.wasReleased()) {
        s_b_held_long = false;
    }
}

void sample_touch() {
    if (!M5.Touch.isEnabled()) return;

    const auto & detail = M5.Touch.getDetail(0);
    const bool down = (detail.state & m5::touch_state_t::mask_touch) != 0;
    const int16_t x = detail.x;
    const int16_t y = detail.y;

    if (!s_touch_down && down) {
        s_touch_down = true;
        s_touch_x = x;
        s_touch_y = y;
        push_event(InputKind::TouchDown, x, y);
        return;
    }
    if (s_touch_down && !down) {
        s_touch_down = false;
        s_move_pending = false;
        push_event(InputKind::TouchUp, x, y);
        return;
    }
    if (s_touch_down && (x != s_touch_x || y != s_touch_y)) {
        s_touch_x = x;
        s_touch_y = y;
        s_move_pending = true;
        s_move_x = x;
        s_move_y = y;
    }
}

void sample_imu(uint32_t now) {
    if (!M5.Imu.isEnabled()) return;
    if (now - s_last_imu_poll_ms < kImuPollIntervalMs) return;
    s_last_imu_poll_ms = now;

    if (M5.Imu.update() == m5::IMU_Class::sensor_mask_none) return;
    const auto data = M5.Imu.getImuData();
    const float ax = data.accel.x;
    const float ay = data.accel.y;
    const float az = data.accel.z;
    const float mag = sqrtf(ax * ax + ay * ay + az * az);
    if (!isfinite(mag)) return;

    s_tilt_x = to_degrees(atan2f(ay, sqrtf(ax * ax + az * az)));
    s_tilt_y = to_degrees(atan2f(-ax, sqrtf(ay * ay + az * az)));

    // High-pass magnitude isolates walking/shaking acceleration from gravity.
    s_lp_mag = 0.84f * s_lp_mag + 0.16f * mag;
    const float hp = mag - s_lp_mag;

    // Step counter with stride confirmation to reject wrist flicks.
    if (!s_step_armed && hp > 0.30f) {
        s_step_armed = true;
    } else if (s_step_armed && hp < 0.08f) {
        s_step_armed = false;
        const uint32_t dt = now - s_last_step_ms;
        if (dt >= kMinStepIntervalMs) {
            if (dt <= kMaxStepIntervalMs) {
                if (s_stride_confirm < 2) {
                    ++s_stride_confirm;
                    if (s_stride_confirm == 2) {
                        push_event(InputKind::Step, 0, 0, 2);
                    }
                } else {
                    push_event(InputKind::Step, 0, 0, 1);
                }
            } else {
                s_stride_confirm = 1;
            }
            s_last_step_ms = now;
        }
    }

    // Dual-peak deliberate shake detector.
    if (fabsf(hp) > 1.30f && (now - s_last_shake_ms) >= kShakeCooldownMs) {
        if (s_shake_peaks == 0 || (now - s_first_shake_ms > 480u)) {
            s_shake_peaks = 1;
            s_first_shake_ms = now;
        } else if ((now - s_first_shake_ms) >= 90u) {
            ++s_shake_peaks;
            if (s_shake_peaks >= 2) {
                s_shake_peaks = 0;
                s_last_shake_ms = now;
                push_event(InputKind::Shake);
            }
        }
    }

    // Wrist raise tilt-to-wake (tilted away -> raised flat toward eyes).
    const float tilt_xy = sqrtf(ax * ax + ay * ay);
    if (az < 0.45f) {
        if (!s_was_tilted_away) {
            s_was_tilted_away = true;
            s_tilted_away_since_ms = now;
        }
    } else if (s_was_tilted_away && az > 0.72f && tilt_xy < 0.70f) {
        const uint32_t away_dur = now - s_tilted_away_since_ms;
        s_was_tilted_away = false;
        if (s_tilt_wake_enabled &&
            away_dur >= kMinTiltAwayMs &&
            (now - s_last_tilt_wake_ms) >= kTiltCooldownMs) {
            s_last_tilt_wake_ms = now;
            s_tilt_wake_pending = true;
        }
    }
}

void tick_vibration(uint32_t now) {
    if (!s_vib_on) return;
    if (static_cast<int32_t>(now - s_vib_off_ms) >= 0) {
        s_vib_on = false;
        M5.Power.setVibration(0);
    }
}

}  // namespace

// ---------------------------------------------------------------------------
//  Audio
// ---------------------------------------------------------------------------

void play_pcm(const uint8_t * data, uint32_t length, uint32_t sample_rate) {
    if (data == nullptr || length == 0) return;
    if (sample_rate == 0) sample_rate = 11025;
    M5.Speaker.playRaw(data, length, sample_rate,
                       false, 1, kVoiceChannel, true);
}

void play_tone(float frequency_hz, uint32_t duration_ms) {
    if (frequency_hz <= 0.0f) return;
    M5.Speaker.tone(frequency_hz, duration_ms, kToneChannel, true);
}

void stop_audio() {
    M5.Speaker.stop();
}

void set_volume(uint8_t volume) {
    M5.Speaker.setAllChannelVolume(volume);
    M5.Speaker.setVolume(volume);
}

// ---------------------------------------------------------------------------
//  Haptics
// ---------------------------------------------------------------------------

void vibrate(uint8_t level, uint32_t duration_ms) {
    if (level == 0 || duration_ms == 0) {
        s_vib_on = false;
        M5.Power.setVibration(0);
        return;
    }
    if (!M5.Power.setVibration(level)) {
        s_vib_on = false;
        return;
    }
    s_vib_on = true;
    s_vib_off_ms = ::millis() + duration_ms;
}

// ---------------------------------------------------------------------------
//  Sensors / clock
// ---------------------------------------------------------------------------

uint32_t unix_time() {
    if (!M5.Rtc.isEnabled()) return 0;

    m5::rtc_datetime_t dt;
    if (!M5.Rtc.getDateTime(&dt) || !dt.isValid()) return 0;
    if (dt.date.year < 2020) return 0;

    const int64_t days = days_from_civil(dt.date.year, dt.date.month, dt.date.date);
    const int64_t secs = days * 86400LL +
                         static_cast<int64_t>(dt.time.hours) * 3600LL +
                         static_cast<int64_t>(dt.time.minutes) * 60LL +
                         static_cast<int64_t>(dt.time.seconds);
    if (secs <= 0 || secs > 0xFFFFFFFFLL) return 0;
    return static_cast<uint32_t>(secs);
}

uint32_t millis() {
    return ::millis();
}

uint8_t battery_percent() {
    const int32_t level = M5.Power.getBatteryLevel();
    if (level < 0) return 100;
    if (level > 100) return 100;
    return static_cast<uint8_t>(level);
}

// ---------------------------------------------------------------------------
//  Persistence (NVS)
// ---------------------------------------------------------------------------

uint32_t load_blob(void * buffer, uint32_t max_length) {
    if (buffer == nullptr || max_length == 0) return 0;

    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, true)) return 0;
    const size_t stored = prefs.getBytesLength(kNvsKey);
    if (stored == 0) {
        prefs.end();
        return 0;
    }
    if (stored > max_length) {
        prefs.end();
        return stored > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(stored);
    }
    const size_t read = prefs.getBytes(kNvsKey, buffer, max_length);
    prefs.end();
    return static_cast<uint32_t>(read);
}

uint32_t load_backup_blob(void * buffer, uint32_t max_length) {
    if (buffer == nullptr || max_length == 0) return 0;

    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, true)) return 0;
    const size_t stored = prefs.getBytesLength(kNvsBackupKey);
    if (stored == 0) {
        prefs.end();
        return 0;
    }
    if (stored > max_length) {
        prefs.end();
        return stored > UINT32_MAX ? UINT32_MAX : static_cast<uint32_t>(stored);
    }
    const size_t read = prefs.getBytes(kNvsBackupKey, buffer, max_length);
    prefs.end();
    return static_cast<uint32_t>(read);
}

bool store_blob(const void * buffer, uint32_t length) {
    if (buffer == nullptr || length == 0) return false;
    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, false)) return false;
    const size_t written = prefs.putBytes(kNvsKey, static_cast<const uint8_t *>(buffer), length);
    prefs.end();
    return written == length;
}

bool store_backup_blob(const void * buffer, uint32_t length) {
    if (buffer == nullptr || length == 0) return false;
    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, false)) return false;
    const size_t written =
        prefs.putBytes(kNvsBackupKey, static_cast<const uint8_t *>(buffer), length);
    prefs.end();
    return written == length;
}

void erase_blob() {
    Preferences prefs;
    if (!prefs.begin(kNvsNamespace, false)) return;
    prefs.remove(kNvsKey);
    prefs.remove(kNvsBackupKey);
    prefs.end();
}

// ---------------------------------------------------------------------------
//  Display & Lifecycle
// ---------------------------------------------------------------------------

void set_brightness(uint8_t percent) {
    if (percent > 100) percent = 100;
    if (percent < kMinBrightnessPercent) percent = kMinBrightnessPercent;
    M5.Display.setBrightness(
        static_cast<uint8_t>((static_cast<uint16_t>(percent) * 255u) / 100u));
}

void begin() {
    if (M5.Display.width() <= 0) {
        Serial.println("[hw] M5Unified not initialized before hw::begin()");
    }

    // Fast Casio-grade button thresholds (8 ms debounce, 380 ms hold).
    M5.BtnA.setDebounceThresh(8);
    M5.BtnB.setDebounceThresh(8);
    M5.BtnA.setHoldThresh(380);
    M5.BtnB.setHoldThresh(380);

    set_volume(kDefaultVolume);

    s_last_imu_poll_ms = 0;
    s_lp_mag = 1.0f;
    s_step_armed = false;
    s_stride_confirm = 0;
    s_shake_peaks = 0;
    s_was_tilted_away = false;
    s_tilt_wake_pending = false;
    s_draining = false;
    s_suppress_until_release = false;
    s_queue.head = 0;
    s_queue.count = 0;
    s_a_held_long = false;
    s_touch_down = false;
    s_move_pending = false;
    s_vib_on = false;
    M5.Power.setVibration(0);

    Preferences prefs;
    if (prefs.begin(kNvsNamespace, false)) {
        prefs.end();
    }
}

bool poll_input(InputEvent * out) {
    if (out == nullptr) return false;

    if (!s_draining) {
        s_draining = true;
        const uint32_t now = ::millis();
        tick_vibration(now);

        // M5.update() runs once per frame in stopwatch::hw::poll(). Sample edges
        // only at the start of each drain cycle so sticky M5.Btn* edge flags
        // (wasPressed/wasReleased) are not re-queued inside while(poll_input()).
        sample_buttons(now);
        sample_touch();
        sample_imu(now);
    }

    if (s_queue.pop(out)) return true;
    if (s_move_pending) {
        s_move_pending = false;
        out->kind = InputKind::TouchMove;
        out->x = s_move_x;
        out->y = s_move_y;
        out->param = 0;
        return true;
    }
    s_draining = false;
    return false;
}

bool save_screenshot(const char * path) {
    (void)path;
    return false;
}

bool screenshot_was_blank() {
    return false;
}

void get_tilt(float * x_deg, float * y_deg) {
    if (x_deg != nullptr) *x_deg = s_tilt_x;
    if (y_deg != nullptr) *y_deg = s_tilt_y;
}

void set_arcade_buttons(bool enabled) {
    if (s_arcade_buttons != enabled) {
        s_arcade_exit_latched = false;
        // A press that spans the mode switch belongs to the old mode.  Without
        // this, releasing A after the A+B exit chord fired a stray ButtonA in
        // menu mode (Stage -> More), and the B press that started Berry Catch
        // went straight into hold-repeat.
        if (M5.BtnA.isPressed() || M5.BtnB.isPressed()) {
            s_suppress_until_release = true;
        }
    }
    s_arcade_buttons = enabled;
}

void suppress_buttons_until_release() {
    s_suppress_until_release = true;
}

void set_tilt_wake_enabled(bool enabled) {
    s_tilt_wake_enabled = enabled;
}

bool consume_tilt_wake(bool allow_trigger) {
    if (!s_tilt_wake_pending) return false;
    s_tilt_wake_pending = false;
    return allow_trigger;
}

bool quit_requested() { return false; }

void set_native_window(void * window, void * renderer) {
    (void)window;
    (void)renderer;
}

}  // namespace hw
