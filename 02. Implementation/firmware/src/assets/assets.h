// ---------------------------------------------------------------------------
//  assets.h - single point of access to the generated media assets.
//
//  The generated headers (img_bg.h, img_portraits.h, sfx_voice.h) declare
//  namespace scope `const` objects, which have internal linkage in C++.
//  Including them from more than one translation unit would duplicate the
//  whole ~800 KB of pixel and sample data in flash, so ONLY assets.cpp
//  includes them and hands out pointers to the single copy.
//
//  This header is deliberately free of LVGL headers: consumers cast the
//  returned background / portrait pointer to `const lv_image_dsc_t *`.
// ---------------------------------------------------------------------------
#pragma once

#include <stdint.h>

namespace assets {

/// Number of playable species (portraits 0..kSpeciesCount - 1).
constexpr int kSpeciesCount = 10;

/// Full-screen background variants.
enum class Bg : uint8_t { Day = 0, Sunset, Night, Evolve, Title };

/// Mascot voice clips.
enum class Voice : uint8_t {
    Hatch = 0, Eat, LevelUp, Evolve, Legend, Happy, Clean, Sleep, Sick, Alert
};

/// A playable PCM clip (8 bit unsigned mono).
struct Clip {
    const uint8_t * data;
    uint32_t       length;
    uint32_t       sample_rate;
};

/// Pointer to a background image descriptor (`const lv_image_dsc_t *`).
const void * bg(Bg which);

/// Pointer to the 48x48 portrait of a species (index 0..9, `const lv_image_dsc_t *`).
/// Out-of-range indices return the first portrait.
const void * portrait(int species_index);

/// The PCM data of a voice clip.
Clip voice(Voice which);

}  // namespace assets
