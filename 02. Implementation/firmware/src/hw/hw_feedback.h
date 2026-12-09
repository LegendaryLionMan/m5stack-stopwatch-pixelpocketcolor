// ---------------------------------------------------------------------------
//  hw_feedback.h - game event -> sound / haptic feedback.
//
//  Queues non-blocking 8-bit chiptune note sequences and multi-pulse haptic
//  trains through the pure HAL contract while respecting master/quiet mute.
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>

#include "game/game.h"

namespace hw {

/// Advance queued chiptune sequences and multi-pulse haptics every frame.
void tick_feedback(uint32_t now_ms);

/// Inform the feedback router whether Quiet Hours suppression is active.
void set_quiet_mode(bool active);

/// Play the feedback for one game event (voice clip, tone and/or vibration).
void play_event(const game::Event & event);

/// Play a mascot voice clip by index (assets::Voice order).
void play_voice(uint8_t voice_index);

/// Play the 8-bit chiptune tone/arpeggio for one of the Tone* events.
void play_tone_event(game::EventKind kind);

/// Fire the haptic pulse train for one of the Vibrate* events.
void play_vibrate_event(game::EventKind kind);

/// Clear all queued chiptune notes and haptic pulses.
void stop_all_feedback(void);

}  // namespace hw
