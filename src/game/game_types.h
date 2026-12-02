// ---------------------------------------------------------------------------
//  game_types.h — shared vocabulary for the PIXELPOCKET COLOR engine.
//
//  This header is PURE C++: no LVGL, no ESP32, no platform headers of any
//  kind.  Both the game logic (src/game) and the UI layer (src/ui) build on
//  it, which is what keeps the two layers decoupled.
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>

namespace game {

// ---------------------------------------------------------------------------
//  Species
// ---------------------------------------------------------------------------
enum class Species : uint8_t {
    Pyrobit = 0,
    Aquapup,
    Leafkin,
    Voltkit,
    Ghosted,
    Mechapod,
    Starling,
    Slimey,
    Draclet,
    Pebblex,
    Count,
};

constexpr int kSpeciesCount = static_cast<int>(Species::Count);

// ---------------------------------------------------------------------------
//  Evolution stages
//
//  The six tiers are Baby, Child, Teen, Adult, Elite and Legend.  The Adult
//  tier branches into a Heroic and a Chaotic form depending on the Care
//  Score, so the stage enum carries seven entries in total.
// ---------------------------------------------------------------------------
enum class Stage : uint8_t {
    Baby = 0,
    Child,
    Teen,
    AdultHeroic,
    AdultChaotic,
    Elite,
    Legend,
    Count,
};

constexpr int kStageCount = static_cast<int>(Stage::Count);

// Index of a stage inside SpeciesInfo::stage_names.
constexpr int kStageBaby = 0;
constexpr int kStageChild = 1;
constexpr int kStageTeen = 2;
constexpr int kStageHeroic = 3;
constexpr int kStageChaotic = 4;
constexpr int kStageElite = 5;
constexpr int kStageLegend = 6;

// ---------------------------------------------------------------------------
//  Foods
// ---------------------------------------------------------------------------
enum class Food : uint8_t {
    RiceBall = 0,
    Steak,
    Candy,
    SpicyChili,
    FreshBerry,
    HoneyApple,
    BoltCandy,
    MoonCake,
    BatteryCrisp,
    StarTart,
    JellyCube,
    GoldenMeat,
    GemCrunch,
    Count,
};

constexpr int kFoodCount = static_cast<int>(Food::Count);

// ---------------------------------------------------------------------------
//  Passive bonuses
// ---------------------------------------------------------------------------
enum class Passive : uint8_t {
    None = 0,
    MiniGameXp,        // +15% mini-game XP
    SlowHygieneDecay,  // hygiene decays slower
    SleepRecovery,     // +20% sleep recovery
    StepXp,            // +20% step XP
    NoNightPenalty,    // no happiness penalty at night
    SlowHungerDecay,   // hunger decays slower
    CoinGain,          // +20% coin gain
    HealCleanXp,       // +25% heal / clean XP
    AllXp,             // +10% all XP
    SicknessResist,    // much lower chance of getting sick
    Count,
};

// ---------------------------------------------------------------------------
//  Wardrobe
// ---------------------------------------------------------------------------
enum class Hat : uint8_t {
    None = 0,
    Crown,
    WizardHat,
    Sunglasses,
    Cap,
    Halo,
    Scarf,
    Count,
};

constexpr int kHatCount = static_cast<int>(Hat::Count);

// ---------------------------------------------------------------------------
//  Animation frames of the procedural sprite engine
//
//  Six animation *categories* (Idle, Eat, Happy, Sleep, Sick, Sparkle); the
//  Idle and Eat categories each have an A and a B variant, so eight frames
//  in total.
// ---------------------------------------------------------------------------
enum class Anim : uint8_t {
    IdleA = 0,
    IdleB,
    EatA,
    EatB,
    Happy,
    Sleep,
    Sick,
    Sparkle,
    Count,
};

constexpr int kAnimCount = static_cast<int>(Anim::Count);

// ---------------------------------------------------------------------------
//  Time of day, drives the background
// ---------------------------------------------------------------------------
enum class TimeOfDay : uint8_t {
    Day = 0,
    Sunset,
    Night,
    Count,
};

// ---------------------------------------------------------------------------
//  Actions that the UI can ask the engine to perform
// ---------------------------------------------------------------------------
enum class Action : uint8_t {
    None = 0,

    // Care
    FeedRice,
    FeedSteak,
    FeedFavorite,
    FeedCandy,
    Clean,
    Heal,
    SleepToggle,
    Pet,

