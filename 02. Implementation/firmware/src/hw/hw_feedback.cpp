// ---------------------------------------------------------------------------
//  hw_feedback.cpp - non-blocking 8-bit chiptune, voice & haptic sequencer.
//
//  Pure C++: talks only to hw/hw_hal.h and assets/assets.h.
// ---------------------------------------------------------------------------
#include "hw/hw_feedback.h"

#include "assets/assets.h"
#include "hw/hw_hal.h"

namespace hw {
namespace {

struct ToneStep {
    float freq_hz;
    uint16_t duration_ms;
    uint16_t gap_ms;
};

struct VibStep {
    uint8_t level;
    uint16_t on_ms;
    uint16_t off_ms;
};

constexpr size_t kMaxToneQueue = 16;
ToneStep s_tone_q[kMaxToneQueue] = {};
size_t s_tone_head = 0;
size_t s_tone_tail = 0;
bool s_tone_playing = false;
uint32_t s_tone_next_ms = 0;

constexpr size_t kMaxVibQueue = 8;
VibStep s_vib_q[kMaxVibQueue] = {};
size_t s_vib_head = 0;
size_t s_vib_tail = 0;
uint8_t s_vib_phase = 0;  // 0 = idle, 1 = waiting off, 2 = cooldown gap
uint32_t s_vib_phase_end_ms = 0;

bool s_quiet_mode = false;

void enqueue_tone(float freq_hz, uint16_t duration_ms, uint16_t gap_ms) {
    const size_t next = (s_tone_tail + 1) % kMaxToneQueue;
    if (next == s_tone_head) return;
    s_tone_q[s_tone_tail] = {freq_hz, duration_ms, gap_ms};
    s_tone_tail = next;
}

void enqueue_vibrate(uint8_t level, uint16_t on_ms, uint16_t off_ms) {
    const size_t next = (s_vib_tail + 1) % kMaxVibQueue;
    if (next == s_vib_head) return;
    s_vib_q[s_vib_tail] = {level, on_ms, off_ms};
    s_vib_tail = next;
}

struct VoiceEntry {
    game::EventKind kind;
    assets::Voice clip;
    uint8_t index;
};

constexpr VoiceEntry kVoices[] = {
    { game::EventKind::VoiceHatch,   assets::Voice::Hatch,   0 },
    { game::EventKind::VoiceEat,     assets::Voice::Eat,     1 },
    { game::EventKind::VoiceLevelUp, assets::Voice::LevelUp, 2 },
    { game::EventKind::VoiceEvolve,  assets::Voice::Evolve,  3 },
    { game::EventKind::VoiceLegend,  assets::Voice::Legend,  4 },
    { game::EventKind::VoiceHappy,   assets::Voice::Happy,   5 },
    { game::EventKind::VoiceClean,   assets::Voice::Clean,   6 },
    { game::EventKind::VoiceSleep,   assets::Voice::Sleep,   7 },
    { game::EventKind::VoiceSick,    assets::Voice::Sick,    8 },
    { game::EventKind::VoiceAlert,   assets::Voice::Alert,   9 },
};

bool sound_enabled()    { return game::state().sound_on != 0; }
bool voices_enabled()   { return sound_enabled() && game::state().voice_on != 0; }
bool chiptune_enabled() { return sound_enabled() && game::state().chiptune_on != 0; }
bool haptics_enabled()  { return game::state().haptics_on != 0; }

const VoiceEntry * find_voice(game::EventKind kind) {
    for (const VoiceEntry & v : kVoices) {
        if (v.kind == kind) return &v;
    }
    return nullptr;
}

bool clip_from_index(uint8_t index, assets::Voice * out) {
    for (const VoiceEntry & v : kVoices) {
        if (v.index == index) {
            *out = v.clip;
            return true;
        }
    }
    return false;
}

void play_clip(assets::Voice which) {
    const assets::Clip clip = assets::voice(which);
    if (clip.data == nullptr || clip.length == 0) return;
    play_pcm(clip.data, clip.length, clip.sample_rate);
}

}  // namespace

void set_quiet_mode(bool active) {
    s_quiet_mode = active;
}

void tick_feedback(uint32_t now_ms) {
    // Service chiptune step sequencer.
    if (s_tone_playing) {
        if (static_cast<int32_t>(now_ms - s_tone_next_ms) >= 0) {
            s_tone_playing = false;
        }
    }
    if (!s_tone_playing && s_tone_head != s_tone_tail) {
        const ToneStep step = s_tone_q[s_tone_head];
        s_tone_head = (s_tone_head + 1) % kMaxToneQueue;
        if (step.freq_hz > 0.0f && step.duration_ms > 0 && chiptune_enabled()) {
            play_tone(step.freq_hz, step.duration_ms);
        }
        s_tone_playing = true;
        s_tone_next_ms = now_ms + step.duration_ms + step.gap_ms;
    }

    // Service multi-pulse haptic sequencer.
    if (s_vib_phase == 1) {
        if (static_cast<int32_t>(now_ms - s_vib_phase_end_ms) >= 0) {
            s_vib_phase = 2;
        }
    }
    if (s_vib_phase == 2) {
        if (static_cast<int32_t>(now_ms - s_vib_phase_end_ms) >= 0) {
            s_vib_phase = 0;
        }
    }
    if (s_vib_phase == 0 && s_vib_head != s_vib_tail) {
        const VibStep vstep = s_vib_q[s_vib_head];
        s_vib_head = (s_vib_head + 1) % kMaxVibQueue;
        if (haptics_enabled() && vstep.on_ms > 0) {
            vibrate(vstep.level, vstep.on_ms);
            s_vib_phase = 1;
            s_vib_phase_end_ms = now_ms + vstep.on_ms + vstep.off_ms;
        }
    }
}

void play_voice(uint8_t voice_index) {
    if (!voices_enabled()) return;
    // During Night Quiet Hours, suppress unprompted nagging clips (Sick / Alert)
    // while keeping user-initiated feeding/play voices active.
    if (s_quiet_mode && (voice_index == 8u || voice_index == 9u)) {
        return;
    }

    assets::Voice which = assets::Voice::Hatch;
    if (!clip_from_index(voice_index, &which)) return;
    play_clip(which);
}

void play_tone_event(game::EventKind kind) {
    if (!chiptune_enabled()) return;

    switch (kind) {
        case game::EventKind::ToneClick:
            enqueue_tone(1047.0f, 28, 12);
            break;
        case game::EventKind::ToneCoin:
            enqueue_tone(988.0f, 55, 20);
            enqueue_tone(1319.0f, 95, 20);
            break;
        case game::EventKind::ToneChomp:
            enqueue_tone(220.0f, 55, 25);
            enqueue_tone(330.0f, 55, 15);
            break;
        case game::EventKind::ToneHit:
            enqueue_tone(784.0f, 45, 20);
            enqueue_tone(1047.0f, 70, 20);
            break;
        case game::EventKind::ToneFail:
            enqueue_tone(247.0f, 70, 25);
            enqueue_tone(185.0f, 130, 20);
            break;
        default:
            break;
    }
    tick_feedback(millis());
}

void play_vibrate_event(game::EventKind kind) {
    if (!haptics_enabled()) return;

    switch (kind) {
        case game::EventKind::VibrateTap:
            enqueue_vibrate(145, 24, 15);
            break;
        case game::EventKind::VibrateLevel:
            enqueue_vibrate(190, 55, 55);
            enqueue_vibrate(190, 55, 30);
            break;
        case game::EventKind::VibrateEvolve:
            enqueue_vibrate(220, 60, 55);
            enqueue_vibrate(220, 60, 55);
            enqueue_vibrate(240, 90, 30);
            break;
        default:
            break;
    }
    tick_feedback(millis());
}

void stop_all_feedback(void) {
    s_tone_head = 0;
    s_tone_tail = 0;
    s_tone_playing = false;
    s_vib_head = 0;
    s_vib_tail = 0;
    s_vib_phase = 0;
    vibrate(0, 0);
    stop_audio();
}

void play_event(const game::Event & event) {
    switch (event.kind) {
        case game::EventKind::None:
            break;

        case game::EventKind::VoiceHatch:
        case game::EventKind::VoiceEat:
        case game::EventKind::VoiceLevelUp:
        case game::EventKind::VoiceEvolve:
        case game::EventKind::VoiceLegend:
        case game::EventKind::VoiceHappy:
        case game::EventKind::VoiceClean:
        case game::EventKind::VoiceSleep:
        case game::EventKind::VoiceSick:
        case game::EventKind::VoiceAlert: {
            const VoiceEntry * voice = find_voice(event.kind);
            if (voice != nullptr) {
                play_voice(voice->index);
            }
            break;
        }

        case game::EventKind::ToneClick:
        case game::EventKind::ToneCoin:
        case game::EventKind::ToneChomp:
        case game::EventKind::ToneHit:
        case game::EventKind::ToneFail:
            play_tone_event(event.kind);
            break;

        case game::EventKind::VibrateTap:
        case game::EventKind::VibrateLevel:
        case game::EventKind::VibrateEvolve:
            play_vibrate_event(event.kind);
            break;
    }
}

}  // namespace hw
