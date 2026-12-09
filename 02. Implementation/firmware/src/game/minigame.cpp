// ---------------------------------------------------------------------------
//  minigame.cpp — the three mini-games of PIXELPOCKET COLOR.
//
//      * Berry Catch         — catch falling berries, dodge the bombs
//      * Pixel Timing Strike — five escalating sweet-spot timing rounds
//      * Retro Memory        — Simon style sequence, up to round eight
//
//  Pure C++: no LVGL, no ESP32 headers, no dynamic allocation.  The UI layer
//  only reads MiniGameState and feeds actions back through minigame_input().
// ---------------------------------------------------------------------------
#include <stdint.h>

#include "game/game.h"
#include "game/game_internal.h"

namespace game {

namespace {

// ---------------------------------------------------------------------------
//  Deterministic RNG (xorshift32).  rand() differs between toolchains, so the
//  games carry their own generator: the same input sequence always produces
//  the same game.
// ---------------------------------------------------------------------------
uint32_t s_rng = 0x9e3779b9u;
uint32_t s_rng_game = 0;
uint32_t s_rng_seed = 0x9e3779b9u;

uint32_t rng_next() {
    s_rng ^= s_rng << 13;
    s_rng ^= s_rng >> 17;
    s_rng ^= s_rng << 5;
    return s_rng;
}

/// Random value in [lo, hi], both inclusive.
int32_t rng_range(int32_t lo, int32_t hi) {
    if (hi <= lo) return lo;
    return lo + static_cast<int32_t>(rng_next() % static_cast<uint32_t>(hi - lo + 1));
}

int32_t abs_i32(int32_t value) { return value < 0 ? -value : value; }

// ---------------------------------------------------------------------------
//  Shared mini-game state
// ---------------------------------------------------------------------------
MiniGameState s_state;

/// The reward may only be banked once, no matter how often the round is
/// finished or the player leaves the mini-game early.
bool s_reward_banked = false;

// The round-end helper is shared by all three mini-games; it is defined
// further down, next to the reward bookkeeping.
void finish_minigame();

// ---------------------------------------------------------------------------
//  Berry Catch
// ---------------------------------------------------------------------------
constexpr uint32_t kBerryDurationMs = 25000;
constexpr int32_t kBerryPetStepPct = 12;      // pet travel per button press
constexpr int32_t kBerryCatchRangePct = 15;   // horizontal catch window
constexpr int32_t kBerryCatchMinYPct = 82;     // only catchable near the floor
constexpr uint32_t kBerryXpPerCatch = 8;
constexpr uint32_t kBerryCoinsPerCatch = 1;
constexpr uint32_t kBerryBombScorePenalty = 3;
constexpr uint32_t kBerrySpawnMinMs = 700;
constexpr uint32_t kBerrySpawnMaxMs = 1100;
constexpr int32_t kBerryFallMinPctPerSec = 18;
constexpr int32_t kBerryFallMaxPctPerSec = 32;
constexpr int32_t kBerryBombChancePct = 25;

bool s_berry_live = false;       // an item is currently falling
int32_t s_berry_y_fp = 0;        // item height, 1/100 of a percent
int32_t s_berry_speed_fp = 0;    // fall speed, 1/100 percent per second
uint32_t s_berry_spawn_timer = 0;

void berry_spawn() {
    s_state.item_x = static_cast<int16_t>(rng_range(3, 97));
    s_state.item_y = 0;
    s_state.item_kind = (rng_range(0, 99) < kBerryBombChancePct) ? 1 : 0;
    s_berry_y_fp = 0;
    s_berry_speed_fp = rng_range(kBerryFallMinPctPerSec, kBerryFallMaxPctPerSec) * 100;
    s_berry_live = true;
}

void berry_catch();

void berry_tick(uint32_t dt_ms) {
    if (s_state.time_left_ms <= dt_ms) {
        s_state.time_left_ms = 0;
        finish_minigame();
        return;
    }
    s_state.time_left_ms -= dt_ms;

    // Periodic spawn: the timer always runs, a new item only appears when no
    // item is on the field.
    if (s_berry_spawn_timer > dt_ms) {
        s_berry_spawn_timer -= dt_ms;
    } else {
        s_berry_spawn_timer = static_cast<uint32_t>(rng_range(kBerrySpawnMinMs, kBerrySpawnMaxMs));
        if (!s_berry_live) berry_spawn();
    }

    if (!s_berry_live) return;

    s_berry_y_fp += (s_berry_speed_fp * static_cast<int32_t>(dt_ms)) / 1000;
    if (s_berry_y_fp >= 10000) {
        // Missed: the item slid past the pet.
        s_berry_y_fp = 10000;
        s_state.item_y = 100;
        berry_catch();
        if (s_berry_live) {
            s_berry_live = false;
        }
        return;
    }
    s_state.item_y = static_cast<int16_t>(s_berry_y_fp / 100);
    if (s_state.item_y > kBerryCatchMinYPct) {
        berry_catch();
    }
}

void berry_catch() {
    if (!s_berry_live) return;

    const int32_t dx = abs_i32(static_cast<int32_t>(s_state.item_x) -
                               static_cast<int32_t>(s_state.pet_x));
    if (dx >= kBerryCatchRangePct) return;
    if (s_state.item_y <= kBerryCatchMinYPct) return;

    if (s_state.item_kind == 0) {
        s_state.score += 1;
        s_state.xp += kBerryXpPerCatch;
        s_state.coins += kBerryCoinsPerCatch;
        event_push(EventKind::ToneCoin);
    } else {
        s_state.score = (s_state.score > kBerryBombScorePenalty)
                            ? (s_state.score - kBerryBombScorePenalty)
                            : 0;
        event_push(EventKind::ToneFail);
    }

    // The next item drops right away.
    s_berry_live = false;
    s_berry_spawn_timer = 0;
    berry_spawn();
}

// ---------------------------------------------------------------------------
//  Pixel Timing Strike
// ---------------------------------------------------------------------------
constexpr uint8_t kTimingRounds = 5;
constexpr int32_t kTimingBaseSpeedDps = 150;   // degrees per second, round one
constexpr int32_t kTimingSpeedStepDps = 35;    // extra speed per round
constexpr int32_t kTimingWidthFirst = 34;      // sweet spot width, round one
constexpr int32_t kTimingWidthShrink = 4;      // narrower every round
constexpr int32_t kTimingWidthMin = 14;
constexpr uint32_t kTimingXpBase = 10;
constexpr uint32_t kTimingXpComboStep = 3;
constexpr uint32_t kTimingCoinsPerHit = 2;
constexpr uint32_t kTimingRoundPauseMs = 500;  // pause between two rounds
constexpr int32_t kTimingCircleFp = 3600;      // full circle in tenths of a degree

int32_t s_timing_cursor_fp = 0;    // cursor position, 1/10 degree
int32_t s_timing_speed_fp = 0;     // cursor speed, 1/10 degree per second
int32_t s_timing_spot_start = 0;   // sweet spot, degrees
int32_t s_timing_spot_end = 0;     // sweet spot end (exclusive), degrees
int32_t s_timing_prev_start = -1;  // previous round's sweet spot
int32_t s_timing_prev_end = -1;
uint8_t s_timing_round = 0;        // zero based round index
uint32_t s_timing_pause = 0;

/// Place the sweet spot of the current round somewhere it does not overlap
/// the spot of the previous round.
void timing_place_spot() {
    int32_t width = kTimingWidthFirst - kTimingWidthShrink * static_cast<int32_t>(s_timing_round);
    if (width < kTimingWidthMin) width = kTimingWidthMin;

    int32_t start = 0;
    if (s_timing_prev_end < 0) {
        start = rng_range(0, 359 - width);
    } else {
        // Two free windows: in front of the previous spot and behind it.
        const int32_t lo1 = 0;
        const int32_t hi1 = s_timing_prev_start - width;
        const int32_t lo2 = s_timing_prev_end;
        const int32_t hi2 = 359 - width;
        const int32_t count1 = (hi1 >= lo1) ? (hi1 - lo1 + 1) : 0;
        const int32_t count2 = (hi2 >= lo2) ? (hi2 - lo2 + 1) : 0;
        const int32_t total = count1 + count2;
        if (total > 0) {
            const int32_t pick = rng_range(0, total - 1);
            start = (pick < count1) ? (lo1 + pick) : (lo2 + (pick - count1));
        } else {
            start = rng_range(0, 359 - width);
        }
    }

    s_timing_spot_start = start;
    s_timing_spot_end = start + width;
    s_timing_prev_start = s_timing_spot_start;
    s_timing_prev_end = s_timing_spot_end;
    s_state.sweet_start = static_cast<int16_t>(s_timing_spot_start);
    s_state.sweet_end = static_cast<int16_t>(s_timing_spot_end);
}

void timing_begin_round(uint8_t round) {
    s_timing_round = round;
    s_state.round = static_cast<uint8_t>(round + 1);
    s_timing_speed_fp =
        (kTimingBaseSpeedDps + kTimingSpeedStepDps * static_cast<int32_t>(round)) * 10;
    timing_place_spot();

    // Do not start the round with the cursor sitting inside the sweet spot.
    const int32_t deg = s_timing_cursor_fp / 10;
    if (deg >= s_timing_spot_start && deg < s_timing_spot_end) {
        // spot_end is in degrees, the cursor in tenths of a degree.
        s_timing_cursor_fp = ((s_timing_spot_end + 20) * 10) % kTimingCircleFp;
    }

    // A short pause lets the player look at the new sweet spot.
    s_timing_pause = kTimingRoundPauseMs;
}

void timing_tick(uint32_t dt_ms) {
    if (s_timing_pause > 0) {
        s_timing_pause = (s_timing_pause > dt_ms) ? (s_timing_pause - dt_ms) : 0;
        s_state.cursor_deg = static_cast<int16_t>(s_timing_cursor_fp / 10);
        return;
    }

    int32_t step = static_cast<int32_t>(
        (static_cast<int64_t>(s_timing_speed_fp) * dt_ms) / 1000);
    if (step < 1) step = 1;

    // The cursor ping-pongs over [0, 3600).  Fold the move into one period of
    // the bounce (7200) so any frame length lands back in range; a single
    // reflection left the range for steps longer than half a circle.
    constexpr int32_t kPeriod = kTimingCircleFp * 2;
    int32_t phase = (s_state.cursor_dir >= 0) ? s_timing_cursor_fp
                                              : (kPeriod - s_timing_cursor_fp) % kPeriod;
    phase = (phase + step % kPeriod) % kPeriod;
    if (phase < kTimingCircleFp) {
        s_timing_cursor_fp = phase;
        s_state.cursor_dir = 1;
    } else {
        s_timing_cursor_fp = kPeriod - phase;
        s_state.cursor_dir = -1;
        if (s_timing_cursor_fp >= kTimingCircleFp) s_timing_cursor_fp = kTimingCircleFp - 1;
    }
    s_state.cursor_deg = static_cast<int16_t>(s_timing_cursor_fp / 10);
}

void timing_hit() {
    if (s_timing_pause > 0) return;

    const int32_t deg = s_timing_cursor_fp / 10;
    const bool inside = (deg >= s_timing_spot_start && deg < s_timing_spot_end);

    if (inside) {
        if (s_state.combo < 255) s_state.combo = static_cast<uint8_t>(s_state.combo + 1);
        s_state.xp += kTimingXpBase + kTimingXpComboStep * static_cast<uint32_t>(s_state.combo);
        s_state.coins += kTimingCoinsPerHit;
        s_state.score += 1;
        event_push(EventKind::ToneCoin);
    } else {
        s_state.combo = 0;
        event_push(EventKind::ToneFail);
    }

    if (static_cast<int>(s_timing_round) + 1 >= static_cast<int>(kTimingRounds)) {
        finish_minigame();
        return;
    }
    timing_begin_round(static_cast<uint8_t>(s_timing_round + 1));
}

// ---------------------------------------------------------------------------
//  Retro Memory
// ---------------------------------------------------------------------------
constexpr uint8_t kMemoryMaxLength = 8;
constexpr uint32_t kMemoryLitMs = 320;      // pad flash
constexpr uint32_t kMemoryGapMs = 140;      // pause between two pads
constexpr uint32_t kMemoryFeedbackMs = 160; // flash after a button press
constexpr uint32_t kMemoryXpBase = 12;
constexpr uint32_t kMemoryXpPerStep = 4;
constexpr uint32_t kMemoryCoinsPerRound = 2;

enum MemPhase : uint8_t {
    kMemPhaseLit = 0,  // a pad of the sequence is lit
    kMemPhaseGap,      // short pause between two pads
};

uint8_t s_mem_sequence[16] = {0};
uint8_t s_mem_length = 0;      // pads the player has to repeat
uint8_t s_mem_pos = 0;         // pad that is shown right now
uint8_t s_mem_input = 0;       // pads entered correctly in this round
uint8_t s_mem_phase = kMemPhaseLit;
uint32_t s_mem_timer = 0;
bool s_mem_showing = false;    // sequence playback running
uint32_t s_mem_lead_ms = 0;    // pause before the first pad of a playback
uint8_t s_mem_feedback_pad = 0xFF;
uint32_t s_mem_feedback_timer = 0;

void memory_publish() {
    for (uint8_t i = 0; i < 16; ++i) {
        s_state.sequence[i] = (i < s_mem_length) ? s_mem_sequence[i] : 0;
    }
    s_state.sequence_length = s_mem_length;
    s_state.round = s_mem_length;
}

/// Start the sequence playback.  `lead_in_ms` delays the first pad so the
/// flash of the player's last correct press finishes first instead of
/// covering the first pad of the new round.
void memory_begin_show(uint32_t lead_in_ms) {
    s_mem_pos = 0;
    s_mem_input = 0;
    s_mem_phase = kMemPhaseLit;
    s_mem_timer = kMemoryLitMs;
    s_mem_lead_ms = lead_in_ms;
    s_mem_showing = true;
    s_state.showing = 1;
    s_state.sequence_pos = 0;
    s_state.input_pos = 0;
    s_state.lit_pad = (lead_in_ms > 0) ? 0xFF : s_mem_sequence[0];
    memory_publish();
}

void memory_tick(uint32_t dt_ms) {
    if (s_mem_feedback_timer > 0) {
        s_mem_feedback_timer =
            (s_mem_feedback_timer > dt_ms) ? (s_mem_feedback_timer - dt_ms) : 0;
    }

    if (s_mem_showing && s_mem_lead_ms > 0) {
        if (s_mem_lead_ms > dt_ms) {
            s_mem_lead_ms -= dt_ms;
        } else {
            s_mem_lead_ms = 0;
            s_mem_timer = kMemoryLitMs;
            s_state.lit_pad = s_mem_sequence[0];
        }
    } else if (s_mem_showing) {
        if (s_mem_timer > dt_ms) {
            s_mem_timer -= dt_ms;
        } else {
            s_mem_timer = 0;
            if (s_mem_phase == kMemPhaseLit) {
                s_mem_phase = kMemPhaseGap;
                s_mem_timer = kMemoryGapMs;
                s_state.lit_pad = 0xFF;
            } else {
                s_mem_pos++;
                s_state.sequence_pos = s_mem_pos;
                if (s_mem_pos >= s_mem_length) {
                    // Playback done, the player repeats the sequence now.
                    s_mem_showing = false;
                    s_mem_input = 0;
                    s_mem_phase = kMemPhaseLit;
                    s_state.showing = 0;
                    s_state.input_pos = 0;
                    s_state.lit_pad = 0xFF;
                } else {
                    s_mem_phase = kMemPhaseLit;
                    s_mem_timer = kMemoryLitMs;
                    s_state.lit_pad = s_mem_sequence[s_mem_pos];
                }
            }
        }
    }

    // The press flash may only override the display while the player is
    // entering the sequence (or during the lead-in); during playback it
    // would hide the pad that is being shown.
    if (s_mem_feedback_timer > 0 && (!s_mem_showing || s_mem_lead_ms > 0)) {
        s_state.lit_pad = s_mem_feedback_pad;
    } else if (s_mem_showing && s_mem_lead_ms > 0) {
        s_state.lit_pad = 0xFF;
    }
}

void memory_pad(uint8_t pad) {
    if (pad > 3) return;

    if (s_mem_showing) {
        // The sequence is still playing: ignore the press.  Flashing the pad
        // here would hide (or fake) the pad the playback is showing.
        return;
    }

    if (s_mem_input >= s_mem_length) return;

    if (pad == s_mem_sequence[s_mem_input]) {
        s_mem_input++;
        s_state.input_pos = s_mem_input;
        s_state.score += 1;
        s_mem_feedback_pad = pad;
        s_mem_feedback_timer = kMemoryFeedbackMs;
        s_state.lit_pad = pad;
        event_push(EventKind::ToneHit);

        if (s_mem_input >= s_mem_length) {
            // Round won.
            s_state.xp += kMemoryXpBase + kMemoryXpPerStep * static_cast<uint32_t>(s_mem_length);
            s_state.coins += kMemoryCoinsPerRound;
            if (s_state.combo < 255) s_state.combo = static_cast<uint8_t>(s_state.combo + 1);

            if (s_mem_length >= kMemoryMaxLength) {
                finish_minigame();
                return;
            }
            s_mem_sequence[s_mem_length] = static_cast<uint8_t>(rng_range(0, 3));
            s_mem_length++;
            memory_begin_show(kMemoryFeedbackMs + kMemoryGapMs);
        }
        return;
    }

    // Wrong pad: the game is over.
    event_push(EventKind::ToneFail);
    s_state.combo = 0;
    s_state.score = 0;
    finish_minigame();
}

// ---------------------------------------------------------------------------
//  Shared end-of-round handling
// ---------------------------------------------------------------------------

/// Bank the reward of the round.  Only ever pays out once.
void bank_reward() {
    if (s_reward_banked) return;
    s_reward_banked = true;
    if (s_state.kind == MiniGameKind::None) return;
    minigame_award(s_state.xp, s_state.coins);
}

/// The round is over: no more spawning, reward banked, engine released.
void finish_minigame() {
    s_state.round_complete = true;
    s_state.active = false;
    bank_reward();
    set_in_minigame(false);
}

}  // namespace

// ---------------------------------------------------------------------------
//  Public API
// ---------------------------------------------------------------------------

void minigame_seed(uint32_t seed) {
    s_rng_seed = seed ? seed : 0x9e3779b9u;
    s_rng = s_rng_seed;
    s_rng_game = 0;
}

bool minigame_start(MiniGameKind kind) {
    // Reject unknown kinds up front: an unhandled kind used to stay active
    // forever with no tick, timeout or exit path.
    if (kind != MiniGameKind::BerryCatch && kind != MiniGameKind::TimingStrike &&
        kind != MiniGameKind::RetroMemory) {
        return false;
    }
    if (in_minigame()) return false;

    s_state = MiniGameState();
    s_state.kind = kind;
    s_state.active = true;
    s_reward_banked = false;

    // Every game gets its own deterministic stream.
    s_rng_game++;
    s_rng = s_rng_seed + (s_rng_game * 0x85ebca6bu);

    switch (kind) {
        case MiniGameKind::BerryCatch:
            s_state.time_left_ms = kBerryDurationMs;
            s_state.pet_x = 50;
            s_berry_live = false;
            s_berry_y_fp = 0;
            s_berry_speed_fp = 0;
            s_berry_spawn_timer = 0;
            break;

        case MiniGameKind::TimingStrike:
            s_timing_round = 0;
            s_timing_cursor_fp = rng_range(0, kTimingCircleFp - 1);
            s_state.cursor_deg = static_cast<int16_t>(s_timing_cursor_fp / 10);
            s_state.cursor_dir = (rng_range(0, 1) == 0) ? static_cast<int8_t>(-1) : static_cast<int8_t>(1);
            s_timing_prev_start = -1;
            s_timing_prev_end = -1;
            s_timing_pause = 0;
            timing_begin_round(0);
            break;

        case MiniGameKind::RetroMemory:
            s_mem_length = 1;
            s_mem_sequence[0] = static_cast<uint8_t>(rng_range(0, 3));
            s_mem_feedback_pad = 0xFF;
            s_mem_feedback_timer = 0;
            memory_begin_show(0);
            break;

        default:
            return false;
    }

    set_in_minigame(true);
    event_push(EventKind::ToneClick);
    return true;
}

void minigame_stop() {
    if (s_state.kind == MiniGameKind::None) {
        set_in_minigame(false);
        return;
    }

    bank_reward();
    set_in_minigame(false);

    // Reset the running game.  The final score, XP and coins stay visible
    // for the result screen until the next mini-game starts.
    s_state.active = false;
    s_state.round_complete = true;
    s_state.time_left_ms = 0;

    s_state.pet_x = 0;
    s_state.item_x = 0;
    s_state.item_y = 0;
    s_state.item_kind = 0;

    s_state.cursor_deg = 0;
    s_state.cursor_dir = 1;
    s_state.sweet_start = 0;
    s_state.sweet_end = 0;

    s_state.sequence_length = 0;
    s_state.sequence_pos = 0;
    s_state.input_pos = 0;
    s_state.lit_pad = 0xFF;
    s_state.showing = 0;
}

const MiniGameState & minigame_state() { return s_state; }

void minigame_reset() {
    s_state = MiniGameState();
    s_reward_banked = true;
    s_berry_live = false;
    s_mem_showing = false;
    s_mem_lead_ms = 0;
    s_mem_feedback_timer = 0;
}

void minigame_input(Action action, uint32_t param) {
    if (!s_state.active) return;

    switch (s_state.kind) {
        case MiniGameKind::BerryCatch:
            switch (action) {
                case Action::MiniBerryLeft: {
                    int32_t x = static_cast<int32_t>(s_state.pet_x) - kBerryPetStepPct;
                    if (x < 0) x = 0;
                    if (x > 100) x = 100;
                    s_state.pet_x = static_cast<int16_t>(x);
                    berry_catch();
                    break;
                }
                case Action::MiniBerryRight: {
                    int32_t x = static_cast<int32_t>(s_state.pet_x) + kBerryPetStepPct;
                    if (x < 0) x = 0;
                    if (x > 100) x = 100;
                    s_state.pet_x = static_cast<int16_t>(x);
                    berry_catch();
                    break;
                }
                case Action::MiniBerryMovePct: {
                    int32_t x = static_cast<int32_t>(param);
                    if (x < 0) x = 0;
                    if (x > 100) x = 100;
                    s_state.pet_x = static_cast<int16_t>(x);
                    berry_catch();
                    break;
                }
                case Action::MiniBerryCatch:
                    berry_catch();
                    break;
                default:
                    break;
            }
            break;

        case MiniGameKind::TimingStrike:
            if (action == Action::MiniTimingHit) {
                timing_hit();
            }
            break;

        case MiniGameKind::RetroMemory:
            if (action == Action::MiniMemoryPad) {
                memory_pad(static_cast<uint8_t>(param & 0x03u));
            }
            break;

        default:
            break;
    }
}

void minigame_tick(uint32_t dt_ms) {
    if (!s_state.active) return;

    switch (s_state.kind) {
        case MiniGameKind::BerryCatch:
            berry_tick(dt_ms);
            break;
        case MiniGameKind::TimingStrike:
            timing_tick(dt_ms);
            break;
        case MiniGameKind::RetroMemory:
            memory_tick(dt_ms);
            break;
        default:
            break;
    }
}

// ---------------------------------------------------------------------------
//  Reward hand-over
// ---------------------------------------------------------------------------

void minigame_award(uint32_t xp, uint32_t coins) {
    // The species passive bonus applies to mini-game XP.
    const Passive passive = species_info(state().species).passive;
    if (passive == Passive::MiniGameXp) {
        xp += (xp * 15u) / 100u;
    } else if (passive == Passive::AllXp) {
        xp += (xp * 10u) / 100u;  // "+10% All XP" covers mini-games too
    }

    engine_award_xp(xp);
    engine_award_coins(coins);
}

}  // namespace game