    // Mini-games
    MiniBerryLeft,
    MiniBerryRight,
    MiniBerryCatch,
    MiniBerryMovePct, ///< param = 0..100 horizontal basket position
    MiniTimingHit,
    MiniMemoryPad,

    // Shop / wardrobe
    BuyHat,
    EquipHat,
    BuyVitamin,

    // Hidden debug menu
    DebugLevelUp,
    DebugSetLevel,
    DebugToggleCareBranch,
    DebugSetSpecies,
    DebugSick,
    DebugPoop,
    DebugCoins,
    DebugSteps,
    DebugTimeOfDay,
    DebugHatch,
    DebugEvolve,

    // Settings (the UI is the only place that changes these)
    SetBrightness,    ///< param = 10..100
    ToggleSound,      ///< master sound on / off
    ToggleVoice,      ///< voice clips on / off
    ToggleChiptune,   ///< chiptune on / off
    ToggleHaptics,    ///< haptics on / off
};

// ---------------------------------------------------------------------------
//  Core stats
// ---------------------------------------------------------------------------
struct Stats {
    uint8_t hunger   = 70;  // 0..100
    uint8_t happiness = 70;  // 0..100
    uint8_t energy   = 80;  // 0..100
    uint8_t hygiene  = 70;  // 0..100
    uint8_t care_score = 70;  // rolling average, 0..100
    uint8_t sick     = 0;   // 0 = healthy, 1 = sick
    uint8_t poop     = 0;   // 0..3
    uint32_t coins   = 30;
    uint32_t total_steps = 0;
    uint32_t age_seconds = 0;
};

// ---------------------------------------------------------------------------
//  Whole save-game state
// ---------------------------------------------------------------------------
struct State {
    Species species = Species::Pyrobit;
    Stage stage = Stage::Baby;
    uint8_t hatched = 0;      // 0 = still an egg
    uint8_t hatch_progress = 0;  // 0..100
    uint8_t level = 1;        // 1..100
    uint32_t xp = 0;          // XP accumulated inside the current level
    uint32_t xp_total = 0;    // lifetime XP

    Stats stats;

    uint8_t hat = static_cast<uint8_t>(Hat::None);
    uint16_t hat_owned = 0;   // bit per Hat, bit 0 == Hat::None

    // Settings
    uint8_t sound_on = 1;
    uint8_t voice_on = 1;
    uint8_t chiptune_on = 1;
    uint8_t haptics_on = 1;
    uint8_t brightness = 80;  // 10..100

    // Progress
    uint16_t trophies = 0;    // bit per species that has been hatched
    uint16_t legend_flags = 0;  // bit per species that reached Lv 100

    // Debug helpers
    uint8_t force_care_branch = 0;  // 0 = auto, 1 = heroic, 2 = chaotic
    uint8_t time_of_day = static_cast<uint8_t>(TimeOfDay::Day);
    uint8_t asleep = 0;
    uint8_t in_minigame = 0;
};

// ---------------------------------------------------------------------------
//  Persisted blob (packed, little endian, CRC32 protected)
// ---------------------------------------------------------------------------
struct SaveData {
    uint32_t magic;            // 'PXC1'
    uint16_t version;
    uint16_t size;
    uint8_t species;
    uint8_t stage;
    uint8_t hatched;
    uint8_t hatch_progress;
    uint8_t level;
    uint32_t xp;
    uint32_t xp_total;
    uint8_t stat_hunger;
    uint8_t stat_happiness;
    uint8_t stat_energy;
    uint8_t stat_hygiene;
    uint8_t stat_care;
    uint8_t stat_sick;
    uint8_t stat_poop;
    uint32_t coins;
    uint32_t total_steps;
    uint32_t age_seconds;
    uint8_t hat;
    uint16_t hat_owned;
    uint8_t sound_on;
    uint8_t voice_on;
    uint8_t chiptune_on;
    uint8_t haptics_on;
    uint8_t brightness;
    uint16_t trophies;
    uint16_t legend_flags;
    uint32_t last_save_epoch;
    uint32_t crc32;
};

constexpr uint32_t kSaveMagic = 0x31584350u;  // 'PXC1' little endian
constexpr uint16_t kSaveVersion = 1;
constexpr uint32_t kSaveBlobSize = 56;

}  // namespace game
