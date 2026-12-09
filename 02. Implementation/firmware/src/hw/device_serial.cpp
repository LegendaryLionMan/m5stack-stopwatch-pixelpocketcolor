#include "hw/device_serial.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <M5Unified.h>
#include <driver/gpio.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <lvgl.h>
#include <soc/gpio_struct.h>
#include <soc/soc.h>
#include <string.h>
#include <time.h>

#include "game/game.h"
#include "hw/hw_display.h"
#include "perf_bench.h"
#include "ui/ui_main.h"

namespace stopwatch {
namespace hw {
namespace {

constexpr size_t kLineMax = 384;
char s_rx_buf[kLineMax] = {};
size_t s_rx_len = 0;
bool s_rx_overflow = false;  // discard the rest of an oversized line

// Upper bound for one "steps" action: add_steps() is O(1) now, but the
// console has no business crediting more than a long walk in one request.
constexpr uint32_t kMaxStepsPerAction = 10000;

void emit_json(const JsonDocument & doc) {
    Serial.print("@JSON:");
    serializeJson(doc, Serial);
    Serial.println();
}

const char * screen_name(stopwatch::ui::Screen scr) {
    using stopwatch::ui::Screen;
    switch (scr) {
        case Screen::Title:     return "Title";
        case Screen::Stage:     return "Stage";
        case Screen::Feed:      return "Feed";
        case Screen::Play:      return "Play";
        case Screen::More:      return "More";
        case Screen::Shop:      return "Shop";
        case Screen::Wardrobe:  return "Wardrobe";
        case Screen::Stats:     return "Stats";
        case Screen::Settings:  return "Settings";
        case Screen::Debug:     return "Debug";
        case Screen::MiniGame:  return "MiniGame";
        case Screen::Evolution: return "Evolution";
        default:                return "Unknown";
    }
}

/// Read an integer field, range-checked *before* any narrowing cast (a plain
/// static_cast<int8_t> turned hour 268 into 12 and accepted it).
bool int_field(JsonObjectConst obj, const char * key, int32_t lo, int32_t hi, int32_t * out) {
    const JsonVariantConst v = obj[key];
    if (!v.is<int32_t>()) return false;
    const int32_t value = v.as<int32_t>();
    if (value < lo || value > hi) return false;
    *out = value;
    return true;
}

bool is_leap(int32_t year) {
    return (year % 4 == 0 && year % 100 != 0) || (year % 400 == 0);
}

int32_t days_in_month(int32_t year, int32_t month) {
    static const int8_t kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return kDays[month - 1] + ((month == 2 && is_leap(year)) ? 1 : 0);
}

bool set_rtc_from_json(JsonObjectConst obj) {
    m5::rtc_datetime_t dt{};

    if (obj["epoch"].is<int64_t>()) {
        const int64_t epoch = obj["epoch"].as<int64_t>();
        int32_t tz_offset = 0;
        if (!obj["tz_offset_s"].isNull() &&
            !int_field(obj, "tz_offset_s", -14 * 3600, 14 * 3600, &tz_offset)) {
            return false;
        }
        const time_t local_epoch = static_cast<time_t>(epoch + tz_offset);
        struct tm tm_val {};
        if (gmtime_r(&local_epoch, &tm_val) == nullptr) {
            return false;  // unrepresentable time: tm_val would read as 1900-01-01
        }
        dt.date.year = static_cast<int16_t>(tm_val.tm_year + 1900);
        dt.date.month = static_cast<int8_t>(tm_val.tm_mon + 1);
        dt.date.date = static_cast<int8_t>(tm_val.tm_mday);
        dt.date.weekDay = static_cast<int8_t>(tm_val.tm_wday);
        dt.time.hours = static_cast<int8_t>(tm_val.tm_hour);
        dt.time.minutes = static_cast<int8_t>(tm_val.tm_min);
        dt.time.seconds = static_cast<int8_t>(tm_val.tm_sec);
    } else {
        // Every calendar field is required: defaulting a missing month/day
        // silently moved the date to 1 January.  The RX8130 stores 2000-2099.
        int32_t year = 0, month = 0, day = 0, hour = 0, minute = 0;
        int32_t second = 0, wday = -1;
        if (!int_field(obj, "year", 2000, 2099, &year) ||
            !int_field(obj, "month", 1, 12, &month) ||
            !int_field(obj, "day", 1, 31, &day) ||
            !int_field(obj, "hour", 0, 23, &hour) ||
            !int_field(obj, "minute", 0, 59, &minute)) {
            return false;
        }
        if (day > days_in_month(year, month)) return false;
        if (!obj["second"].isNull() && !int_field(obj, "second", 0, 59, &second)) return false;
        // Without a weekday M5Unified computes it (-1 = auto) instead of
        // writing Sunday.
        if (!obj["wday"].isNull() && !int_field(obj, "wday", 0, 6, &wday)) return false;
        dt.date.year = static_cast<int16_t>(year);
        dt.date.month = static_cast<int8_t>(month);
        dt.date.date = static_cast<int8_t>(day);
        dt.date.weekDay = static_cast<int8_t>(wday);
        dt.time.hours = static_cast<int8_t>(hour);
        dt.time.minutes = static_cast<int8_t>(minute);
        dt.time.seconds = static_cast<int8_t>(second);
    }

    if (!M5.Rtc.isEnabled()) return false;
    // setDateTime() range-checks again (year 2000-2099 on the RX8130) and
    // reports I2C failures: its result is the answer, not a blind "true".
    return M5.Rtc.setDateTime(dt);
}

void handle_command(const char * line, const SerialRuntimeContext & ctx, SerialPollResult * res) {
    if (line == nullptr || line[0] == '\0') return;

    const char * colon = strchr(line, ':');
    char cmd[32] = {};
    const char * payload = nullptr;
    if (colon != nullptr) {
        size_t clen = static_cast<size_t>(colon - line);
        if (clen >= sizeof(cmd)) clen = sizeof(cmd) - 1;
        memcpy(cmd, line, clen);
        cmd[clen] = '\0';
        payload = colon + 1;
    } else {
        strncpy(cmd, line, sizeof(cmd) - 1);
        cmd[sizeof(cmd) - 1] = '\0';
    }

    JsonDocument out;
    out["cmd"] = cmd;

    // These commands carry a JSON body: say so instead of "unknown_cmd".
    if (payload == nullptr &&
        (strcmp(cmd, "set_config") == 0 || strcmp(cmd, "set_time") == 0 ||
         strcmp(cmd, "action") == 0)) {
        out["ok"] = false;
        out["error"] = "missing_payload";
        emit_json(out);
        return;
    }

    if (strcmp(cmd, "ping") == 0) {
        out["ok"] = true;
        out["fw"] = "pixelpocket-color";
        out["ver"] = "2.1";
        out["panel"] = "468x468";
        out["bench"] = (STOPWATCH_BENCH != 0);
        emit_json(out);
        return;
    }

    if (strcmp(cmd, "get_status") == 0) {
        const game::State & st = game::state();
        out["ok"] = true;
        out["uptime_ms"] = millis();
        out["screen"] = screen_name(stopwatch::ui::current());
        out["species"] = game::species_info(st.species).name;
        out["stage"] = game::stage_name(st.species, st.stage);
        out["hatched"] = (st.hatched != 0);
        out["asleep"] = (st.asleep != 0);
        out["level"] = st.level;
        out["xp"] = st.xp;
        out["xp_next"] = game::xp_to_next(st.level);
        out["care"] = st.stats.care_score;
        out["hunger"] = st.stats.hunger;
        out["happiness"] = st.stats.happiness;
        out["energy"] = st.stats.energy;
        out["hygiene"] = st.stats.hygiene;
        out["sick"] = (st.stats.sick != 0);
        out["poop"] = st.stats.poop;
        out["coins"] = st.stats.coins;
        out["steps"] = st.stats.total_steps;
        out["age_s"] = st.stats.age_seconds;
        out["sound_on"] = (st.sound_on != 0);
        out["voice_on"] = (st.voice_on != 0);
        out["chiptune_on"] = (st.chiptune_on != 0);
        out["haptics_on"] = (st.haptics_on != 0);
        out["brightness"] = st.brightness;
        out["aod"] = ctx.aod_active;
        out["time_valid"] = ctx.time_valid;
        out["time_h"] = ctx.time_hour;
        out["time_m"] = ctx.time_minute;
        out["imu_ok"] = ctx.imu_available;

        if (ctx.power != nullptr) {
            out["bat_pct"] = ctx.power->battery_percent;
            out["bat_mv"] = ctx.power->battery_mv;
            out["vbus_mv"] = ctx.power->vbus_mv;
            out["charging"] = ctx.power->battery_charging;
            out["dram_kb"] = ctx.power->free_dram_kb;
            out["psram_kb"] = ctx.power->free_psram_kb;
            out["hwm"] = ctx.power->stack_hwm_words;
            out["cpu_mhz"] = ctx.power->cpu_mhz;
        }
        if (ctx.boot_health != nullptr) {
            out["strikes"] = ctx.boot_health->boot_strikes;
            out["safe_mode"] = ctx.boot_health->safe_mode;
            out["coredump"] = ctx.boot_health->coredump_present;
        }
        if (ctx.reset_reason != nullptr) {
            out["reset_reason"] = ctx.reset_reason;
        }
        if (ctx.config != nullptr) {
            JsonObject cfg_obj = out["config"].to<JsonObject>();
            app::write_config_json(*ctx.config, cfg_obj);
        }
        emit_json(out);
        return;
    }

    if (strcmp(cmd, "get_config") == 0) {
        out["ok"] = (ctx.config != nullptr);
        if (ctx.config != nullptr) {
            JsonObject cfg_obj = out["config"].to<JsonObject>();
            app::write_config_json(*ctx.config, cfg_obj);
        }
        emit_json(out);
        return;
    }

    if (strcmp(cmd, "set_config") == 0 && payload != nullptr && ctx.config != nullptr) {
        JsonDocument patch;
        if (!app::parse_object_payload(payload, patch)) {
            out["ok"] = false;
            out["error"] = "invalid_json";
            emit_json(out);
            return;
        }
        const JsonObjectConst obj = patch.as<JsonObjectConst>();
        bool invalid = false;
        if (app::parse_config_patch(obj, *ctx.config, &invalid)) {
            save_device_config(*ctx.config);
            res->config_changed = true;
            if (ctx.logs != nullptr) {
                ctx.logs->pushf(millis(), "Cfg: aod=%us sleep=%us",
                                static_cast<unsigned>(ctx.config->aod_timeout_s),
                                static_cast<unsigned>(ctx.config->sleep_timeout_s));
            }
        }
        res->wake_requested = true;
        // A patch with an invalid value is rejected whole (nothing applied),
        // and the host is told so instead of receiving ok:true.
        out["ok"] = !invalid;
        if (invalid) out["error"] = "invalid_value";
        JsonObject cfg_obj = out["config"].to<JsonObject>();
        app::write_config_json(*ctx.config, cfg_obj);
        emit_json(out);
        return;
    }

    if (strcmp(cmd, "set_time") == 0 && payload != nullptr) {
        JsonDocument body;
        const bool ok = app::parse_object_payload(payload, body) &&
                        set_rtc_from_json(body.as<JsonObjectConst>());
        if (ok) {
            res->time_updated = true;
            res->wake_requested = true;
            if (ctx.logs != nullptr) ctx.logs->push(millis(), "RTC updated over USB");
        }
        out["ok"] = ok;
        emit_json(out);
        return;
    }

    if (strcmp(cmd, "get_logs") == 0) {
        out["ok"] = (ctx.logs != nullptr);
        if (ctx.logs != nullptr) {
            JsonArray arr = out["logs"].to<JsonArray>();
            app::write_logs_json(*ctx.logs, arr);
        }
        emit_json(out);
        return;
    }

    if (strcmp(cmd, "clear_logs") == 0) {
        if (ctx.logs != nullptr) ctx.logs->clear();
        out["ok"] = true;
        emit_json(out);
        return;
    }

    if (strcmp(cmd, "action") == 0 && payload != nullptr) {
        JsonDocument body;
        if (!app::parse_object_payload(payload, body)) {
            out["ok"] = false;
            out["error"] = "invalid_json";
            emit_json(out);
            return;
        }
        const char * name = body["name"] | "";
        bool ok = false;
        bool game_changed = false;  // persist only what changes the save
        res->wake_requested = true;

        if (strcmp(name, "feed_rice") == 0) {
            ok = game::apply(game::Action::FeedRice, 0);
            game_changed = ok;
        } else if (strcmp(name, "feed_favorite") == 0) {
            ok = game::apply(game::Action::FeedFavorite, 0);
            game_changed = ok;
        } else if (strcmp(name, "clean") == 0) {
            ok = game::apply(game::Action::Clean, 0);
            game_changed = ok;
        } else if (strcmp(name, "heal") == 0) {
            ok = game::apply(game::Action::Heal, 0);
            game_changed = ok;
        } else if (strcmp(name, "sleep") == 0) {
            ok = game::apply(game::Action::SleepToggle, 0);
            game_changed = ok;
        } else if (strcmp(name, "pet") == 0) {
            ok = game::apply(game::Action::Pet, 0);
            game_changed = ok;
        } else if (strcmp(name, "hug") == 0) {
            stopwatch::ui::on_key(stopwatch::ui::Key::PetHug, 0);
            ok = true;
        } else if (strcmp(name, "steps") == 0) {
            uint32_t n = body["param"] | 50u;
            if (n > kMaxStepsPerAction) n = kMaxStepsPerAction;
            game::add_steps(n);
            ok = true;
            game_changed = true;
        } else if (strcmp(name, "clear_coredump") == 0) {
            ok = erase_coredump();
        } else if (strcmp(name, "reset_strikes") == 0) {
            reset_boot_strikes();
            ok = true;
        } else if (strcmp(name, "wake") == 0) {
            res->exit_aod_requested = true;
            ok = true;
        } else if (strcmp(name, "key_a") == 0) {
            res->exit_aod_requested = true;
            stopwatch::ui::on_key(stopwatch::ui::Key::A, 0);
            ok = true;
        } else if (strcmp(name, "key_b") == 0) {
            res->exit_aod_requested = true;
            stopwatch::ui::on_key(stopwatch::ui::Key::B, 0);
            ok = true;
        } else if (strcmp(name, "key_along") == 0) {
            res->exit_aod_requested = true;
            stopwatch::ui::on_key(stopwatch::ui::Key::ALong, 0);
            ok = true;
        } else if (strcmp(name, "key_blong") == 0) {
            res->exit_aod_requested = true;
            stopwatch::ui::on_key(stopwatch::ui::Key::BLong, 0);
            ok = true;
        } else if (strncmp(name, "screen:", 7) == 0) {
            const char * s = name + 7;
            using stopwatch::ui::Screen;
            ok = true;
            if (strcmp(s, "Title") == 0) stopwatch::ui::show(Screen::Title);
            else if (strcmp(s, "Stage") == 0) stopwatch::ui::show(Screen::Stage);
            else if (strcmp(s, "More") == 0) stopwatch::ui::show(Screen::More);
            else if (strcmp(s, "Stats") == 0) stopwatch::ui::show(Screen::Stats);
            else if (strcmp(s, "Settings") == 0) stopwatch::ui::show(Screen::Settings);
            else if (strcmp(s, "Shop") == 0) stopwatch::ui::show(Screen::Shop);
            else ok = false;
        }

        // Navigation, wake and key presses do not touch the save; anything a
        // key press changes is persisted by the main loop's dirty tracking.
        if (game_changed) res->save_dirty = true;
        out["ok"] = ok;
        emit_json(out);
        return;
    }

    if (strcmp(cmd, "hw_diag") == 0) {
        DisplayDiag ddiag{};
        get_display_diag(&ddiag);

        out["ok"] = true;
        out["board"] = static_cast<unsigned>(M5.getBoard());
        out["w"] = M5.Display.width();
        out["h"] = M5.Display.height();
        out["disp_brightness"] = M5.Display.getBrightness();
        out["game_brightness"] = game::state().brightness;
        out["color_depth"] = static_cast<unsigned>(M5.Display.getColorDepth());
        out["aod_ui"] = stopwatch::ui::is_aod();
        bool aod_act = false, aod_hid = true;
        uint32_t aod_in_c = 0, aod_out_c = 0;
        stopwatch::ui::aod_debug(&aod_act, &aod_hid, &aod_in_c, &aod_out_c);
        out["aod_act"] = aod_act;
        out["aod_hid"] = aod_hid;
        out["aod_in_cnt"] = aod_in_c;
        out["aod_out_cnt"] = aod_out_c;
#ifdef DR_REG_SPI2_BASE
        out["spi2_user"] = *reinterpret_cast<volatile uint32_t *>(DR_REG_SPI2_BASE + 0x10);
        out["spi2_clock"] = *reinterpret_cast<volatile uint32_t *>(DR_REG_SPI2_BASE + 0x0C);
#endif
        out["screen"] = screen_name(stopwatch::ui::current());
        out["flush_count"] = ddiag.flush_count;
        out["flush_pixels"] = ddiag.flush_pixels;
        out["last_nonzero_px"] = ddiag.last_nonzero_px;
        out["first_nonzero_rgb"] = ddiag.first_nonzero_rgb;
        out["last_rect"] = String(ddiag.last_x1) + "," + String(ddiag.last_y1) + ".." +
                           String(ddiag.last_x2) + "," + String(ddiag.last_y2);
        out["dma_largest_b"] = static_cast<uint32_t>(
            heap_caps_get_largest_free_block(MALLOC_CAP_DMA));
        out["int_free_b"] = static_cast<uint32_t>(
            heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
        out["gpio38_te"] = gpio_get_level(GPIO_NUM_38);
        out["gpio39_cs"] = gpio_get_level(GPIO_NUM_39);
        out["gpio1_btnb"] = gpio_get_level(GPIO_NUM_1);
        out["gpio2_btna"] = gpio_get_level(GPIO_NUM_2);
        out["btna_pressed"] = M5.BtnA.isPressed();
        out["btnb_pressed"] = M5.BtnB.isPressed();
        out["touch_events"] = ddiag.touch_events;
        out["last_touch_x"] = ddiag.last_touch_x;
        out["last_touch_y"] = ddiag.last_touch_y;
        out["touch_enabled"] = M5.Touch.isEnabled();
        out["gpio39_out"] = static_cast<unsigned>((GPIO.out1.val >> (39 - 32)) & 1u);
        out["gpio39_en"] = static_cast<unsigned>((GPIO.enable1.val >> (39 - 32)) & 1u);

        // Measure 70 ms window on TE (GPIO38) to verify CO5300 active scanout (~60 Hz).
        uint32_t te_edges = 0;
        uint32_t te_high = 0;
        int prev_te = gpio_get_level(GPIO_NUM_38);
        const int64_t te_t0 = esp_timer_get_time();
        while ((esp_timer_get_time() - te_t0) < 70000LL) {
            const int cur = gpio_get_level(GPIO_NUM_38);
            if (cur) ++te_high;
            if (cur != prev_te) {
                ++te_edges;
                prev_te = cur;
            }
        }
        out["te_edges_70ms"] = te_edges;
        out["te_high_samples"] = te_high;

        // Read back M5.Display framebuffer across a 16x16 grid.
        uint16_t grid_nonzero = 0;
        const int pw = M5.Display.width();
        const int ph = M5.Display.height();
        if (pw > 0 && ph > 0) {
            for (int gy = 0; gy < 16; ++gy) {
                const int py = (gy * ph) / 16 + ph / 32;
                for (int gx = 0; gx < 16; ++gx) {
                    const int px = (gx * pw) / 16 + pw / 32;
                    if (M5.Display.readPixel(px, py) != 0u) {
                        ++grid_nonzero;
                    }
                }
            }
            out["fb_grid_nonzero"] = grid_nonzero;
            out["fb_center"] = M5.Display.readPixel(pw / 2, ph / 2);
            out["fb_top"] = M5.Display.readPixel(pw / 2, 48);
            out["fb_bottom"] = M5.Display.readPixel(pw / 2, ph - 48);

            const int xs[] = {20, 60, 120, 150, 180, 210, 234, 250, 280, 320, 380, 420};
            JsonArray row_arr = out["row234"].to<JsonArray>();
            for (int x : xs) row_arr.add(M5.Display.readPixel(x, 234));

            const int ys[] = {20, 48, 75, 110, 150, 200, 234, 280, 328, 385, 420, 450};
            JsonArray col_arr = out["col234"].to<JsonArray>();
            for (int y : ys) col_arr.add(M5.Display.readPixel(234, y));

            // Full 468x468 framebuffer census using a heap scanline (avoid large stack array).
            uint16_t * row_buf = static_cast<uint16_t *>(
                heap_caps_malloc(468 * sizeof(uint16_t), MALLOC_CAP_8BIT));
            uint32_t cnt_zero = 0;
            uint32_t cnt_bg = 0;
            uint32_t cnt_other = 0;
            uint16_t sample_other[6] = {};
            uint8_t other_seen = 0;
            if (row_buf != nullptr) {
                for (int y = 0; y < ph && y < 468; ++y) {
                    const int w = (pw > 468) ? 468 : pw;
                    M5.Display.readRect(0, y, w, 1, row_buf);
                    for (int x = 0; x < w; ++x) {
                        const uint16_t p = row_buf[x];
                        if (p == 0u) {
                            ++cnt_zero;
                        } else if (p == 2147u || p == 25352u) {
                            ++cnt_bg;
                        } else {
                            ++cnt_other;
                            bool dup = false;
                            for (uint8_t k = 0; k < other_seen; ++k) {
                                if (sample_other[k] == p) { dup = true; break; }
                            }
                            if (!dup && other_seen < 6) {
                                sample_other[other_seen++] = p;
                            }
                        }
                    }
                }
                heap_caps_free(row_buf);
            }
            out["fb_zero"] = cnt_zero;
            out["fb_2147"] = cnt_bg;
            out["fb_other"] = cnt_other;
            JsonArray samp = out["fb_samples"].to<JsonArray>();
            for (uint8_t k = 0; k < other_seen; ++k) samp.add(sample_other[k]);
        }

        lv_obj_t * act = lv_screen_active();
        if (act != nullptr) {
            const uint32_t cnt = lv_obj_get_child_count(act);
            out["scr_children"] = cnt;
            JsonArray kids = out["children"].to<JsonArray>();
            for (uint32_t i = 0; i < cnt && i < 8; ++i) {
                lv_obj_t * ch = lv_obj_get_child(act, static_cast<int32_t>(i));
                if (ch == nullptr) continue;
                lv_area_t ca{};
                lv_obj_get_coords(ch, &ca);
                JsonObject ko = kids.add<JsonObject>();
                ko["i"] = i;
                ko["hid"] = lv_obj_is_hidden(ch);
                ko["w"] = static_cast<int>(ca.x2 - ca.x1 + 1);
                ko["h"] = static_cast<int>(ca.y2 - ca.y1 + 1);
                ko["sub"] = lv_obj_get_child_count(ch);
                ko["opa"] = static_cast<int>(lv_obj_get_style_bg_opa(ch, LV_PART_MAIN));
                ko["bg"] = lv_color_to_u32(lv_obj_get_style_bg_color(ch, LV_PART_MAIN));
                if (i == 1) {
                    JsonArray mods = ko["mods"].to<JsonArray>();
                    const uint32_t sc = lv_obj_get_child_count(ch);
                    for (uint32_t m = 0; m < sc && m < 6; ++m) {
                        lv_obj_t * mc = lv_obj_get_child(ch, static_cast<int32_t>(m));
                        JsonObject mo = mods.add<JsonObject>();
                        mo["m"] = m;
                        mo["hid"] = lv_obj_is_hidden(mc);
                        mo["sub"] = lv_obj_get_child_count(mc);
                    }
                }
            }
        }

        // Direct internal I2C + IOE1 + PM1 probe.
        const uint8_t ioe_addr = ddiag.expander_addr ? ddiag.expander_addr : 0x4F;
        out["ioe_addr"] = ioe_addr;
        uint8_t ioe_uid[2] = {};
        uint8_t mode_l = 0, mode_h = 0, out_l = 0, out_h = 0;
        uint8_t in_l = 0, in_h = 0, drv_l = 0, drv_h = 0, i2c_cfg = 0;
        const bool ioe_ok =
            m5::In_I2C.readRegister(ioe_addr, 0x00, ioe_uid, 2, 100000) &&
            m5::In_I2C.readRegister(ioe_addr, 0x03, &mode_l, 1, 100000) &&
            m5::In_I2C.readRegister(ioe_addr, 0x04, &mode_h, 1, 100000) &&
            m5::In_I2C.readRegister(ioe_addr, 0x05, &out_l, 1, 100000) &&
            m5::In_I2C.readRegister(ioe_addr, 0x06, &out_h, 1, 100000) &&
            m5::In_I2C.readRegister(ioe_addr, 0x07, &in_l, 1, 100000) &&
            m5::In_I2C.readRegister(ioe_addr, 0x08, &in_h, 1, 100000) &&
            m5::In_I2C.readRegister(ioe_addr, 0x13, &drv_l, 1, 100000) &&
            m5::In_I2C.readRegister(ioe_addr, 0x14, &drv_h, 1, 100000) &&
            m5::In_I2C.readRegister(ioe_addr, 0x23, &i2c_cfg, 1, 100000);
        out["ioe_ok"] = ioe_ok;
        out["ioe_uid"] = (static_cast<uint16_t>(ioe_uid[1]) << 8) | ioe_uid[0];
        out["ioe_mode_l"] = mode_l;
        out["ioe_out_l"] = out_l;
        out["ioe_in_l"] = in_l;
        out["ioe_drv_l"] = drv_l;
        out["ioe_mode_h"] = mode_h;
        out["ioe_out_h"] = out_h;
        out["ioe_in_h"] = in_h;
        out["ioe_drv_h"] = drv_h;
        out["ioe_i2c_cfg"] = i2c_cfg;

        uint8_t pm_id = 0, pm_04 = 0, pm_05 = 0, pm_06 = 0, pm_09 = 0, pm_0a = 0;
        uint8_t pm_10 = 0, pm_11 = 0, pm_12 = 0;
        const bool pm_ok =
            m5::In_I2C.readRegister(0x6E, 0x00, &pm_id, 1, 100000) &&
            m5::In_I2C.readRegister(0x6E, 0x04, &pm_04, 1, 100000) &&
            m5::In_I2C.readRegister(0x6E, 0x05, &pm_05, 1, 100000) &&
            m5::In_I2C.readRegister(0x6E, 0x06, &pm_06, 1, 100000) &&
            m5::In_I2C.readRegister(0x6E, 0x09, &pm_09, 1, 100000) &&
            m5::In_I2C.readRegister(0x6E, 0x0A, &pm_0a, 1, 100000) &&
            m5::In_I2C.readRegister(0x6E, 0x10, &pm_10, 1, 100000) &&
            m5::In_I2C.readRegister(0x6E, 0x11, &pm_11, 1, 100000) &&
            m5::In_I2C.readRegister(0x6E, 0x12, &pm_12, 1, 100000);
        out["pm1_ok"] = pm_ok;
        out["pm1_id"] = pm_id;
        out["pm1_04_src"] = pm_04;
        out["pm1_05_wake"] = pm_05;
        out["pm1_06"] = pm_06;
        out["pm1_09"] = pm_09;
        out["pm1_0a"] = pm_0a;
        out["pm1_10_mode"] = pm_10;
        out["pm1_11_out"] = pm_11;
        out["pm1_12_in"] = pm_12;

        uint8_t dummy = 0;
        out["ack_touch_15"] = m5::In_I2C.readRegister(0x15, 0x00, &dummy, 1, 100000);
        out["ack_touch_5a"] = m5::In_I2C.readRegister(0x5A, 0x00, &dummy, 1, 100000);
        emit_json(out);
        return;
    }

    if (strcmp(cmd, "panel_test") == 0) {
        const char * mode = "bars";
        JsonDocument body;
        if (payload != nullptr) {
            // A malformed payload must not fall back to the default pattern.
            if (!app::parse_object_payload(payload, body)) {
                out["ok"] = false;
                out["error"] = "invalid_json";
                emit_json(out);
                return;
            }
            if (body["mode"].is<const char *>()) mode = body["mode"].as<const char *>();
        }
        if (strcmp(mode, "wake") == 0) {
            res->exit_aod_requested = true;
            res->wake_requested = true;
            stopwatch::ui::set_aod(false, ctx.time_hour, ctx.time_minute, ctx.time_valid);
            M5.Display.wakeup();
            M5.Display.setBrightness(220);
            lv_obj_invalidate(lv_screen_active());
            out["ok"] = true;
            out["mode"] = mode;
            emit_json(out);
            return;
        }
        if (strcmp(mode, "white") == 0) {
            M5.Display.wakeup();
            M5.Display.setBrightness(240);
            M5.Display.fillScreen(0xFFFF);
            M5.Display.display();
            out["ok"] = true;
            out["mode"] = mode;
            out["fb_center"] = M5.Display.readPixel(234, 234);
            emit_json(out);
            return;
        }
        if (strcmp(mode, "bars") == 0) {
            M5.Display.wakeup();
            M5.Display.setBrightness(240);
            M5.Display.fillScreen(0x0000);
            M5.Display.fillCircle(234, 234, 210, 0xFFFF);
            M5.Display.fillRect(114, 140, 240, 50, 0xF800);
            M5.Display.fillRect(114, 208, 240, 50, 0x07E0);
            M5.Display.fillRect(114, 276, 240, 50, 0x001F);
            M5.Display.display();
            out["ok"] = true;
            out["mode"] = mode;
            out["fb_center"] = M5.Display.readPixel(234, 234);
            emit_json(out);
            return;
        }
        if (strcmp(mode, "reinit") == 0) {
            M5.Display.wakeup();
            M5.Display.init();
            M5.Display.setBrightness(240);
            M5.Display.fillCircle(234, 234, 210, 0xFFFF);
            M5.Display.fillRect(114, 208, 240, 50, 0x07E0);
            M5.Display.display();
            out["ok"] = true;
            out["mode"] = mode;
            out["fb_center"] = M5.Display.readPixel(234, 234);
            emit_json(out);
            return;
        }
        if (strcmp(mode, "cs_bars") == 0) {
            M5.Display.wakeup();
            M5.Display.setBrightness(240);
            auto * panel = M5.Display.panel();
            auto * bus = (panel != nullptr) ? panel->getBus() : nullptr;
            if (bus != nullptr) bus->beginTransaction();
            M5.Display.fillScreen(0x0000);
            M5.Display.fillCircle(234, 234, 210, 0xFFFF);
            M5.Display.fillRect(114, 140, 240, 50, 0xF800);
            M5.Display.fillRect(114, 208, 240, 50, 0x07E0);
            M5.Display.fillRect(114, 276, 240, 50, 0x001F);
            M5.Display.display();
            if (bus != nullptr) {
                bus->wait();
                gpio_set_level(GPIO_NUM_39, 1);
                bus->endTransaction();
            }
            out["ok"] = true;
            out["mode"] = mode;
            out["gpio39_out"] = static_cast<unsigned>((GPIO.out1.val >> (39 - 32)) & 1u);
            emit_json(out);
            return;
        }
        out["ok"] = false;
        out["error"] = "unknown_mode";
        emit_json(out);
        return;
    }

#if STOPWATCH_BENCH
    if (strcmp(cmd, "reset_perf") == 0) {
        bench::reset();
        out["ok"] = true;
        emit_json(out);
        return;
    }
    if (strcmp(cmd, "get_perf") == 0) {
        const auto s = bench::snapshot();
        out["ok"] = true;
        out["window_ms"] = s.window_ms;
        out["loop_count"] = s.loop_count;
        out["loop_avg_us"] = s.loop_avg_us;
        out["loop_max_us"] = s.loop_max_us;
        out["loop_hz"] = s.loop_hz;
        out["draw_count"] = s.draw_count;
        out["draw_fast_count"] = s.draw_fast_count;
        out["draw_full_count"] = s.draw_full_count;
        out["draw_avg_us"] = s.draw_avg_us;
        out["draw_max_us"] = s.draw_max_us;
        out["lvgl_count"] = s.lvgl_count;
        out["lvgl_avg_us"] = s.lvgl_avg_us;
        out["lvgl_max_us"] = s.lvgl_max_us;
        out["flush_count"] = s.flush_count;
        out["flush_frames"] = s.flush_frames;
        out["flush_avg_us"] = s.flush_avg_us;
        out["flush_max_us"] = s.flush_max_us;
        out["flush_avg_px"] = s.flush_avg_px;
        out["flush_fps"] = s.flush_fps;
        if (ctx.power != nullptr) {
            out["dram_kb"] = ctx.power->free_dram_kb;
            out["psram_kb"] = ctx.power->free_psram_kb;
            out["cpu_mhz"] = ctx.power->cpu_mhz;
        }
        emit_json(out);
        return;
    }
    if (strcmp(cmd, "bench_idle") == 0) {
        res->wake_requested = true;
        res->exit_aod_requested = true;
        res->bench_mode_changed = true;
        res->bench_active = false;
        stopwatch::ui::show(stopwatch::ui::Screen::Stage);
        bench::reset();
        out["ok"] = true;
        emit_json(out);
        return;
    }
    if (strcmp(cmd, "bench_active") == 0) {
        res->wake_requested = true;
        res->exit_aod_requested = true;
        res->bench_mode_changed = true;
        res->bench_active = true;
        stopwatch::ui::show(stopwatch::ui::Screen::Stage);
        bench::reset();
        out["ok"] = true;
        emit_json(out);
        return;
    }
#endif

    out["ok"] = false;
    out["error"] = "unknown_cmd";
    emit_json(out);
}

}  // namespace

SerialPollResult poll_serial(const SerialRuntimeContext & ctx) {
    SerialPollResult res{};
    while (Serial.available() > 0) {
        const int c = Serial.read();
        if (c < 0) break;
        if (c == '\r') continue;
        if (c == '\n') {
            s_rx_buf[s_rx_len] = '\0';
            if (s_rx_len > 0 && !s_rx_overflow) {
                handle_command(s_rx_buf, ctx, &res);
            }
            s_rx_len = 0;
            s_rx_overflow = false;
        } else if (s_rx_overflow) {
            // Drop the rest of an oversized line: restarting mid-line ran its
            // tail as a fresh command.
        } else if (s_rx_len + 1 < sizeof(s_rx_buf)) {
            s_rx_buf[s_rx_len++] = static_cast<char>(c);
        } else {
            s_rx_len = 0;
            s_rx_overflow = true;
        }
    }
    return res;
}

}  // namespace hw
}  // namespace stopwatch
