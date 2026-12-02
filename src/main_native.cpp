// ---------------------------------------------------------------------------
//  main_native.cpp — PC simulator entry point ([env:native], SDL2)
//
//  Renders the exact 468 x 468 round AMOLED panel on the Windows desktop so
//  the UI can be verified before it is ever flashed to the device.
//
//  Selected through `build_src_filter` in platformio.ini:
//      [env:native]           -> +<main_native.cpp>  -<main_esp32.cpp>
//      [env:m5stack-stopwatch] -> +<main_esp32.cpp>   -<main_native.cpp>
// ---------------------------------------------------------------------------
#include <chrono>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <thread>

#include <direct.h>

#define SDL_MAIN_HANDLED
#include <SDL.h>

#include "app/watch_telemetry.h"
#include "game/game.h"
#include "hw/hw_feedback.h"
#include "hw/hw_hal.h"
#include "lvgl.h"
#include "ui/ui_main.h"
#include "ui/ui_theme.h"

namespace {

using Clock = std::chrono::steady_clock;

constexpr uint32_t kSaveCapacity = 256;

uint8_t s_blob[kSaveCapacity];
uint8_t s_last_good_blob[game::kSaveBlobSize];
bool s_has_last_good_save = false;
bool s_recovered_primary = false;

// ---------------------------------------------------------------------------
//  Input
// ---------------------------------------------------------------------------

void handle_key(uint32_t sym) {
    switch (sym) {
        case SDLK_1: stopwatch::ui::on_key(stopwatch::ui::Key::Day, 0); break;
        case SDLK_2: stopwatch::ui::on_key(stopwatch::ui::Key::Sunset, 0); break;
        case SDLK_3: stopwatch::ui::on_key(stopwatch::ui::Key::Night, 0); break;
        case SDLK_d: stopwatch::ui::on_key(stopwatch::ui::Key::Debug, 0); break;
        case SDLK_w: stopwatch::ui::on_key(stopwatch::ui::Key::Steps, 0); break;
        case SDLK_h: stopwatch::ui::on_key(stopwatch::ui::Key::PetHug, 0); break;
        case SDLK_o: {
            const bool next = !stopwatch::ui::is_aod();
            stopwatch::ui::set_aod(next, stopwatch::ui::clock_hour(),
                                   stopwatch::ui::clock_minute(),
                                   stopwatch::ui::clock_valid());
            break;
        }
        case SDLK_p: {
            char path[512];
            snprintf(path, sizeof(path), "pixelpocket_%lu.png", (unsigned long)::time(nullptr));
            if (hw::save_screenshot(path)) {
                printf("Screenshot written to %s\n", path);
                fflush(stdout);
            }
            break;
        }
        default:
            break;
    }
}

void handle_input(const hw::InputEvent & ev) {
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
        case hw::InputKind::Key:
            handle_key(ev.param);
            break;
        default:
            break;
    }
}

// ---------------------------------------------------------------------------
//  Persistence
// ---------------------------------------------------------------------------

