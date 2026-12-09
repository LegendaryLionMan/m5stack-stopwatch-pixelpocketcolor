// ---------------------------------------------------------------------------
//  game_internal.h — declarations shared between the game engine modules.
//
//  NOT part of the public API.  src/game only, never included from src/ui.
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>

namespace game {

// --- minigame.cpp -------------------------------------------------------

/// Advance the running mini-game.  Called by engine.cpp on every tick.
void minigame_tick(uint32_t dt_ms);

/// Hand the reward of a finished mini-game back to the pet.
void minigame_award(uint32_t xp, uint32_t coins);

/// Drop any running or finished mini-game without paying a reward.  Called
/// when the engine state is replaced (reset / save load).
void minigame_reset();

// --- engine.cpp -------------------------------------------------------

/// Set / clear the "a mini-game is running" flag in the engine state.
void set_in_minigame(bool active);

/// Grant raw XP / coins to the pet (bypasses the mini-game award path).
void engine_award_xp(uint32_t xp);
void engine_award_coins(uint32_t coins);

}  // namespace game
