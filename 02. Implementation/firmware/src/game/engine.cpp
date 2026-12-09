// ---------------------------------------------------------------------------
//  engine.cpp — PIXELPOCKET COLOR simulation core.
//
//  Owns the pet state: stats, XP, evolution, care actions, the event queue
//  and the save-file packing.  Pure C++: no LVGL, no ESP32.
// ---------------------------------------------------------------------------
#include <string.h>

#include "game/game.h"
#include "game/game_internal.h"

namespace game {

namespace {

// ---------------------------------------------------------------------------
//  Module state
// ---------------------------------------------------------------------------
State s_state;
Event s_events[kEventQueueCapacity];
uint16_t s_event_head = 0;
uint16_t s_event_tail = 0;
uint16_t s_event_count = 0;
uint32_t s_decum_ms = 0;      // fractional decay accumulator
uint32_t s_age_ms_remainder = 0;
uint32_t s_care_sum = 0;      // rolling care-score average
uint8_t s_care_samples = 0;
uint32_t s_step_accum = 0;    // steps towards the next XP/coin
bool s_dirty = true;          // the UI has to redraw

// How long a "day" of the simulation is.  Stats decay on this cadence.
constexpr uint32_t kDecayPeriodMs = 60000;   // one decay step per minute

// Care score weights.
constexpr int kCareWeight = 3;  // rolling average length

// XP / coin payouts.
constexpr uint32_t kXpClean = 20;
constexpr uint32_t kXpHeal = 15;
constexpr uint32_t kXpRice = 3;
constexpr uint32_t kXpSteak = 10;
constexpr uint32_t kXpFavorite = 25;
constexpr uint32_t kXpCandy = 4;
constexpr uint32_t kXpPet = 2;
constexpr uint32_t kXpPerStep = 1;
constexpr uint32_t kCoinPerSteps = 10;

// Food prices.
constexpr uint32_t kPriceSteak = 10;
constexpr uint32_t kPriceFavorite = 20;
constexpr uint32_t kPriceCandy = 5;
constexpr uint32_t kPriceVitamin = 30;

// ---------------------------------------------------------------------------
//  Small helpers
// ---------------------------------------------------------------------------
uint8_t clamp_u8(int32_t value) {
    if (value < 0) return 0;
    if (value > 100) return 100;
    return static_cast<uint8_t>(value);
}

/// Multiplier for coins (in percent).
int coin_percent(Passive passive) {
    if (passive == Passive::CoinGain) return 120;
    return 100;
}

uint32_t scale_percent(uint32_t value, int percent) {
    return static_cast<uint32_t>((static_cast<uint64_t>(value) * percent) / 100);
}

/// XP from a care source: the source-specific bonus first, then Draclet's
/// "+10% All XP" passive, which applies to every XP source.
uint32_t bonus_xp(uint32_t base, int source_percent) {
    uint32_t xp = scale_percent(base, source_percent);
    if (species_info(s_state.species).passive == Passive::AllXp) {
        xp = scale_percent(xp, 110);
    }
    return xp;
}

void recompute_care_score() {
    const int32_t average = (static_cast<int32_t>(s_state.stats.hunger) +
                             s_state.stats.happiness + s_state.stats.energy +
                             s_state.stats.hygiene) / 4;
    if (s_care_samples == 0) {
        s_care_sum = static_cast<uint32_t>(average);
        s_care_samples = 1;
    } else {
        // Round once instead of truncating both terms: truncation biased the
        // steady state below the real average (100 settled at 99, 76 at 75).
        s_care_sum = (s_care_sum * (kCareWeight - 1) + static_cast<uint32_t>(average) +
                      kCareWeight / 2) / kCareWeight;
        if (s_care_samples < 250) s_care_samples++;
    }
    s_state.stats.care_score = clamp_u8(static_cast<int32_t>(s_care_sum));
}

void give_xp(uint32_t amount) {
    if (amount == 0) return;
    s_state.xp += amount;
    s_state.xp_total += amount;

    // Level up while there is enough XP for the next level.
    while (s_state.level < 100) {
        const uint32_t need = xp_to_next(s_state.level);
        if (s_state.xp < need) break;
        s_state.xp -= need;
        s_state.level++;
        event_push(EventKind::VoiceLevelUp);
        event_push(EventKind::VibrateLevel);
        event_push(EventKind::ToneCoin);
        if (s_state.level == 100) {
            s_state.legend_flags |= static_cast<uint16_t>(1u << static_cast<int>(s_state.species));
            event_push(EventKind::VoiceLegend);
            event_push(EventKind::VibrateEvolve);
        }
        // Every evolution tier triggers the full evolution sequence.
        if (s_state.level == 2 || s_state.level == 10 || s_state.level == 25 ||
            s_state.level == 50 || s_state.level == 80 || s_state.level == 100) {
            event_push(EventKind::VoiceEvolve);
            event_push(EventKind::VibrateEvolve);
        }
    }
    if (s_state.level >= 100) {
        s_state.xp = 0;
    }
    s_dirty = true;
}

void set_stage(Stage stage) {
    if (s_state.stage == stage) return;
    s_state.stage = stage;
    s_dirty = true;
}

void update_sprite() {
    Anim animation = Anim::IdleA;
    if (s_state.asleep) {
        animation = Anim::Sleep;
    } else if (s_state.stats.sick) {
        animation = Anim::Sick;
    }
    sprite_select(s_state.species, s_state.stage, animation);
    sprite_set_hat(s_state.hat);
}

void refresh_stage() {
    if (!s_state.hatched) {
        set_stage(Stage::Baby);
        return;
    }
    // The hidden test menu can pin the Lv 50 branch: 1 = heroic, 2 = chaotic.
    uint8_t care = s_state.stats.care_score;
    if (s_state.force_care_branch == 1) {
        care = 100;
    } else if (s_state.force_care_branch == 2) {
        care = 0;
    }
    set_stage(stage_for_level(s_state.level, care));
}

/// The egg hatches: shared by walking, egg taps and the debug menu.
void hatch_now() {
    s_state.hatched = 1;
    s_state.hatch_progress = 100;
    s_state.trophies |= static_cast<uint16_t>(1u << static_cast<int>(s_state.species));
    event_push(EventKind::VoiceHatch);
    event_push(EventKind::VibrateEvolve);
    refresh_stage();
    update_sprite();
    s_dirty = true;
}

// ---------------------------------------------------------------------------
//  Decay
// ---------------------------------------------------------------------------
void decay_once() {
    Stats & st = s_state.stats;
    const Passive passive = species_info(s_state.species).passive;

    if (s_state.asleep) {
        // +20% sleep recovery, as advertised: 5 -> 6 per decay step.
        const int recovery = (passive == Passive::SleepRecovery) ? 6 : 5;
        st.energy = clamp_u8(st.energy + recovery);
        st.hunger = clamp_u8(st.hunger - 1);
    } else {
        const int hunger_step = (passive == Passive::SlowHungerDecay) ? 1 : 2;
        st.hunger = clamp_u8(st.hunger - hunger_step);
        st.energy = clamp_u8(st.energy - 1);
    }

    const int hygiene_step = (passive == Passive::SlowHygieneDecay) ? 1 : 2;
    st.hygiene = clamp_u8(st.hygiene - hygiene_step);

    // Happiness drops when the pet is hungry, dirty or at night.
    int happiness_step = 1;
    if (st.hunger < 30) happiness_step += 1;
    if (st.hygiene < 30) happiness_step += 1;
    if (s_state.time_of_day == static_cast<uint8_t>(TimeOfDay::Night) &&
        passive != Passive::NoNightPenalty) {
        happiness_step += 1;
    }
    st.happiness = clamp_u8(st.happiness - happiness_step);

    // Poop appears now and then; a sick pet poops more.
    const uint32_t roll = (st.age_seconds * 2654435761u) >> 24;
    if (st.poop < 3) {
        const uint32_t chance = st.sick ? 22u : 11u;
        if ((roll % 100u) < chance) {
            st.poop++;
        }
    }

    // Sickness: triggered by low hygiene or a very low hunger roll.
    if (!st.sick) {
        const uint32_t sick_chance = (passive == Passive::SicknessResist) ? 2u : 6u;
        const bool filthy = st.hygiene < 20;
        const bool starving = st.hunger == 0;
        if (filthy || starving) {
            if ((roll % 100u) < sick_chance) {
                st.sick = 1;
                event_push(EventKind::VoiceSick);
            }
        }
    }

    recompute_care_score();
    refresh_stage();
    s_dirty = true;
}

// ---------------------------------------------------------------------------
//  Save packing helpers (explicit little endian, no struct padding)
// ---------------------------------------------------------------------------
struct Writer {
    uint8_t * out;
    uint32_t capacity;
    uint32_t used = 0;