void save_game() {
    const uint32_t length = game::save_pack(s_blob, sizeof(s_blob));
    if (length != game::kSaveBlobSize) {
        fprintf(stderr, "[sim] save packing failed\n");
        return;
    }

    if (s_has_last_good_save && !s_recovered_primary &&
        !hw::store_backup_blob(s_last_good_blob, game::kSaveBlobSize)) {
        fprintf(stderr, "[sim] save backup write failed; primary preserved\n");
        return;
    }
    if (!hw::store_blob(s_blob, length)) {
        fprintf(stderr, "[sim] primary save write failed\n");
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
    const uint32_t backup_length =
        hw::load_backup_blob(s_blob, sizeof(s_blob));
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

// ---------------------------------------------------------------------------
//  Automated visual QA
// ---------------------------------------------------------------------------

void render_frames(int count) {
    for (int i = 0; i < count; ++i) {
        lv_tick_inc(16);
        game::tick(16);
        stopwatch::ui::tick(16);
        lv_timer_handler();
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
}

bool shot(const char * dir, const char * name) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    if (hw::save_screenshot(path)) {
        printf("  %s\n", path);
        return true;
    }
    printf("  FAILED to write %s\n", path);
    fflush(stdout);
    return false;
}

bool qa_shots(const char * dir, uint32_t seed) {
    printf("Rendering QA screenshots into %s (seed=0x%08lX)\n",
           dir, static_cast<unsigned long>(seed));
    fflush(stdout);
    game::minigame_seed(seed);
    stopwatch::ui::set_clock(12, 34, true);
    stopwatch::ui::set_battery(100);
    stopwatch::ui::set_aod(false, 12, 34, true);

    // 01 - the title screen with the species carousel.
    game::reset(game::Species::Pyrobit);
    stopwatch::ui::show(stopwatch::ui::Screen::Title);
    render_frames(12);
    if (!shot(dir, "01_title_eggs.png")) return false;

    // 02 - the live stage during the day.
    game::apply(game::Action::DebugHatch, 0);
    game::apply(game::Action::DebugSetLevel, 12);
    game::apply(game::Action::DebugCoins, 0);
    game::apply(game::Action::DebugTimeOfDay, 0);
    stopwatch::ui::show(stopwatch::ui::Screen::Stage);
    render_frames(16);
    if (!shot(dir, "02_stage_day.png")) return false;

    // 03 - the same stage at night.
    game::apply(game::Action::DebugTimeOfDay, 2);
    render_frames(16);
    if (!shot(dir, "03_stage_night.png")) return false;

    // 04 - a mini-game.
    game::apply(game::Action::DebugTimeOfDay, 0);
    game::minigame_start(game::MiniGameKind::BerryCatch);
    stopwatch::ui::show(stopwatch::ui::Screen::MiniGame);
    render_frames(30);
    if (!shot(dir, "04_minigame.png")) return false;
    game::minigame_stop();

    // 05 - the evolution cinematic.
    game::apply(game::Action::DebugSetLevel, 100);
    stopwatch::ui::show(stopwatch::ui::Screen::Evolution);
    render_frames(16);
    if (!shot(dir, "05_evolution_lv100.png")) return false;

    // 06 - the stats and trophy dex.
    stopwatch::ui::show(stopwatch::ui::Screen::Stats);
    render_frames(16);
    if (!shot(dir, "06_stats_dex.png")) return false;

    stopwatch::ui::show(stopwatch::ui::Screen::Stage);
    stopwatch::ui::on_key(stopwatch::ui::Key::PetHug, 0);
    render_frames(4);
    if (!shot(dir, "07_pet_hug.png")) return false;

    stopwatch::ui::set_aod(true, 12, 34, true);
    render_frames(4);
    if (!shot(dir, "08_aod_dim.png")) return false;
    stopwatch::ui::set_aod(false, 12, 34, true);

    printf("QA screenshots done.\n");
    fflush(stdout);
    return true;
}

void update_test_crc(uint8_t * blob) {
    const uint32_t checksum = game::crc32(blob, game::kSaveBlobSize - 4);
    for (uint32_t i = 0; i < 4; ++i) {
        blob[game::kSaveBlobSize - 4 + i] =
            static_cast<uint8_t>((checksum >> (i * 8)) & 0xFFu);
    }
}

bool run_save_tests() {
    unsigned passed = 0;
    unsigned failed = 0;
    const auto check = [&passed, &failed](const char * name, bool ok) {
        printf("[%s] %s\n", ok ? "PASS" : "FAIL", name);
        if (ok) ++passed;
        else ++failed;
    };

    uint8_t expected[game::kSaveBlobSize];
    game::reset(game::Species::Ghosted);
    game::apply(game::Action::DebugHatch, 0);
    game::apply(game::Action::SetBrightness, 42);
    game::apply(game::Action::ToggleVoice, 0);
    game::add_steps(37);
    game::tick(2345);
    const uint32_t packed = game::save_pack(expected, sizeof(expected));
    check("packs the current save format", packed == game::kSaveBlobSize);
    check("rejects a null output buffer",
          game::save_pack(nullptr, sizeof(expected)) == 0);
    uint8_t short_buffer[game::kSaveBlobSize - 1];
    check("rejects a too-small output buffer",
          game::save_pack(short_buffer, sizeof(short_buffer)) == 0);
    if (packed != game::kSaveBlobSize) return false;

    game::reset(game::Species::Pyrobit);
    const bool restored = game::save_unpack(expected, packed);
    uint8_t restored_blob[game::kSaveBlobSize];
    const uint32_t restored_size =
        game::save_pack(restored_blob, sizeof(restored_blob));
    check("round-trips valid state", restored &&
          restored_size == packed &&
          memcmp(expected, restored_blob, packed) == 0);
    if (!restored) return false;

    const auto unchanged = [&]() {
        uint8_t current[game::kSaveBlobSize];
        const uint32_t size = game::save_pack(current, sizeof(current));
        return size == packed && memcmp(expected, current, packed) == 0;
    };

    bool all_truncations_rejected = true;
    for (uint32_t length = 0; length < game::kSaveBlobSize; ++length) {
        if (game::save_unpack(expected, length)) {
            all_truncations_rejected = false;
            break;
        }
    }
    check("rejects every truncated blob without changing state",
          all_truncations_rejected && unchanged());

    uint8_t oversized_blob[game::kSaveBlobSize + 1];
    memcpy(oversized_blob, expected, sizeof(expected));
    oversized_blob[game::kSaveBlobSize] = 0;
    check("rejects oversized blobs without changing state",
          !game::save_unpack(oversized_blob, sizeof(oversized_blob)) &&
          unchanged());

    uint8_t candidate[game::kSaveBlobSize];
    memcpy(candidate, expected, sizeof(candidate));
    candidate[0] ^= 0xFF;
    check("rejects an invalid magic without changing state",
          !game::save_unpack(candidate, sizeof(candidate)) && unchanged());

    memcpy(candidate, expected, sizeof(candidate));
    candidate[4] = static_cast<uint8_t>(game::kSaveVersion + 1);
    check("rejects an unsupported version without changing state",
          !game::save_unpack(candidate, sizeof(candidate)) && unchanged());

    const auto reject_header_size = [&](uint16_t size) {
        memcpy(candidate, expected, sizeof(candidate));
        candidate[6] = static_cast<uint8_t>(size & 0xFF);
        candidate[7] = static_cast<uint8_t>(size >> 8);
        return !game::save_unpack(candidate, sizeof(candidate)) && unchanged();
    };
    check("rejects undersized declared lengths safely",
          reject_header_size(0) && reject_header_size(3));
    check("rejects non-exact declared lengths",
          reject_header_size(game::kSaveBlobSize - 1) &&
          reject_header_size(game::kSaveBlobSize + 1));

    memcpy(candidate, expected, sizeof(candidate));
    candidate[20] ^= 0x01;
    check("rejects a CRC mismatch without changing state",
          !game::save_unpack(candidate, sizeof(candidate)) && unchanged());

    const auto reject_field = [&](const char * name, uint32_t offset,
                                  uint8_t value) {
        memcpy(candidate, expected, sizeof(candidate));
        candidate[offset] = value;
        update_test_crc(candidate);
        check(name, !game::save_unpack(candidate, sizeof(candidate)) &&
                    unchanged());
    };
    reject_field("rejects an out-of-range species", 8,
                 static_cast<uint8_t>(game::kSpeciesCount));
    reject_field("rejects an out-of-range stage", 9,
                 static_cast<uint8_t>(game::kStageCount));
    reject_field("rejects an invalid hatched flag", 10, 2);
    reject_field("rejects invalid hatch progress", 11, 101);
    reject_field("rejects an invalid level", 12, 0);
    reject_field("rejects an out-of-range stat", 21, 101);
    reject_field("rejects an invalid sickness flag", 26, 2);
    reject_field("rejects an out-of-range poop count", 27, 4);
    reject_field("rejects an invalid hat", 40,
                 static_cast<uint8_t>(game::kHatCount));
    reject_field("rejects an invalid settings flag", 43, 2);
    reject_field("rejects brightness outside the supported range", 47, 9);

    memcpy(candidate, expected, sizeof(candidate));
    candidate[41] = 0x01;
    candidate[42] = 0x80;
    update_test_crc(candidate);
    check("rejects unknown wardrobe bits without changing state",
          !game::save_unpack(candidate, sizeof(candidate)) && unchanged());

    memcpy(candidate, expected, sizeof(candidate));
    candidate[48] = 0x00;
    candidate[49] = 0x04;
    update_test_crc(candidate);
    check("rejects unknown trophy bits without changing state",
          !game::save_unpack(candidate, sizeof(candidate)) && unchanged());

    memcpy(candidate, expected, sizeof(candidate));
    candidate[50] = 0x00;
    candidate[51] = 0x04;
    update_test_crc(candidate);
    check("rejects unknown legend bits without changing state",
          !game::save_unpack(candidate, sizeof(candidate)) && unchanged());

    game::reset(game::Species::Ghosted);
    game::tick(999);
    const bool no_early_second = game::state().stats.age_seconds == 0;
    game::tick(1);
    const bool first_second = game::state().stats.age_seconds == 1;
    game::tick(999);
    game::tick(1);
    check("age preserves sub-second tick remainders",
          no_early_second && first_second &&
          game::state().stats.age_seconds == 2);

    game::reset(game::Species::Ghosted);
    game::tick(600);
    game::reset(game::Species::Ghosted);
    game::tick(500);
    const bool reset_cleared_remainder = game::state().stats.age_seconds == 0;
    game::tick(500);
    check("reset clears the partial age interval",
          reset_cleared_remainder && game::state().stats.age_seconds == 1);

    game::reset(game::Species::Ghosted);
    bool event_queue_ok = true;
    for (uint16_t i = 0; i < game::kEventQueueCapacity; ++i) {
        event_queue_ok = game::event_push(
            game::EventKind::ToneClick, static_cast<uint8_t>(i)) &&
            event_queue_ok;
    }
    const bool rejects_event_when_full =
        !game::event_push(game::EventKind::ToneCoin);
    game::Event queued_event;
    for (uint16_t i = 0; i < game::kEventQueueCapacity; ++i) {
        const bool popped = game::event_pop(&queued_event);
        event_queue_ok = popped &&
            queued_event.kind == game::EventKind::ToneClick &&
            queued_event.param == static_cast<uint8_t>(i) &&
            event_queue_ok;
    }
    check("event queue preserves FIFO order and reports overflow",
          event_queue_ok && rejects_event_when_full &&
          !game::event_pop(&queued_event));

    game::reset(game::Species::Pebblex);
    game::add_steps(300);
    const uint16_t pebblex_bit =
        static_cast<uint16_t>(1u << static_cast<int>(game::Species::Pebblex));
    check("300 steps hatch the egg and award steps",
          game::state().hatched && game::state().hatch_progress == 100 &&
          game::state().stats.total_steps == 300 &&
          game::state().stats.coins == 60 &&
          (game::state().trophies & pebblex_bit) != 0);

    game::reset(game::Species::Ghosted);
    const uint32_t level_one_xp = game::xp_to_next(game::state().level);
    const bool level_action =
        game::apply(game::Action::DebugLevelUp, 0);
    check("level-up action advances exactly one level",
          level_action && game::state().level == 2 &&
          game::state().xp == 0 &&
          game::state().xp_total == level_one_xp);

    game::reset(game::Species::Ghosted);
    game::minigame_seed(0x1234u);
    const uint32_t coins_before_game = game::state().stats.coins;
    const uint32_t xp_before_game = game::state().xp_total;
    const bool memory_started =
        game::minigame_start(game::MiniGameKind::RetroMemory);
    const uint8_t target_pad = game::minigame_state().sequence[0];
    game::tick(320);
    game::tick(140);
    game::minigame_input(game::Action::MiniMemoryPad, target_pad);
    const bool round_awarded = game::minigame_state().coins == 2 &&
        game::minigame_state().xp > 0;
    game::minigame_stop();
    const uint32_t coins_after_stop = game::state().stats.coins;
    const uint32_t xp_after_stop = game::state().xp_total;
    game::minigame_stop();
    check("mini-game rewards bank once when stopped",
          memory_started && round_awarded &&
          coins_after_stop == coins_before_game + 2 &&
          game::state().stats.coins == coins_after_stop &&
          xp_after_stop > xp_before_game &&
          game::state().xp_total == xp_after_stop);

    game::reset(game::Species::Ghosted);
    game::apply(game::Action::DebugHatch, 0);
    game::apply(game::Action::DebugSetLevel, 25);
    game::apply(game::Action::SetBrightness, 42);
    const uint32_t scenario_save_size = game::save_pack(
        expected, sizeof(expected));
    game::reset(game::Species::Pyrobit);
    const bool scenario_restored =
        game::save_unpack(expected, scenario_save_size);
    check("progression scenario survives save and restore",
          scenario_restored &&
          game::state().species == game::Species::Ghosted &&
          game::state().hatched && game::state().level == 25 &&
          game::state().brightness == 42);

    while (game::event_pop(&queued_event)) {}
    game::wipe_save();
    const bool wipe_announced =
        game::event_pop(&queued_event) &&
        queued_event.kind == game::EventKind::SaveErased;
    check("full wipe signals the platform to erase both save slots",
          wipe_announced);

    game::reset(game::Species::Ghosted);
    game::minigame_seed(0);
    const bool first_started =
        game::minigame_start(game::MiniGameKind::RetroMemory);
    const uint8_t first_pad = game::minigame_state().sequence[0];
    game::minigame_stop();
    game::reset(game::Species::Ghosted);
    game::minigame_seed(0);
    const bool second_started =
        game::minigame_start(game::MiniGameKind::RetroMemory);
    const bool same_pad = first_pad == game::minigame_state().sequence[0];
    game::minigame_stop();
    check("zero-seed replay uses a non-degenerate deterministic stream",
          first_started && second_started && same_pad && first_pad != 0);

    // MiniBerryMovePct clamping and instant position tracking.
    game::reset(game::Species::Ghosted);
    game::minigame_seed(0x4242u);
    const bool berry_ok = game::minigame_start(game::MiniGameKind::BerryCatch);
    game::minigame_input(game::Action::MiniBerryMovePct, 140);
    const int16_t clamped_hi = game::minigame_state().pet_x;
    game::minigame_input(game::Action::MiniBerryMovePct, 35);
    const int16_t moved_mid = game::minigame_state().pet_x;
    game::minigame_stop();
    check("berry catch pointer positioning clamps and updates cleanly",
          berry_ok && clamped_hi == 100 && moved_mid == 35);

    // DeviceConfig JSON patching & clamping + LogRing FIFO rollover.
    app::DeviceConfig cfg;
    JsonDocument patch_doc;
    deserializeJson(patch_doc,
                    "{\"aod_timeout_s\":20,\"sleep_timeout_s\":10,"
                    "\"tilt_wake_enabled\":false,\"quiet_hours_enabled\":true}");
    const bool patched = app::parse_config_patch(patch_doc.as<JsonObjectConst>(), cfg);
    check("device config clamps sleep >= aod + 5 and updates flags",
          patched && cfg.aod_timeout_s == 20 && cfg.sleep_timeout_s == 25 &&
          !cfg.tilt_wake_enabled && cfg.quiet_hours_enabled);

    app::LogRing ring;
    for (uint32_t i = 0; i < 30u; ++i) {
        ring.pushf(i * 100u, "evt-%lu", static_cast<unsigned long>(i));
    }
    check("log ring caps at capacity 24 in chronological order",
          ring.count() == app::LogRing::kCapacity &&
          strcmp(ring.at(0).msg, "evt-6") == 0 &&
          strcmp(ring.at(ring.count() - 1).msg, "evt-29") == 0);

    printf("Save/QA tests: %u passed, %u failed.\n", passed, failed);
    fflush(stdout);
    return failed == 0;
}

bool run_storage_tests() {
    unsigned passed = 0;
    unsigned failed = 0;
    const auto check = [&passed, &failed](const char * name, bool ok) {
        printf("[%s] %s\n", ok ? "PASS" : "FAIL", name);
        if (ok) ++passed;
        else ++failed;
    };

    uint8_t first[game::kSaveBlobSize];
    uint8_t second[game::kSaveBlobSize];
    uint8_t loaded[game::kSaveBlobSize];
    hw::erase_blob();

    game::reset(game::Species::Ghosted);
    game::apply(game::Action::DebugHatch, 0);
    const uint32_t first_size = game::save_pack(first, sizeof(first));
    const bool first_written = first_size == sizeof(first) &&
        hw::store_blob(first, first_size);

    game::apply(game::Action::SetBrightness, 42);
    const uint32_t second_size = game::save_pack(second, sizeof(second));
    const bool backup_written =
        hw::store_backup_blob(first, first_size);
    const bool second_written = second_size == sizeof(second) &&
        hw::store_blob(second, second_size);
    const uint32_t primary_length =
        hw::load_blob(loaded, sizeof(loaded));
    const bool primary_is_newest = primary_length == sizeof(second) &&
        memcmp(loaded, second, sizeof(second)) == 0;
    check("writes a current save after preserving last known good",
          first_written && backup_written && second_written &&
          primary_is_newest);

    uint8_t corrupt[game::kSaveBlobSize];
    memcpy(corrupt, second, sizeof(corrupt));
    corrupt[20] ^= 0x80;
    const bool corruption_written =
        hw::store_blob(corrupt, sizeof(corrupt));
    s_has_last_good_save = false;
    s_recovered_primary = false;
    const SaveLoadResult recovered = corruption_written
        ? load_game()
        : SaveLoadResult::Invalid;
    check("recovers a corrupt primary from the backup",
          recovered == SaveLoadResult::Backup &&
          game::state().species == game::Species::Ghosted &&
          game::state().brightness == 80);

    save_game();
    const uint32_t recovered_primary_length =
        hw::load_blob(loaded, sizeof(loaded));
    uint8_t backup[game::kSaveBlobSize];
    const uint32_t backup_length =
        hw::load_backup_blob(backup, sizeof(backup));
    check("repairs primary without overwriting recovered backup",
          recovered_primary_length == sizeof(first) &&
          memcmp(loaded, first, sizeof(first)) == 0 &&
          backup_length == sizeof(first) &&
          memcmp(backup, first, sizeof(first)) == 0);

    uint8_t oversized[300] = {0};
    uint8_t short_read[16] = {0};
    const bool oversized_written =
        hw::store_blob(oversized, sizeof(oversized));
    check("reports an oversized stored blob without overflowing reads",
          oversized_written &&
          hw::load_blob(short_read, sizeof(short_read)) == sizeof(oversized));

    hw::erase_blob();
    check("erases primary and backup saves together",
          hw::load_blob(loaded, sizeof(loaded)) == 0 &&
          hw::load_backup_blob(backup, sizeof(backup)) == 0);

    printf("Storage tests: %u passed, %u failed.\n", passed, failed);
    fflush(stdout);
    return failed == 0;
}

}  // namespace

int main(int argc, char ** argv) {
    const char * qa_dir = nullptr;
    uint32_t qa_seed = 0x9e3779b9u;
    bool run_save_test_mode = false;
    bool run_storage_test_mode = false;
    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--qa-shots") == 0) {
            if (i + 1 >= argc) {
                printf("--qa-shots requires an output directory.\n");
                return 2;
            }
            qa_dir = argv[++i];
        }
        else if (strcmp(argv[i], "--qa-save-tests") == 0) {
            run_save_test_mode = true;
        }
        else if (strcmp(argv[i], "--qa-storage-tests") == 0) {
            run_storage_test_mode = true;
        }
        else if (strcmp(argv[i], "--qa-seed") == 0) {
            if (i + 1 >= argc) {
                printf("--qa-seed requires an integer value.\n");
                return 2;
            }
            const char * seed = argv[++i];
            char * end = nullptr;
            errno = 0;
            const unsigned long parsed = std::strtoul(seed, &end, 0);
            if (errno != 0 || end == seed || *end != '\0' ||
                parsed > 0xFFFFFFFFul) {
                printf("Invalid --qa-seed value: %s\n", seed);
                return 2;
            }
            qa_seed = static_cast<uint32_t>(parsed);
        }
    }

    if (run_save_test_mode) {
        if (qa_dir != nullptr || run_storage_test_mode) {
            printf("--qa-save-tests cannot be combined with --qa-shots.\n");
            return 2;
        }
        return run_save_tests() ? 0 : 1;
    }
    if (run_storage_test_mode) {
        if (qa_dir != nullptr) {
            printf("--qa-storage-tests cannot be combined with --qa-shots.\n");
            return 2;
        }
        return run_storage_tests() ? 0 : 1;
    }

    lv_init();

    // LVGL's SDL2 driver opens a window that matches the panel resolution.
    lv_display_t * display = lv_sdl_window_create(stopwatch::ui::kScreenSize,
                                                  stopwatch::ui::kScreenSize);
    if (display == nullptr) {
        printf("Could not create the SDL2 window. Is SDL2.dll on PATH?\n");
        fflush(stdout);
        return 1;
    }
    lv_sdl_window_set_title(display, "PIXELPOCKET COLOR - 468x468 round preview");
    lv_sdl_mouse_create();

    hw::set_native_window(lv_sdl_window_get_window(display),
                          lv_sdl_window_get_renderer(display));

    const SaveLoadResult load_result =
        (qa_dir == nullptr) ? load_game() : SaveLoadResult::Fresh;
    const bool has_save = load_result == SaveLoadResult::Primary ||
                          load_result == SaveLoadResult::Backup;
    if (!has_save) {
        game::reset(game::Species::Pyrobit);
    }

    hw::begin();

    stopwatch::ui::create(lv_screen_active());
    stopwatch::ui::show(has_save ? stopwatch::ui::Screen::Stage : stopwatch::ui::Screen::Title);
    if (load_result == SaveLoadResult::Backup) {
        stopwatch::ui::notify_save_recovery(true);
    }
    else if (load_result == SaveLoadResult::Invalid) {
        stopwatch::ui::notify_save_recovery(false);
    }

    if (qa_dir != nullptr) {
        _mkdir(qa_dir);
        return qa_shots(qa_dir, qa_seed) ? 0 : 1;
    }

    uint32_t last_ms = hw::millis();
    uint32_t save_timer = 0;
    uint32_t battery_timer = 0;
    uint8_t last_brightness = game::state().brightness;

    printf("PIXELPOCKET COLOR simulator running.\n");
    printf("  Left / A            = BtnA\n");
    printf("  Right / B / Enter   = BtnB\n");
    printf("  S = shake   W = +steps   H = pet hug   D = debug   O = AOD dim\n");
    printf("  1 / 2 / 3 = day / sunset / night\n");
    printf("  P = screenshot       ESC = quit\n");
    fflush(stdout);

    {
        const time_t now_epoch = ::time(nullptr);
        if (const struct tm * tm_now = ::localtime(&now_epoch)) {
            stopwatch::ui::set_clock(static_cast<uint8_t>(tm_now->tm_hour),
                                     static_cast<uint8_t>(tm_now->tm_min), true);
        }
    }

    while (!hw::quit_requested()) {
        const uint32_t now = hw::millis();
        uint32_t delta = now - last_ms;
        last_ms = now;
        if (delta > 200u) delta = 200u;
        if (delta == 0u) delta = 1u;

        lv_tick_inc(delta);

        hw::InputEvent ev;
        while (hw::poll_input(&ev)) {
            if (stopwatch::ui::is_aod() && ev.kind != hw::InputKind::Key &&
                ev.kind != hw::InputKind::Step) {
                stopwatch::ui::set_aod(false, stopwatch::ui::clock_hour(),
                                       stopwatch::ui::clock_minute(),
                                       stopwatch::ui::clock_valid());
                continue;
            }
            handle_input(ev);
        }
        hw::tick_feedback(now);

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
        }

        stopwatch::ui::tick(delta);

        // The engine flags every change, the save file follows immediately.
        save_timer += delta;
        if (game::take_dirty() || save_timer >= 60000u) {
            save_timer = 0;
            save_game();
        }

        battery_timer += delta;
        if (battery_timer >= 1000u) {
            battery_timer = 0;
            stopwatch::ui::set_battery(hw::battery_percent());
        }

        if (game::state().brightness != last_brightness) {
            last_brightness = game::state().brightness;
            hw::set_brightness(last_brightness);
        }

        lv_timer_handler();

        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    save_game();
    printf("Simulator closed.\n");
    fflush(stdout);
    return 0;
}
