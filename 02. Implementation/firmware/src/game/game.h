// ---------------------------------------------------------------------------
//  game.h — PIXELPOCKET COLOR game engine (pure C++, no LVGL / ESP32).
//
//  The engine owns the whole pet simulation: stats, XP, evolution, care
//  actions, mini-games and the procedural sprite animation.  The UI layer
//  only reads state out of it and feeds actions back in.
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>

#include "game/game_types.h"

namespace game {

// ---------------------------------------------------------------------------
//  Lifecycle
// ---------------------------------------------------------------------------

/// Start a brand new pet of the given species.
void reset(Species species);

/// Start a brand new pet but keep the permanent progress (coins, wardrobe,
/// total steps, trophy dex and the settings).  Used by the Lv 100 prestige
/// when the player adopts a fresh egg.
void reset_keeping_progress(Species species);

/// Current simulation state (read-only for the UI).
const State & state();

/// True when the state changed since the last call.  The platform layer
/// uses this to decide when the save file has to be written.
bool take_dirty();

/// Erase the whole save: fresh pet, no coins, no wardrobe, empty dex.
void wipe_save();

/// Advance the simulation by `dt_ms` milliseconds: stat decay, ageing,
/// evolution checks and the active mini-game.
void tick(uint32_t dt_ms);

/// Perform an action.  `param` carries the argument for actions that need
/// one (hat index, level, species, ...).  Returns true when the action was
/// consumed and something changed.
bool apply(Action action, uint32_t param);

/// Register walking steps.  Every 10 steps the pet earns 1 XP and 1 coin.
void add_steps(uint32_t steps);

/// True when the engine is running a mini-game.
bool in_minigame();

// ---------------------------------------------------------------------------
//  Progression helpers
// ---------------------------------------------------------------------------

/// XP required to go from `level` to `level + 1`.
uint32_t xp_to_next(uint8_t level);

/// Which stage a pet of `level` with the given care score has reached.
Stage stage_for_level(uint8_t level, uint8_t care_score);

/// Current care score band, used for the Adult evolution branch.
bool care_is_heroic(uint8_t care_score);

// ---------------------------------------------------------------------------
//  Sprite engine
// ---------------------------------------------------------------------------

/// Pick the species / stage / animation frame the sprite engine renders.
void sprite_select(Species species, Stage stage, Anim animation);

/// Equip a hat on the sprite.  `hat` is a game::Hat value; Hat::None removes
/// the hat.  The hat is drawn on top of the pet's head.
void sprite_set_hat(uint8_t hat);

/// Advance the sprite animation clock.  Returns true when the visible frame
/// changed and the UI has to redraw.
bool sprite_tick(uint32_t dt_ms);

/// The frame the sprite engine currently shows.
Anim sprite_animation();

/// 32 x 32 ARGB8888 pixels (memory order B, G, R, A) of the current frame.
/// The pointer stays valid until the next sprite_tick() / sprite_select().
const uint32_t * sprite_pixels();

constexpr int kSpriteSize = 32;

/// Species / stage metadata used by the UI (names, palettes, evolution
/// names, favourite food, passive bonus).
struct SpeciesInfo {
    const char * name;
    const char * type_name;
    uint8_t primary[3];   // RGB
    uint8_t accent[3];    // RGB
    Food favorite;
    Passive passive;
    const char * stage_names[kStageCount];
};

const SpeciesInfo & species_info(Species species);

/// Human readable name of a stage for the current species.
const char * stage_name(Species species, Stage stage);

/// Human readable name of a food.
const char * food_name(Food food);

/// Human readable name of a hat.
const char * hat_name(Hat hat);

/// Cost in coins of a hat.
uint16_t hat_price(Hat hat);

/// Human readable name of a passive bonus.
const char * passive_name(Passive passive);

// ---------------------------------------------------------------------------
//  Mini-games
// ---------------------------------------------------------------------------
enum class MiniGameKind : uint8_t {
    None = 0,
    BerryCatch,
    TimingStrike,
    RetroMemory,
};

/// Snapshot of the running mini-game, consumed by the UI.
struct MiniGameState {
    MiniGameKind kind = MiniGameKind::None;
    bool active = false;
    bool round_complete = false;
    uint32_t score = 0;
    uint32_t xp = 0;
    uint32_t coins = 0;
    uint32_t time_left_ms = 0;
    uint8_t round = 0;

    // Berry Catch
    int16_t pet_x = 0;      // 0..100 in percent of the play field
    int16_t item_x = 0;     // 0..100
    int16_t item_y = 0;     // 0..100, 100 == bottom
    uint8_t item_kind = 0;  // 0 = berry, 1 = bomb

    // Pixel Timing Strike
    int16_t cursor_deg = 0;   // 0..359
    int8_t cursor_dir = 1;
    int16_t sweet_start = 0;  // degrees
    int16_t sweet_end = 0;    // degrees
    uint8_t combo = 0;

    // Retro Memory
    uint8_t sequence_length = 0;
    uint8_t sequence[16] = {0};
    uint8_t sequence_pos = 0;
    uint8_t input_pos = 0;
    uint8_t lit_pad = 0xFF;   // 0..3 while a pad is lit, 0xFF otherwise
    uint8_t showing = 0;      // 1 while the sequence is playing back
};

/// Start a mini-game.  Returns false when one is already running.
bool minigame_start(MiniGameKind kind);

/// Stop the running mini-game and bank the reward.
void minigame_stop();

const MiniGameState & minigame_state();

/// Feed a mini-game specific input (a button / pad press).
void minigame_input(Action action, uint32_t param);

/// Set the deterministic mini-game RNG seed used by native replay and QA.
void minigame_seed(uint32_t seed);

// ---------------------------------------------------------------------------
//  Events
//
//  The game layer never touches the hardware directly.  Instead it pushes
//  events here and the platform layer (src/main_*.cpp) turns them into
//  sounds and haptic pulses.
// ---------------------------------------------------------------------------
constexpr uint16_t kEventQueueCapacity = 512;

enum class EventKind : uint8_t {
    None = 0,
    VoiceHatch,
    VoiceEat,
    VoiceLevelUp,
    VoiceEvolve,
    VoiceLegend,
    VoiceHappy,
    VoiceClean,
    VoiceSleep,
    VoiceSick,
    VoiceAlert,
    ToneClick,
    ToneCoin,
    ToneChomp,
    ToneHit,
    ToneFail,
    VibrateTap,
    VibrateLevel,
    VibrateEvolve,
    SaveErased,
};

struct Event {
    EventKind kind = EventKind::None;
    uint8_t param = 0;
};

/// Pop the oldest pending event.  Returns false when the queue is empty.
bool event_pop(Event * out);

/// Push an event onto the queue. Returns false if the queue is full.
bool event_push(EventKind kind, uint8_t param = 0);

// ---------------------------------------------------------------------------
//  Persistence
// ---------------------------------------------------------------------------

/// Pack the current state into `out`.  Returns the number of bytes used.
uint32_t save_pack(uint8_t * out, uint32_t capacity);

/// Restore a packed blob. Returns false for an invalid format, checksum, or
/// field value, in which case the current state is left untouched.
bool save_unpack(const uint8_t * in, uint32_t length);

/// CRC32 (IEEE) of a buffer.
uint32_t crc32(const void * data, uint32_t length);

}  // namespace game
