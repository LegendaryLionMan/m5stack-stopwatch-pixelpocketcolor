// ---------------------------------------------------------------------------
//  main_esp32.cpp — M5Stack StopWatch firmware entry point.
//
//  Brings up M5IOE1 panel power rails + CO5300 468x468 AMOLED display,
//  boot health / 3-strike Safe Mode check, NVS configuration + Pet save slots,
//  throttled BMI270 IMU (step/shake/tilt-wake), adaptive 80/240 MHz CPU,
//  burn-in-safe #000000 AOD, USB-safe battery light sleep, and the @JSON:
//  USB Web Serial telemetry & bench protocol.
// ---------------------------------------------------------------------------
#include <Arduino.h>
#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#if STOPWATCH_BENCH
#include <esp_timer.h>
#endif

#include "app/watch_telemetry.h"
#include "game/game.h"
#include "hw/device_power.h"
#include "hw/device_serial.h"
#include "hw/device_storage.h"
#include "hw/hw_display.h"
#include "hw/hw_feedback.h"
#include "hw/hw_hal.h"
#include "lvgl.h"
#include "perf_bench.h"
#include "ui/ui_main.h"
#include "ui/ui_sprite.h"

namespace {

constexpr uint32_t kSaveCapacity = 256;
constexpr uint32_t kBootHealthyConfirmMs = 10000;
constexpr uint32_t kPowerPollMs = 1000;
constexpr uint32_t kDiagnosticIntervalMs = 5000;
constexpr uint32_t kAodUiRefreshMs = 500;
// The engine flags nearly every change as dirty (each step batch, every
// minute's decay, every XP grant).  Saving on each flag wrote the primary and
// the backup NVS blob several times a second while walking.  Coalesce dirty
// saves to at most one per interval; forced saves (sleep, remote care
// actions) still run immediately.
constexpr uint32_t kSaveMinIntervalMs = 5000;
constexpr uint32_t kSaveCheckpointMs = 60000;
constexpr uint8_t kAodBrightnessRaw = 28;

uint8_t s_blob[kSaveCapacity];
uint8_t s_last_good_blob[game::kSaveBlobSize];
bool s_has_last_good_save = false;
bool s_recovered_primary = false;

app::DeviceConfig s_cfg;
app::LogRing s_logs;
stopwatch::hw::PowerState s_power;
stopwatch::hw::BootHealth s_boot_health;

uint32_t s_boot_ms = 0;
uint32_t s_save_timer = 0;
uint32_t s_last_save_ms = 0;
bool s_save_pending = false;
uint32_t s_power_timer = 0;
uint32_t s_diagnostic_timer = 0;
uint32_t s_aod_tick_timer = 0;
uint32_t s_last_activity_ms = 0;
uint8_t s_last_brightness = 0;

uint8_t s_hour = 12;
uint8_t s_minute = 0;
bool s_time_valid = false;
bool s_sleep_armed = false;

#if STOPWATCH_BENCH
bool s_bench_active_mode = false;
uint32_t s_bench_pulse_ms = 0;
#endif

const char * reset_reason_name(esp_reset_reason_t reason) {
    switch (reason) {
        case ESP_RST_UNKNOWN:   return "unknown";
        case ESP_RST_POWERON:   return "power-on";
        case ESP_RST_EXT:       return "external";
        case ESP_RST_SW:        return "software";
        case ESP_RST_PANIC:     return "panic";
        case ESP_RST_INT_WDT:   return "int-wdt";
        case ESP_RST_TASK_WDT:  return "task-wdt";
        case ESP_RST_WDT:       return "watchdog";
        case ESP_RST_DEEPSLEEP: return "deep-sleep";
        case ESP_RST_BROWNOUT:  return "brownout";
        default:                return "other";
    }
}

uint8_t brightness_raw(uint8_t percent) {
    if (percent < 10u) percent = 10u;
    if (percent > 100u) percent = 100u;
    return static_cast<uint8_t>((static_cast<uint16_t>(percent) * 255u) / 100u);
}

void wake_from_idle(uint32_t now) {
    s_last_activity_ms = now;
    if (stopwatch::ui::is_aod()) {
        stopwatch::ui::set_aod(false, s_hour, s_minute, s_time_valid);
        hw::set_brightness(game::state().brightness);
    }
    stopwatch::hw::set_cpu_mhz(240);
}

void on_ui_wake() {
    wake_from_idle(::millis());
}

void handle_input(const hw::InputEvent & ev, uint32_t now) {
    const bool was_aod = stopwatch::ui::is_aod();

    switch (ev.kind) {
        case hw::InputKind::ButtonA:
        case hw::InputKind::ButtonB:
        case hw::InputKind::ButtonALong:
        case hw::InputKind::ButtonBLong:
        case hw::InputKind::TouchDown:
        case hw::InputKind::Shake:
            wake_from_idle(now);
            break;
        default:
            break;
    }

    // The first button press or tap coming out of Always-On Display wakes the
    // screen cleanly without triggering an unintended action underneath.
    if (was_aod && ev.kind != hw::InputKind::Step) {
        return;
    }

    switch (ev.kind) {
        case hw::InputKind::ButtonA:
            stopwatch::ui::on_key(stopwatch::ui::Key::A, 0);
            break;
        case hw::InputKind::ButtonB:
            stopwatch::ui::on_key(stopwatch::ui::Key::B, 0);
            break;
        case hw::InputKind::ButtonALong:
            stopwatch::ui::on_key(stopwatch::ui::Key::ALong, 0);
            break;
        case hw::InputKind::ButtonBLong:
            stopwatch::ui::on_key(stopwatch::ui::Key::BLong, 0);
            break;
        case hw::InputKind::Shake:
            stopwatch::ui::on_key(stopwatch::ui::Key::Shake, 0);
            break;
        case hw::InputKind::Step:
            game::add_steps(ev.param);
            break;
        default:
            break;
    }
}

void save_game() {
    s_last_save_ms = millis();
    s_save_pending = false;
    const uint32_t length = game::save_pack(s_blob, sizeof(s_blob));
    if (length != game::kSaveBlobSize) {
        Serial.println("[pixelpocket] save packing failed");
        return;
    }

    // Nothing changed since the last good write: skip both NVS writes.
    if (s_has_last_good_save && !s_recovered_primary &&
        memcmp(s_blob, s_last_good_blob, game::kSaveBlobSize) == 0) {
        return;
    }

    if (s_has_last_good_save && !s_recovered_primary &&
        !hw::store_backup_blob(s_last_good_blob, game::kSaveBlobSize)) {
        Serial.println("[pixelpocket] save backup write failed; primary preserved");
        return;
    }
    if (!hw::store_blob(s_blob, length)) {
        Serial.println("[pixelpocket] primary save write failed");
        return;
    }

    memcpy(s_last_good_blob, s_blob, game::kSaveBlobSize);
    s_has_last_good_save = true;
    s_recovered_primary = false;
}

enum class SaveLoadResult : uint8_t {
    Fresh,
    Primary,
    Backup,
    Invalid,
};

SaveLoadResult load_game() {
    const uint32_t length = hw::load_blob(s_blob, sizeof(s_blob));
    if (length > 0 && game::save_unpack(s_blob, length)) {
        memcpy(s_last_good_blob, s_blob, game::kSaveBlobSize);
        s_has_last_good_save = true;
        return SaveLoadResult::Primary;
    }

    const bool primary_invalid = length > 0;
    const uint32_t backup_length = hw::load_backup_blob(s_blob, sizeof(s_blob));
    if (backup_length > 0 && game::save_unpack(s_blob, backup_length)) {
        memcpy(s_last_good_blob, s_blob, game::kSaveBlobSize);
        s_has_last_good_save = true;
        s_recovered_primary = true;
        return SaveLoadResult::Backup;
    }

    return (primary_invalid || backup_length > 0)
        ? SaveLoadResult::Invalid
        : SaveLoadResult::Fresh;
}

void sync_clock_and_tod() {
    if (!M5.Rtc.isEnabled()) return;

    m5::rtc_datetime_t dt;
    if (!M5.Rtc.getDateTime(&dt) || !dt.isValid() || dt.date.year < 2020) {
        s_time_valid = false;
        stopwatch::ui::set_clock(s_hour, s_minute, false);
        hw::set_quiet_mode(false);
        return;
    }

    s_time_valid = true;
    s_hour = static_cast<uint8_t>(dt.time.hours);
    s_minute = static_cast<uint8_t>(dt.time.minutes);
    stopwatch::ui::set_clock(s_hour, s_minute, true);

    hw::set_quiet_mode(s_cfg.quiet_hours_enabled && app::is_quiet_hour(s_hour));

    game::TimeOfDay tod = game::TimeOfDay::Day;
    if (s_hour >= 21u || s_hour < 6u) {
        tod = game::TimeOfDay::Night;
    } else if (s_hour >= 18u) {
        tod = game::TimeOfDay::Sunset;
    }

    if (!game::state().in_minigame &&
        game::state().time_of_day != static_cast<uint8_t>(tod)) {
        game::apply(game::Action::DebugTimeOfDay, static_cast<uint32_t>(tod));
    }
}

void log_game_event(const game::Event & ev, uint32_t now) {
    switch (ev.kind) {
        case game::EventKind::VoiceHatch:   s_logs.push(now, "Egg hatched!"); break;
        case game::EventKind::VoiceLevelUp: s_logs.pushf(now, "Level up -> LV.%u", (unsigned)game::state().level); break;
        case game::EventKind::VoiceEvolve:  s_logs.push(now, "Pet evolved!"); break;
        case game::EventKind::VoiceLegend:  s_logs.push(now, "Reached LEGEND Lv.100!"); break;
        case game::EventKind::VoiceSick:    s_logs.push(now, "Pet fell sick"); break;
        case game::EventKind::SaveErased:   s_logs.push(now, "Save data erased"); break;
        default: break;
    }
}

}  // namespace