    void u8(uint8_t v) {
        if (used < capacity) out[used] = v;
        used++;
    }
    void u16(uint16_t v) {
        u8(static_cast<uint8_t>(v & 0xFF));
        u8(static_cast<uint8_t>((v >> 8) & 0xFF));
    }
    void u32(uint32_t v) {
        u16(static_cast<uint16_t>(v & 0xFFFF));
        u16(static_cast<uint16_t>((v >> 16) & 0xFFFF));
    }
};

struct Reader {
    const uint8_t * in;
    uint32_t length;
    uint32_t used = 0;

    uint8_t u8() {
        if (used >= length) return 0;
        return in[used++];
    }
    uint16_t u16() {
        const uint16_t lo = u8();
        const uint16_t hi = u8();
        return static_cast<uint16_t>(lo | (hi << 8));
    }
    uint32_t u32() {
        const uint32_t lo = u16();
        const uint32_t hi = u16();
        return lo | (hi << 16);
    }
};

}  // namespace

// ---------------------------------------------------------------------------
//  Events
// ---------------------------------------------------------------------------
bool event_push(EventKind kind, uint8_t param) {
    if (s_event_count == kEventQueueCapacity) return false;
    s_events[s_event_tail].kind = kind;
    s_events[s_event_tail].param = param;
    s_event_tail = static_cast<uint16_t>(
        (s_event_tail + 1) % kEventQueueCapacity);
    ++s_event_count;
    return true;
}

bool event_pop(Event * out) {
    if (s_event_count == 0) return false;
    *out = s_events[s_event_head];
    s_event_head = static_cast<uint16_t>(
        (s_event_head + 1) % kEventQueueCapacity);
    --s_event_count;
    return true;
}

// ---------------------------------------------------------------------------
//  Lifecycle
// ---------------------------------------------------------------------------
void reset(Species species) {
    memset(static_cast<void *>(&s_state), 0, sizeof(s_state));
    s_state.species = species;
    s_state.hatched = 0;
    s_state.hatch_progress = 0;
    s_state.level = 1;
    s_state.stage = Stage::Baby;
    s_state.stats.hunger = 70;
    s_state.stats.happiness = 70;
    s_state.stats.energy = 80;
    s_state.stats.hygiene = 70;
    s_state.stats.coins = 30;
    s_state.hat = static_cast<uint8_t>(Hat::None);
    s_state.hat_owned = 1;  // Hat::None is always owned
    s_state.sound_on = 1;
    s_state.voice_on = 1;
    s_state.chiptune_on = 1;
    s_state.haptics_on = 1;
    s_state.brightness = 80;
    s_state.trophies = 0;  // a Dex entry is earned by hatching, not by picking the egg
    s_state.time_of_day = static_cast<uint8_t>(TimeOfDay::Day);

    s_event_head = 0;
    s_event_tail = 0;
    s_event_count = 0;
    s_decum_ms = 0;
    s_age_ms_remainder = 0;
    s_care_sum = 70;
    s_care_samples = 1;
    s_step_accum = 0;
    s_dirty = true;
    minigame_reset();

    recompute_care_score();
    update_sprite();
}

void wipe_save() {
    reset(static_cast<Species>(0));
    s_state.trophies = 0;
    s_state.legend_flags = 0;
    s_state.stats.coins = 0;
    s_state.hat_owned = 1;
    s_state.hat = static_cast<uint8_t>(Hat::None);
    s_state.stats.total_steps = 0;
    s_state.stats.age_seconds = 0;
    s_state.level = 1;
    s_state.xp = 0;
    s_state.xp_total = 0;
    s_state.hatched = 0;
    s_state.hatch_progress = 0;
    s_state.stage = Stage::Baby;
    s_dirty = true;
    event_push(EventKind::SaveErased);
}

void reset_keeping_progress(Species species) {
    // The prestige rules keep the permanent progress and drop everything
    // that belongs to the pet itself.
    const uint32_t coins = s_state.stats.coins;
    const uint16_t hat_owned = s_state.hat_owned;
    const uint8_t hat = s_state.hat;
    const uint32_t total_steps = s_state.stats.total_steps;
    const uint16_t trophies = s_state.trophies;
    const uint16_t legend_flags = s_state.legend_flags;
    const uint8_t sound_on = s_state.sound_on;
    const uint8_t voice_on = s_state.voice_on;
    const uint8_t chiptune_on = s_state.chiptune_on;
    const uint8_t haptics_on = s_state.haptics_on;
    const uint8_t brightness = s_state.brightness;

    reset(species);

    s_state.stats.coins = coins;
    s_state.hat_owned = hat_owned;
    s_state.hat = hat;
    s_state.stats.total_steps = total_steps;
    s_state.trophies = trophies;
    s_state.legend_flags = legend_flags;
    s_state.sound_on = sound_on;
    s_state.voice_on = voice_on;
    s_state.chiptune_on = chiptune_on;
    s_state.haptics_on = haptics_on;
    s_state.brightness = brightness;
}

const State & state() { return s_state; }

bool take_dirty() {
    const bool dirty = s_dirty;
    s_dirty = false;
    return dirty;
}

bool in_minigame() { return s_state.in_minigame != 0; }

// ---------------------------------------------------------------------------
//  Mini-game bridge
//
//  The mini-game module lives in its own translation unit and has no access
//  to the engine's internal state, so these three helpers are the narrow
//  channel between the two.
// ---------------------------------------------------------------------------

/// Set / clear the "a mini-game is running" flag in the engine state.
void set_in_minigame(bool active) {
    s_state.in_minigame = active ? 1 : 0;
    s_dirty = true;
}

/// Grant raw XP to the pet (bypasses the mini-game award path).
void engine_award_xp(uint32_t xp) {
    if (xp == 0) return;
    give_xp(xp);
}

/// Grant raw coins to the pet (bypasses the mini-game award path).
void engine_award_coins(uint32_t coins) {
    if (coins == 0) return;
    s_state.stats.coins +=
        scale_percent(coins, coin_percent(species_info(s_state.species).passive));
    s_dirty = true;
}

// ---------------------------------------------------------------------------
//  Progression helpers
// ---------------------------------------------------------------------------
uint32_t xp_to_next(uint8_t level) {
    const uint32_t lv = level;
    return 20 + lv * 12 + (lv * lv) / 2;
}

bool care_is_heroic(uint8_t care_score) { return care_score >= 75; }

Stage stage_for_level(uint8_t level, uint8_t care_score) {
    if (level >= 100) return Stage::Legend;
    if (level >= 80) return Stage::Elite;
    if (level >= 50) {
        return care_is_heroic(care_score) ? Stage::AdultHeroic : Stage::AdultChaotic;
    }
    if (level >= 25) return Stage::Teen;
    if (level >= 10) return Stage::Child;
    return Stage::Baby;
}

// ---------------------------------------------------------------------------
//  Simulation tick
// ---------------------------------------------------------------------------
void tick(uint32_t dt_ms) {
    if (s_state.in_minigame) {
        minigame_tick(dt_ms);
        return;
    }

    uint32_t age_seconds = dt_ms / 1000;
    s_age_ms_remainder += dt_ms % 1000;
    if (s_age_ms_remainder >= 1000) {
        s_age_ms_remainder -= 1000;
        ++age_seconds;
    }
    s_state.stats.age_seconds += age_seconds;

    s_decum_ms += dt_ms;
    while (s_decum_ms >= kDecayPeriodMs) {
        s_decum_ms -= kDecayPeriodMs;
        decay_once();
    }
}

// ---------------------------------------------------------------------------
//  Care actions
// ---------------------------------------------------------------------------
namespace {

bool feed(Food food) {
    if (!s_state.hatched) return false;
    if (s_state.stats.hunger >= 100 && food != Food::Candy) return false;

    uint32_t price = 0;
    uint32_t xp = 0;
    int hunger = 0;
    int happy = 0;

    switch (food) {
        case Food::RiceBall:
            price = 0; xp = kXpRice; hunger = 25; break;
        case Food::Steak:
            price = kPriceSteak; xp = kXpSteak; hunger = 50; happy = 10; break;
        case Food::Candy:
            price = kPriceCandy; xp = kXpCandy; happy = 20; break;
        default:
            // The species favourite.
            price = kPriceFavorite; xp = kXpFavorite; hunger = 40; happy = 35;
            break;
    }

    if (s_state.stats.coins < price) return false;
    s_state.stats.coins -= price;

    s_state.stats.hunger = clamp_u8(s_state.stats.hunger + hunger);
    s_state.stats.happiness = clamp_u8(s_state.stats.happiness + happy);

    give_xp(bonus_xp(xp, 100));

    event_push(EventKind::VoiceEat);
    event_push(EventKind::ToneChomp);
    event_push(EventKind::VibrateTap);
    recompute_care_score();
    refresh_stage();
    update_sprite();
    sprite_select(s_state.species, s_state.stage, Anim::EatA);
    s_dirty = true;
    return true;
}

bool clean() {
    if (!s_state.hatched) return false;
    // Nothing to clean: no XP, so spamming Clean (or shaking) cannot farm XP.
    if (s_state.stats.poop == 0 && s_state.stats.hygiene >= 100) return false;
    s_state.stats.poop = 0;
    s_state.stats.hygiene = clamp_u8(s_state.stats.hygiene + 25);
    s_state.stats.happiness = clamp_u8(s_state.stats.happiness + 5);

    const Passive passive = species_info(s_state.species).passive;
    give_xp(bonus_xp(kXpClean, (passive == Passive::HealCleanXp) ? 125 : 100));

    event_push(EventKind::VoiceClean);
    event_push(EventKind::ToneHit);
    event_push(EventKind::VibrateTap);
    recompute_care_score();
    refresh_stage();
    update_sprite();
    sprite_select(s_state.species, s_state.stage, Anim::Sparkle);
    s_dirty = true;
    return true;
}

bool heal() {
    if (!s_state.hatched) return false;
    if (!s_state.stats.sick) return false;
    s_state.stats.sick = 0;
    s_state.stats.happiness = clamp_u8(s_state.stats.happiness + 8);

    const Passive passive = species_info(s_state.species).passive;
    give_xp(bonus_xp(kXpHeal, (passive == Passive::HealCleanXp) ? 125 : 100));

    event_push(EventKind::ToneHit);
    event_push(EventKind::VibrateTap);
    recompute_care_score();
    refresh_stage();
    update_sprite();
    sprite_select(s_state.species, s_state.stage, Anim::Happy);
    s_dirty = true;
    return true;
}

bool toggle_sleep() {
    if (!s_state.hatched) return false;
    s_state.asleep = s_state.asleep ? 0 : 1;
    event_push(s_state.asleep ? EventKind::VoiceSleep : EventKind::VoiceHappy);
    event_push(EventKind::ToneClick);
    update_sprite();
    s_dirty = true;
    return true;
}

bool pet_touch() {
    if (!s_state.hatched) return false;
    s_state.stats.happiness = clamp_u8(s_state.stats.happiness + 8);
    give_xp(bonus_xp(kXpPet, 100));
    event_push(EventKind::VoiceHappy);
    event_push(EventKind::ToneChomp);
    recompute_care_score();
    refresh_stage();
    update_sprite();
    sprite_select(s_state.species, s_state.stage, Anim::Happy);
    s_dirty = true;
    return true;
}

}  // namespace

// ---------------------------------------------------------------------------
//  Action dispatch
// ---------------------------------------------------------------------------
bool apply(Action action, uint32_t param) {
    if (s_state.in_minigame) {
        switch (action) {
            case Action::MiniBerryLeft:
            case Action::MiniBerryRight:
            case Action::MiniBerryCatch:
            case Action::MiniBerryMovePct:
            case Action::MiniTimingHit:
            case Action::MiniMemoryPad:
                minigame_input(action, param);
                return true;
            default:
                return false;
        }
    }

    switch (action) {
        case Action::FeedRice:
            return feed(Food::RiceBall);
        case Action::FeedSteak:
            return feed(Food::Steak);
        case Action::FeedFavorite:
            return feed(species_info(s_state.species).favorite);
        case Action::FeedCandy:
            return feed(Food::Candy);
        case Action::Clean:
            return clean();
        case Action::Heal:
            return heal();
        case Action::SleepToggle:
            return toggle_sleep();
        case Action::Pet:
            return pet_touch();

        // --- Settings ----------------------------------------------------
        case Action::SetBrightness: {
            const uint32_t value = param < 10u ? 10u : (param > 100u ? 100u : param);
            if (s_state.brightness == value) return false;
            s_state.brightness = static_cast<uint8_t>(value);
            s_dirty = true;
            return true;
        }
        case Action::ToggleSound:
            s_state.sound_on = s_state.sound_on ? 0u : 1u;
            s_dirty = true;
            return true;
        case Action::ToggleVoice:
            s_state.voice_on = s_state.voice_on ? 0u : 1u;
            s_dirty = true;
            return true;
        case Action::ToggleChiptune:
            s_state.chiptune_on = s_state.chiptune_on ? 0u : 1u;
            s_dirty = true;
            return true;
        case Action::ToggleHaptics:
            s_state.haptics_on = s_state.haptics_on ? 0u : 1u;
            s_dirty = true;
            return true;

        case Action::BuyHat: {
            const Hat hat = static_cast<Hat>(param);
            if (hat == Hat::None || hat >= Hat::Count) return false;
            const uint16_t bit = static_cast<uint16_t>(1u << static_cast<int>(hat));
            if (s_state.hat_owned & bit) return false;
            const uint16_t price = hat_price(hat);
            if (s_state.stats.coins < price) return false;
            s_state.stats.coins -= price;
            s_state.hat_owned |= bit;
            event_push(EventKind::ToneCoin);
            event_push(EventKind::VibrateTap);
            s_dirty = true;
            return true;
        }
        case Action::EquipHat: {
            const Hat hat = static_cast<Hat>(param);
            if (hat >= Hat::Count) return false;
            const uint16_t bit = static_cast<uint16_t>(1u << static_cast<int>(hat));
            if (!(s_state.hat_owned & bit)) return false;
            s_state.hat = static_cast<uint8_t>(hat);
            event_push(EventKind::ToneClick);
            update_sprite();
            s_dirty = true;
            return true;
        }
        case Action::BuyVitamin: {
            if (!s_state.hatched) return false;
            if (s_state.stats.coins < kPriceVitamin) return false;
            s_state.stats.coins -= kPriceVitamin;
            s_state.stats.hunger = clamp_u8(s_state.stats.hunger + 25);
            s_state.stats.happiness = clamp_u8(s_state.stats.happiness + 25);
            s_state.stats.energy = clamp_u8(s_state.stats.energy + 25);
            s_state.stats.hygiene = clamp_u8(s_state.stats.hygiene + 25);
            give_xp(bonus_xp(10, 100));
            event_push(EventKind::ToneCoin);
            recompute_care_score();
            refresh_stage();
            update_sprite();
            s_dirty = true;
            return true;
        }

        // --- Hidden debug menu -------------------------------------------
        case Action::DebugLevelUp:
            give_xp(xp_to_next(s_state.level));
            refresh_stage();
            return true;
        case Action::DebugSetLevel: {
            const uint8_t target = static_cast<uint8_t>(param < 1 ? 1 : (param > 100 ? 100 : param));
            s_state.level = target;
            s_state.xp = 0;
            if (target >= 100) {
                s_state.legend_flags |= static_cast<uint16_t>(1u << static_cast<int>(s_state.species));
            }
            refresh_stage();
            update_sprite();
            s_dirty = true;
            return true;
        }
        case Action::DebugToggleCareBranch: {
            // Pin the Lv 50 branch (heroic <-> chaotic) without faking the care
            // score, which the next decay step would drag back anyway.
            s_state.force_care_branch = (s_state.force_care_branch == 1) ? 2 : 1;
            refresh_stage();
            update_sprite();
            s_dirty = true;
            return true;
        }
        case Action::DebugSetSpecies: {
            const int index = static_cast<int>(param % static_cast<uint32_t>(kSpeciesCount));
            s_state.species = static_cast<Species>(index);
            s_state.trophies |= static_cast<uint16_t>(1u << index);
            refresh_stage();
            update_sprite();
            s_dirty = true;
            return true;
        }
        case Action::DebugSick:
            s_state.stats.sick = s_state.stats.sick ? 0 : 1;
            update_sprite();
            s_dirty = true;
            return true;
        case Action::DebugPoop:
            if (param == 0xFFu) {
                s_state.stats.poop = static_cast<uint8_t>((s_state.stats.poop + 1u) % 4u);
            } else {
                s_state.stats.poop = static_cast<uint8_t>(param > 3 ? 3 : param);
            }
            s_dirty = true;
            return true;
        case Action::DebugCoins:
            s_state.stats.coins += 500;
            s_dirty = true;
            return true;
        case Action::DebugSteps:
            s_state.stats.total_steps += 100;
            s_dirty = true;
            return true;
        case Action::DebugTimeOfDay:
            s_state.time_of_day = static_cast<uint8_t>(param % 3);
            s_dirty = true;
            return true;
        case Action::DebugHatch:
            hatch_now();
            return true;
        case Action::HatchTap:
            // Tapping the egg warms it: 10 % per tap.  Not a step, so it does
            // not inflate Total Steps or pay step coins / XP.
            if (s_state.hatched) return false;
            s_state.hatch_progress = clamp_u8(static_cast<int32_t>(s_state.hatch_progress) + 10);
            if (s_state.hatch_progress >= 100) {
                hatch_now();
            }
            s_dirty = true;
            return true;
        case Action::DebugEvolve:
            refresh_stage();
            update_sprite();
            event_push(EventKind::VoiceEvolve);
            event_push(EventKind::VibrateEvolve);
            return true;

        default:
            return false;
    }
}

// ---------------------------------------------------------------------------
//  Steps
// ---------------------------------------------------------------------------
void add_steps(uint32_t steps) {
    // Bound a single batch so a bogus host request cannot overflow counters.
    if (steps > 100000u) steps = 100000u;
    s_state.stats.total_steps += steps;
    s_step_accum += steps;

    const Passive passive = species_info(s_state.species).passive;
    const int percent = (passive == Passive::StepXp) ? 120 : 100;

    const uint32_t units = s_step_accum / kCoinPerSteps;
    if (units > 0) {
        s_step_accum -= units * kCoinPerSteps;
        s_state.stats.coins += scale_percent(units, coin_percent(passive));
        // Scale the whole batch: 1 XP * 120 % truncated back to 1 per unit,
        // which made Voltkit's "+20% Step XP" a no-op.
        give_xp(bonus_xp(units * kXpPerStep, percent));
    }

    // Walking also helps the egg hatch.
    if (!s_state.hatched) {
        s_state.hatch_progress =
            clamp_u8(static_cast<int32_t>(s_state.hatch_progress) + static_cast<int32_t>(steps / 3));
        if (s_state.hatch_progress >= 100) {
            hatch_now();
        }
    }
    s_dirty = true;
}

// ---------------------------------------------------------------------------
//  Persistence
// ---------------------------------------------------------------------------
uint32_t save_pack(uint8_t * out, uint32_t capacity) {
    if (out == nullptr || capacity < kSaveBlobSize) return 0;

    // Build the body first, then append the CRC.
    Writer w{out, capacity};
    w.u32(kSaveMagic);
    w.u16(kSaveVersion);
    w.u16(0);  // size, patched below
    w.u8(static_cast<uint8_t>(s_state.species));
    w.u8(static_cast<uint8_t>(s_state.stage));
    w.u8(s_state.hatched);
    w.u8(s_state.hatch_progress);
    w.u8(s_state.level);
    w.u32(s_state.xp);
    w.u32(s_state.xp_total);
    w.u8(s_state.stats.hunger);
    w.u8(s_state.stats.happiness);
    w.u8(s_state.stats.energy);
    w.u8(s_state.stats.hygiene);
    w.u8(s_state.stats.care_score);
    w.u8(s_state.stats.sick);
    w.u8(s_state.stats.poop);
    w.u32(s_state.stats.coins);
    w.u32(s_state.stats.total_steps);
    w.u32(s_state.stats.age_seconds);
    w.u8(s_state.hat);
    w.u16(s_state.hat_owned);
    w.u8(s_state.sound_on);
    w.u8(s_state.voice_on);
    w.u8(s_state.chiptune_on);
    w.u8(s_state.haptics_on);
    w.u8(s_state.brightness);
    w.u16(s_state.trophies);
    w.u16(s_state.legend_flags);

    const uint32_t body = w.used;
    if (capacity < body + 4) return 0;

    // Patch the size field.
    out[6] = static_cast<uint8_t>((body + 4) & 0xFF);
    out[7] = static_cast<uint8_t>(((body + 4) >> 8) & 0xFF);

    const uint32_t crc = crc32(out, body);
    out[body + 0] = static_cast<uint8_t>(crc & 0xFF);
    out[body + 1] = static_cast<uint8_t>((crc >> 8) & 0xFF);
    out[body + 2] = static_cast<uint8_t>((crc >> 16) & 0xFF);
    out[body + 3] = static_cast<uint8_t>((crc >> 24) & 0xFF);

    return body + 4;
}

bool save_unpack(const uint8_t * in, uint32_t length) {
    if (in == nullptr || length != kSaveBlobSize) return false;

    Reader r{in, length};
    if (r.u32() != kSaveMagic) return false;
    const uint16_t version = r.u16();
    if (version != kSaveVersion) return false;
    const uint16_t size = r.u16();
    if (size != kSaveBlobSize) return false;

    const uint32_t body = size - 4;
    const uint32_t stored = static_cast<uint32_t>(in[body]) |
                            (static_cast<uint32_t>(in[body + 1]) << 8) |
                            (static_cast<uint32_t>(in[body + 2]) << 16) |
                            (static_cast<uint32_t>(in[body + 3]) << 24);
    if (stored != crc32(in, body)) return false;

    State st;
    memset(static_cast<void *>(&st), 0, sizeof(st));
    const uint8_t species = r.u8();
    const uint8_t stage = r.u8();
    if (species >= kSpeciesCount || stage >= kStageCount) return false;
    st.species = static_cast<Species>(species);
    st.stage = static_cast<Stage>(stage);
    st.hatched = r.u8();
    st.hatch_progress = r.u8();
    st.level = r.u8();
    st.xp = r.u32();
    st.xp_total = r.u32();
    st.stats.hunger = r.u8();
    st.stats.happiness = r.u8();
    st.stats.energy = r.u8();
    st.stats.hygiene = r.u8();
    st.stats.care_score = r.u8();
    st.stats.sick = r.u8();
    st.stats.poop = r.u8();
    st.stats.coins = r.u32();
    st.stats.total_steps = r.u32();
    st.stats.age_seconds = r.u32();
    st.hat = r.u8();
    st.hat_owned = r.u16();
    st.sound_on = r.u8();
    st.voice_on = r.u8();
    st.chiptune_on = r.u8();
    st.haptics_on = r.u8();
    st.brightness = r.u8();
    st.trophies = r.u16();
    st.legend_flags = r.u16();

    const uint16_t species_mask =
        static_cast<uint16_t>((1u << kSpeciesCount) - 1u);
    const uint16_t hat_mask =
        static_cast<uint16_t>((1u << kHatCount) - 1u);
    const uint8_t boolean_max = 1;
    if (st.hatched > boolean_max || st.hatch_progress > 100 ||
        st.level < 1 || st.level > 100 ||
        st.stats.hunger > 100 || st.stats.happiness > 100 ||
        st.stats.energy > 100 || st.stats.hygiene > 100 ||
        st.stats.care_score > 100 || st.stats.sick > boolean_max ||
        st.stats.poop > 3 || st.hat >= kHatCount ||
        (st.hat_owned & ~hat_mask) != 0 ||
        (st.hat_owned & 1u) == 0 ||
        (st.hat_owned & (1u << st.hat)) == 0 ||
        st.sound_on > boolean_max || st.voice_on > boolean_max ||
        st.chiptune_on > boolean_max || st.haptics_on > boolean_max ||
        st.brightness < 10 || st.brightness > 100 ||
        (st.trophies & ~species_mask) != 0 ||
        (st.legend_flags & ~species_mask) != 0) {
        return false;
    }

    s_state = st;
    s_care_sum = s_state.stats.care_score;
    s_care_samples = 1;
    s_event_head = 0;
    s_event_tail = 0;
    s_event_count = 0;
    s_decum_ms = 0;
    s_age_ms_remainder = 0;
    s_step_accum = 0;
    s_dirty = true;
    minigame_reset();  // the loaded state is never inside a mini-game

    refresh_stage();
    update_sprite();
    return true;
}

uint32_t crc32(const void * data, uint32_t length) {
    static uint32_t table[256];
    static bool ready = false;
    if (!ready) {
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1u) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
            }
            table[i] = c;
        }
        ready = true;
    }
    const uint8_t * bytes = static_cast<const uint8_t *>(data);
    uint32_t crc = 0xFFFFFFFFu;
    for (uint32_t i = 0; i < length; ++i) {
        crc = table[(crc ^ bytes[i]) & 0xFFu] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

}  // namespace game
