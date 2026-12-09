// ---------------------------------------------------------------------------
//  assets.cpp - the one and only translation unit that includes the generated
//               media headers.
//
//  Because the generated arrays and descriptors are `const` at namespace scope
//  they have internal linkage in C++.  Including them from a second .cpp
//  would give the linker a second copy of every pixel / sample byte and burn
//  ~800 KB of flash for nothing.  Keep it this way: only this file includes
//  img_bg.h, img_portraits.h and sfx_voice.h.
// ---------------------------------------------------------------------------
#include "assets/assets.h"

#include "img_bg.h"
#include "img_portraits.h"
#include "sfx_voice.h"

namespace assets {
namespace {

/// The portrait descriptors in species order (Pyrobit .. Pebblex).
/// Indexed by species id, see game::Species.
const lv_image_dsc_t * const kPortraits[kSpeciesCount] = {
    &img_portrait_Pyrobit,
    &img_portrait_Aquapup,
    &img_portrait_Leafkin,
    &img_portrait_Voltkit,
    &img_portrait_Ghosted,
    &img_portrait_Mechapod,
    &img_portrait_Starling,
    &img_portrait_Slimey,
    &img_portrait_Draclet,
    &img_portrait_Pebblex,
};

}  // namespace

const void * bg(Bg which) {
    switch (which) {
    case Bg::Day:    return &img_bg_day;
    case Bg::Sunset: return &img_bg_sunset;
    case Bg::Night:  return &img_bg_night;
    case Bg::Evolve: return &img_bg_evolve;
    case Bg::Title:  return &img_bg_title;
    }
    return &img_bg_day;
}

const void * portrait(int species_index) {
    if (species_index < 0 || species_index >= kSpeciesCount) {
        return kPortraits[0];
    }
    return kPortraits[species_index];
}

Clip voice(Voice which) {
    switch (which) {
    case Voice::Hatch:   return { sfx_hatch.data,   sfx_hatch.length,   sfx_hatch.sample_rate };
    case Voice::Eat:     return { sfx_eat.data,     sfx_eat.length,     sfx_eat.sample_rate };
    case Voice::LevelUp: return { sfx_levelup.data, sfx_levelup.length, sfx_levelup.sample_rate };
    case Voice::Evolve:  return { sfx_evolve.data,  sfx_evolve.length,  sfx_evolve.sample_rate };
    case Voice::Legend:  return { sfx_legend.data,  sfx_legend.length,  sfx_legend.sample_rate };
    case Voice::Happy:   return { sfx_happy.data,   sfx_happy.length,   sfx_happy.sample_rate };
    case Voice::Clean:   return { sfx_clean.data,   sfx_clean.length,   sfx_clean.sample_rate };
    case Voice::Sleep:   return { sfx_sleep.data,   sfx_sleep.length,   sfx_sleep.sample_rate };
    case Voice::Sick:    return { sfx_sick.data,    sfx_sick.length,    sfx_sick.sample_rate };
    case Voice::Alert:   return { sfx_alert.data,   sfx_alert.length,   sfx_alert.sample_rate };
    }
    return { nullptr, 0, 0 };
}

}  // namespace assets