void setup() {
    Serial.setRxBufferSize(1024);
    Serial.setTxBufferSize(1024);
    Serial.begin(115200);

    s_boot_ms = millis();
    const esp_reset_reason_t reason = esp_reset_reason();
    s_boot_health = stopwatch::hw::begin_boot_health(reason);
    stopwatch::hw::load_device_config(&s_cfg);

    s_logs.pushf(s_boot_ms, "Boot %s strikes=%u", reset_reason_name(reason),
                 static_cast<unsigned>(s_boot_health.boot_strikes));
    Serial.printf("[boot] reset_reason=%s (%d) strikes=%u safe_mode=%s coredump=%s\n",
                  reset_reason_name(reason),
                  static_cast<int>(reason),
                  static_cast<unsigned>(s_boot_health.boot_strikes),
                  s_boot_health.safe_mode ? "YES" : "no",
                  s_boot_health.coredump_present ? s_boot_health.coredump_summary : "none");
    if (s_boot_health.coredump_present) {
        s_logs.push(s_boot_ms, s_boot_health.coredump_summary);
    }

    if (!stopwatch::hw::begin()) {
        Serial.println("[pixelpocket] display init failed; halting");
        while (true) delay(1000);
    }
    hw::begin();
    hw::set_tilt_wake_enabled(s_cfg.tilt_wake_enabled);

    const SaveLoadResult load_result = load_game();
    const bool has_save = (load_result == SaveLoadResult::Primary ||
                           load_result == SaveLoadResult::Backup) &&
                          !s_boot_health.safe_mode;
    if (!has_save) {
        game::reset(game::Species::Pyrobit);
        if (s_boot_health.safe_mode) {
            s_logs.push(s_boot_ms, "SAFE MODE active (3+ crash strikes)");
        }
    }

    stopwatch::ui::create(lv_screen_active());
    stopwatch::ui::set_wake_callback(on_ui_wake);

    sync_clock_and_tod();
    stopwatch::hw::sample_power_and_memory(&s_power);
    stopwatch::ui::set_battery(s_power.battery_percent);

    s_last_brightness = game::state().brightness;
    hw::set_brightness(s_last_brightness);

    stopwatch::ui::show(has_save ? stopwatch::ui::Screen::Stage : stopwatch::ui::Screen::Title);
    if (load_result == SaveLoadResult::Backup) {
        stopwatch::ui::notify_save_recovery(true);
    } else if (load_result == SaveLoadResult::Invalid) {
        stopwatch::ui::notify_save_recovery(false);
    }

    stopwatch::hw::set_cpu_mhz(240);
    lv_timer_handler();

    s_last_activity_ms = millis();
    Serial.println("[pixelpocket] 468x468 CO5300 ready (BLE=off, WiFi=off, WebSerial @JSON ready)");
}

