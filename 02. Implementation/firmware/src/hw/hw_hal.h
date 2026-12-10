// ---------------------------------------------------------------------------
//  hw_hal.h — platform abstraction layer for PIXELPOCKET COLOR.
//
//  Two implementations exist:
//      src/hw/hw_native.cpp   Windows PC simulator (SDL2)
//      src/hw/hw_esp32.cpp    M5Stack StopWatch (M5Unified)
//
//  This header must stay free of LVGL and ESP32 headers so that the pure
//  game layer can talk to the hardware without dragging in a toolkit.
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>
#include <stddef.h>

namespace hw {

// ---------------------------------------------------------------------------
//  Input events
// ---------------------------------------------------------------------------
enum class InputKind : uint8_t {
    None = 0,
    TouchDown,
    TouchMove,
    TouchUp,
    ButtonA,       // BtnA  (GPIO2) - cycle / left / back
    ButtonB,       // BtnB  (GPIO1) - confirm / right / quick action
    ButtonALong,
    ButtonBLong,
    Shake,         // IMU shake burst (> 2.2 G)
    Step,          // one detected walking step
    Key,           // PC keyboard
};

struct InputEvent {
    InputKind kind = InputKind::None;
    int16_t x = 0;       // touch coordinates
    int16_t y = 0;
    uint32_t param = 0;  // key code for Key, step count for Step
};

// ---------------------------------------------------------------------------
//  Audio
// ---------------------------------------------------------------------------

/// Play a raw PCM buffer.  `sample_rate` is in Hz, 8-bit unsigned mono is
/// the format produced by tools/build_assets.py.
/// @note The buffer has to stay valid until the clip has been played.
void play_pcm(const uint8_t * data, uint32_t length, uint32_t sample_rate);

/// Play a square-wave tone for `duration_ms`.  Used by the chiptune layer.
void play_tone(float frequency_hz, uint32_t duration_ms);

/// Stop all audio immediately.
void stop_audio();

/// Master volume, 0..255.
void set_volume(uint8_t volume);

// ---------------------------------------------------------------------------
//  Haptics
// ---------------------------------------------------------------------------

/// Fire the vibration motor.  `level` is 0..255, `duration_ms` the pulse
/// length.  Implementations must no-op gracefully when no motor exists.
void vibrate(uint8_t level, uint32_t duration_ms);

// ---------------------------------------------------------------------------
//  Sensors / clock
// ---------------------------------------------------------------------------

/// Current time in seconds since the Unix epoch (RTC backed on the device).
uint32_t unix_time();

/// Free running milliseconds.
uint32_t millis();

/// Battery charge in percent, 0..100.
uint8_t battery_percent();

// ---------------------------------------------------------------------------
//  Persistence
// ---------------------------------------------------------------------------

/// Load a blob previously stored with store_blob(). Returns the stored length
/// (which may exceed max_length), or 0 when nothing is stored.
uint32_t load_blob(void * buffer, uint32_t max_length);

/// Persist a blob. Returns false if the write was not completed.
bool store_blob(const void * buffer, uint32_t length);

/// Load or write the last known-good save, independent of the primary slot.
uint32_t load_backup_blob(void * buffer, uint32_t max_length);
bool store_backup_blob(const void * buffer, uint32_t length);

/// Delete any stored blob.
void erase_blob();

// ---------------------------------------------------------------------------
//  Display
// ---------------------------------------------------------------------------

/// Set the panel backlight, `percent` is 10..100.
void set_brightness(uint8_t percent);

/// Bring the HAL up (audio, sensors, persistence).  Must be called after
/// lv_init() but before the UI is created.
void begin();

/// Pump the platform input queue.  Returns true when `out` was filled.
bool poll_input(InputEvent * out);

/// Save a PNG screenshot of what is currently on screen.  Implemented on the
/// PC simulator only; on the device it returns false.
bool save_screenshot(const char * path);

/// True when the last save_screenshot() returned false only because the
/// frame was all black (a fade), so nothing was written.  False after a
/// success or a real failure (no renderer, file open or write error).
bool screenshot_was_blank();

/// True once the user asked the simulator window to close (PC simulator).
/// The application polls this in its main loop and shuts down.
bool quit_requested();

/// Register the SDL window / renderer of the simulator so that the HAL can
/// map pointer coordinates and capture screenshots.  PC simulator only.
void set_native_window(void * window, void * renderer);

/// Latest IMU tilt in degrees (-90..90) for mini-game steering.
/// x_deg is the left/right tilt (roll), y_deg the forward/back tilt (pitch).
void get_tilt(float * x_deg, float * y_deg);

/// Switch hardware button handling between menu mode (BtnA short/long) and
/// arcade mode (instant press + 110ms hold-repeat for BerryCatch).
void set_arcade_buttons(bool enabled);

/// Ignore button events until both buttons are released.  Used after a
/// light-sleep wake so the press that woke the watch never also triggers an
/// action (BtnB fires on press, BtnA on release).
void suppress_buttons_until_release();

/// Enable/consume wrist-raise tilt wake from the BMI270 IMU.
void set_tilt_wake_enabled(bool enabled);
bool consume_tilt_wake(bool allow_trigger);

}  // namespace hw