// Double the Arduino loopTask stack (default 8 KB) so deep LVGL widget redraws,
// scaled image blits, and Web Serial JSON diagnostics never trigger stack canaries.
SET_LOOP_TASK_STACK_SIZE(16384);

void loop() {
#if STOPWATCH_BENCH
    const int64_t loop_t0 = esp_timer_get_time();
#endif
    stopwatch::hw::poll();

    const uint32_t now = millis();
    static uint32_t last_ms = now;
    uint32_t delta = now - last_ms;
    last_ms = now;
    if (delta > 200u) delta = 200u;
    if (delta == 0u) delta = 1u;

    lv_tick_inc(delta);

    if (!s_boot_health.safe_mode && (now - s_boot_ms >= kBootHealthyConfirmMs)) {
        stopwatch::hw::mark_boot_healthy();
        s_boot_health.boot_strikes = 0;
    }

    const game::MiniGameState & mg = game::minigame_state();
    hw::set_arcade_buttons(mg.active && mg.kind == game::MiniGameKind::BerryCatch);

    hw::InputEvent ev;
    while (hw::poll_input(&ev)) {
        handle_input(ev, now);
    }

    hw::tick_feedback(now);

    const bool allow_tilt_wake =
        stopwatch::ui::is_aod() || (now - s_last_activity_ms >= 3000u);
    if (hw::consume_tilt_wake(allow_tilt_wake)) {
        wake_from_idle(now);
    }

    // Handle USB Web Serial console & benchmark requests.
    stopwatch::hw::SerialRuntimeContext sctx{};
    sctx.config = &s_cfg;
    sctx.logs = &s_logs;
    sctx.power = &s_power;
    sctx.boot_health = &s_boot_health;
    sctx.reset_reason = reset_reason_name(esp_reset_reason());
    sctx.time_hour = s_hour;
    sctx.time_minute = s_minute;
    sctx.time_valid = s_time_valid;
    sctx.aod_active = stopwatch::ui::is_aod();
    sctx.imu_available = M5.Imu.isEnabled();

    const auto sres = stopwatch::hw::poll_serial(sctx);
    if (sres.wake_requested || sres.exit_aod_requested) {
        wake_from_idle(now);
    }
    if (sres.config_changed) {
        hw::set_tilt_wake_enabled(s_cfg.tilt_wake_enabled);
        sync_clock_and_tod();
    }
    if (sres.time_updated) {
        sync_clock_and_tod();
    }
    if (sres.save_dirty) {
        save_game();
    }
#if STOPWATCH_BENCH
    if (sres.bench_mode_changed) {
        s_bench_active_mode = sres.bench_active;
        s_bench_pulse_ms = 0;
    }
    if (s_bench_active_mode) {
        s_bench_pulse_ms += delta;
        if (s_bench_pulse_ms >= 35u) {
            s_bench_pulse_ms = 0;
            game::sprite_tick(180);
            stopwatch::ui::sprite_refresh();
        }
    }
#endif

#if STOPWATCH_BENCH
    const int64_t draw_t0 = esp_timer_get_time();
#endif
    game::tick(delta);

    game::Event gev;
    while (game::event_pop(&gev)) {
        if (gev.kind == game::EventKind::SaveErased) {
            hw::erase_blob();
            s_has_last_good_save = false;
            s_recovered_primary = false;
        }
        hw::play_event(gev);
        stopwatch::ui::on_event(gev);
        log_game_event(gev, now);
    }

    const bool aod_now = stopwatch::ui::is_aod();
    if (!aod_now) {
        stopwatch::ui::tick(delta);
    } else {
        s_aod_tick_timer += delta;
        if (s_aod_tick_timer >= kAodUiRefreshMs) {
            s_aod_tick_timer = 0;
            stopwatch::ui::tick(kAodUiRefreshMs);
        }
    }
#if STOPWATCH_BENCH
    stopwatch::bench::record_draw(
        static_cast<uint32_t>(esp_timer_get_time() - draw_t0), aod_now ? 2 : 1);
#endif

    // Coalesced NVS save + periodic checkpoint.
    if (game::take_dirty()) s_save_pending = true;
    s_save_timer += delta;
    if ((s_save_pending && (now - s_last_save_ms) >= kSaveMinIntervalMs) ||
        s_save_timer >= kSaveCheckpointMs) {
        s_save_timer = 0;
        save_game();
    }

    // 1 Hz power, RTC clock & quiet hours refresh.
    s_power_timer += delta;
    if (s_power_timer >= kPowerPollMs) {
        s_power_timer = 0;
        stopwatch::hw::sample_power_and_memory(&s_power);
        stopwatch::ui::set_battery(s_power.battery_percent);
        sync_clock_and_tod();
    }

    if (game::state().brightness != s_last_brightness) {
        s_last_brightness = game::state().brightness;
        if (!stopwatch::ui::is_aod()) {
            hw::set_brightness(s_last_brightness);
        }
    }

    // Adaptive CPU scaling & AOD transition (keep 240 MHz for interactive transitions).
    const stopwatch::ui::Screen scr = stopwatch::ui::current();
    const bool busy = mg.active || (scr == stopwatch::ui::Screen::Evolution) ||
                      ((now - s_last_activity_ms) < 4000u);
    stopwatch::hw::set_cpu_mhz(busy ? 240u : 80u);

    const bool prevent_aod = mg.active || (scr == stopwatch::ui::Screen::Evolution);
    if (!stopwatch::ui::is_aod() && !prevent_aod && s_cfg.aod_timeout_s > 0u &&
        (now - s_last_activity_ms >= static_cast<uint32_t>(s_cfg.aod_timeout_s) * 1000u)) {
        stopwatch::ui::set_aod(true, s_hour, s_minute, s_time_valid);
        M5.Display.setBrightness(kAodBrightnessRaw);
        stopwatch::hw::set_cpu_mhz(80u);
    }

#if STOPWATCH_BENCH
    const int64_t lvgl_t0 = esp_timer_get_time();
#endif
    const uint32_t lv_next_ms = lv_timer_handler();
#if STOPWATCH_BENCH
    stopwatch::bench::record_lvgl(static_cast<uint32_t>(esp_timer_get_time() - lvgl_t0));
    stopwatch::bench::record_loop(static_cast<uint32_t>(esp_timer_get_time() - loop_t0));
#endif

    // Battery-only light sleep after idle timeout (never drops USB COM when charging/VBUS present).
    if (!prevent_aod && s_cfg.sleep_timeout_s > 0u &&
        (now - s_last_activity_ms >= static_cast<uint32_t>(s_cfg.sleep_timeout_s) * 1000u)) {
        if (!s_sleep_armed) {
            save_game();
            s_sleep_armed = true;
        }
        static uint32_t s_last_sleep_probe_ms = 0;
        if (now - s_last_sleep_probe_ms >= 1000u) {
            s_last_sleep_probe_ms = now;
            const auto wake = stopwatch::hw::enter_battery_light_sleep(
                brightness_raw(game::state().brightness), 0);
            if (wake != stopwatch::hw::WakeCause::None) {
                last_ms = millis();
                // The press that woke the watch only wakes it (same rule as
                // leaving AOD): BtnB fires on press and BtnA on release, so
                // without this a quick BtnA tap still ran an action after
                // the wake while BtnB did not.
                hw::suppress_buttons_until_release();
                wake_from_idle(last_ms);
                sync_clock_and_tod();
                s_sleep_armed = false;
            }
        }
    } else {
        s_sleep_armed = false;
    }

    s_diagnostic_timer += delta;
    if (s_diagnostic_timer >= kDiagnosticIntervalMs) {
        s_diagnostic_timer = 0;
        Serial.printf(
            "[tamagotchi] up=%lu dram=%uK psram=%uK hwm=%u cpu=%u bat=%u%%(%umV%s) "
            "vbus=%umV lv=%u aod=%s\n",
            static_cast<unsigned long>(now),
            static_cast<unsigned>(s_power.free_dram_kb),
            static_cast<unsigned>(s_power.free_psram_kb),
            static_cast<unsigned>(s_power.stack_hwm_words),
            static_cast<unsigned>(s_power.cpu_mhz),
            static_cast<unsigned>(s_power.battery_percent),
            static_cast<unsigned>(s_power.battery_mv),
            s_power.battery_charging ? "+" : "",
            static_cast<unsigned>(s_power.vbus_mv),
            static_cast<unsigned>(game::state().level),
            stopwatch::ui::is_aod() ? "on" : "off");
    }

    uint32_t loop_delay_ms = 2u;
    if (!busy) {
        const uint32_t max_idle_ms = stopwatch::ui::is_aod() ? 20u : 10u;
        loop_delay_ms = (lv_next_ms < max_idle_ms) ? lv_next_ms : max_idle_ms;
        if (loop_delay_ms < 2u) loop_delay_ms = 2u;
    }
    delay(loop_delay_ms);
}
