// ---------------------------------------------------------------------------
//  sprite.cpp — procedural 8-bit pixel-art sprite engine.
//
//  Generates a 32x32 pixel sprite for every combination of
//      species (10) x stage (7) x animation frame (8)
//  so the whole pet roster animates without spending a single byte of
//  flash on pre-rendered art.
//
//  The output is ARGB8888 in LVGL's memory order (B, G, R, A bytes), stored
//  as uint32_t values of 0xAARRGGBB so that a little endian machine reads
//  the exact byte sequence LVGL expects.
// ---------------------------------------------------------------------------
#include <stdint.h>
#include <string.h>

#include "game/game.h"
#include "game/game_internal.h"

namespace game {

namespace {

// ---------------------------------------------------------------------------
//  Palette slots
// ---------------------------------------------------------------------------
enum Slot : uint8_t {
    kNone = 0,     // transparent
    kOutline = 1,  // dark silhouette edge
    kBody = 2,     // species primary colour
    kBodyDark = 3, // species primary, shaded
    kAccent = 4,   // species accent colour
    kAccentLite = 5,
    kWhite = 6,
    kBlack = 7,
    kHatMain = 8,   // primary hat colour
    kHatShade = 9,  // darker hat colour / brim / shadow
    kHatTrim = 10,  // highlight / gem / brim edge
    kSlotCount = 11,
};

struct Rgb {
    uint8_t r, g, b;
};

struct Palette {
    Rgb slot[kSlotCount];
};

constexpr uint16_t kSpritePixels = kSpriteSize * kSpriteSize;

// ---------------------------------------------------------------------------
//  Canvas helpers
// ---------------------------------------------------------------------------
struct Canvas {
    uint8_t px[kSpritePixels];

    void clear() { memset(px, kNone, sizeof(px)); }

    void set(int x, int y, uint8_t slot) {
        if (x < 0 || y < 0 || x >= kSpriteSize || y >= kSpriteSize) return;
        px[y * kSpriteSize + x] = slot;
    }

    uint8_t get(int x, int y) const {
        if (x < 0 || y < 0 || x >= kSpriteSize || y >= kSpriteSize) return kNone;
        return px[y * kSpriteSize + x];
    }

    void rect(int x, int y, int w, int h, uint8_t slot) {
        for (int j = y; j < y + h; ++j) {
            for (int i = x; i < x + w; ++i) set(i, j, slot);
        }
    }

    void ellipse(int cx, int cy, int rx, int ry, uint8_t slot) {
        if (rx <= 0 || ry <= 0) return;
        for (int j = -ry; j <= ry; ++j) {
            for (int i = -rx; i <= rx; ++i) {
                const int dx = i * 100 / rx;
                const int dy = j * 100 / ry;
                if (dx * dx + dy * dy <= 10000) set(cx + i, cy + j, slot);
            }
        }
    }

    void vline(int x, int y0, int y1, uint8_t slot) {
        if (y1 < y0) { const int t = y0; y0 = y1; y1 = t; }
        for (int y = y0; y <= y1; ++y) set(x, y, slot);
    }

    void hline(int x0, int x1, int y, uint8_t slot) {
        if (x1 < x0) { const int t = x0; x0 = x1; x1 = t; }
        for (int x = x0; x <= x1; ++x) set(x, y, slot);
    }

    /// Draw an ellipse with a one pixel darker rim.
    void blob(int cx, int cy, int rx, int ry, uint8_t fill, uint8_t edge) {
        ellipse(cx, cy, rx + 1, ry + 1, edge);
        ellipse(cx, cy, rx, ry, fill);
    }
};

// ---------------------------------------------------------------------------
//  Per-species look
// ---------------------------------------------------------------------------
enum Shape : uint8_t {
    kShapeCritter = 0,  // four legged critter with a tail
    kShapeBlob = 1,     // bouncing slime
    kShapeWisp = 2,     // floating ghost
    kShapeBot = 3,      // boxy robot
    kShapeOwl = 4,      // round bird
    kShapeDragon = 5,   // winged dragon
    kShapeGolem = 6,    // angular rock golem
    kShapeSprout = 7,   // plant creature
};

enum Ear : uint8_t {
    kEarNone = 0,
    kEarPointy,
    kEarRound,
    kEarLong,
    kEarHorn,
    kEarFlame,
    kEarLeaf,
    kEarBolt,
    kEarCrystal,
    kEarGear,
};

enum Tail : uint8_t {
    kTailNone = 0,
    kTailCurly,
    kTailFlame,
    kTailFin,
    kTailBolt,
    kTailLeaf,
    kTailStar,
    kTailSpike,
};

enum Eye : uint8_t {
    kEyeRound = 0,
    kEyeVisor,
    kEyeSleepy,
    kEyeAngry,
    kEyeSingle,
    kEyeClosed,
};

struct Look {
    uint8_t shape;
    Ear ear;
    Tail tail;
    Eye eye;
};

constexpr Look kLooks[kSpeciesCount] = {
    /* Pyrobit   */ {kShapeCritter, kEarFlame, kTailFlame, kEyeRound},
    /* Aquapup   */ {kShapeCritter, kEarRound, kTailFin, kEyeRound},
    /* Leafkin   */ {kShapeSprout, kEarLeaf, kTailLeaf, kEyeRound},
    /* Voltkit   */ {kShapeCritter, kEarPointy, kTailBolt, kEyeRound},
    /* Ghosted   */ {kShapeWisp, kEarNone, kTailNone, kEyeSleepy},
    /* Mechapod  */ {kShapeBot, kEarGear, kTailNone, kEyeVisor},
    /* Starling  */ {kShapeOwl, kEarPointy, kTailStar, kEyeRound},
    /* Slimey    */ {kShapeBlob, kEarNone, kTailNone, kEyeRound},
    /* Draclet   */ {kShapeDragon, kEarHorn, kTailSpike, kEyeAngry},
    /* Pebblex   */ {kShapeGolem, kEarCrystal, kTailNone, kEyeSingle},
};

// ---------------------------------------------------------------------------
//  Stage modifiers
// ---------------------------------------------------------------------------
struct StageMod {
    int scale_num;  // body size relative to the base size, in percent
    bool wings;
    bool spikes;
    bool crest;
    bool crown;
    bool aura;
};

constexpr StageMod kStageMods[kStageCount] = {
    /* Baby        */ {60, false, false, false, false, false},
    /* Child       */ {75, false, false, false, false, false},
    /* Teen        */ {86, false, true, false, false, false},
    /* AdultHeroic */ {96, true, false, true, false, false},
    /* AdultChaotic*/ {96, false, true, true, false, false},
    /* Elite       */ {104, true, true, true, false, false},
    /* Legend      */ {108, true, true, true, true, true},
};

// ---------------------------------------------------------------------------
//  Colour helpers
// ---------------------------------------------------------------------------
Rgb mix(Rgb a, Rgb b, int amount) {
    Rgb out;
    out.r = static_cast<uint8_t>((a.r * (100 - amount) + b.r * amount) / 100);
    out.g = static_cast<uint8_t>((a.g * (100 - amount) + b.g * amount) / 100);
    out.b = static_cast<uint8_t>((a.b * (100 - amount) + b.b * amount) / 100);
    return out;
}

Rgb scale_rgb(Rgb c, int percent) {
    Rgb out;
    out.r = static_cast<uint8_t>(c.r * percent / 100);
    out.g = static_cast<uint8_t>(c.g * percent / 100);
    out.b = static_cast<uint8_t>(c.b * percent / 100);
    return out;
}

Palette build_palette(Species species, bool sick) {
    const SpeciesInfo & info = species_info(species);
    Palette pal{};  // value-initialise: slot[kNone] is never assigned below

    Rgb primary{info.primary[0], info.primary[1], info.primary[2]};
    Rgb accent{info.accent[0], info.accent[1], info.accent[2]};

    if (sick) {
        primary = mix(primary, Rgb{0x8A, 0xB0, 0x6A}, 55);
        accent = mix(accent, Rgb{0x9E, 0xC0, 0x86}, 45);
    }

    pal.slot[kOutline] = scale_rgb(primary, 45);
    pal.slot[kBody] = primary;
    pal.slot[kBodyDark] = scale_rgb(primary, 72);
    pal.slot[kAccent] = accent;
    pal.slot[kAccentLite] = mix(accent, Rgb{0xFF, 0xFF, 0xFF}, 40);
    pal.slot[kWhite] = Rgb{0xF6, 0xF6, 0xF0};
    pal.slot[kBlack] = Rgb{0x18, 0x18, 0x22};
    // Hat colours are fixed (not species colours); they get overwritten by
    // apply_hat_palette() when a hat is equipped.
    pal.slot[kHatMain] = Rgb{0x00, 0x00, 0x00};
    pal.slot[kHatShade] = Rgb{0x00, 0x00, 0x00};
    pal.slot[kHatTrim] = Rgb{0x00, 0x00, 0x00};
    return pal;
}

// ---------------------------------------------------------------------------
//  Hat colours
//
//  Every hat has its own fixed palette: a main colour, a darker shade and a
//  bright trim.  They never depend on the species so a red cap stays red on
//  a blue pet.
// ---------------------------------------------------------------------------
void apply_hat_palette(Palette & pal, Hat hat) {
    Rgb main{0x00, 0x00, 0x00};
    Rgb shade{0x00, 0x00, 0x00};
    Rgb trim{0x00, 0x00, 0x00};

    switch (hat) {
        case Hat::Crown:
            main = Rgb{255, 213, 79};
            shade = Rgb{201, 162, 39};
            trim = Rgb{255, 245, 157};
            break;
        case Hat::WizardHat:
            main = Rgb{126, 87, 194};
            shade = Rgb{74, 20, 140};
            trim = Rgb{179, 157, 219};
            break;
        case Hat::Sunglasses:
            main = Rgb{33, 33, 33};
            shade = Rgb{0, 0, 0};
            trim = Rgb{97, 97, 97};
            break;
        case Hat::Cap:
            main = Rgb{229, 57, 53};
            shade = Rgb{142, 0, 0};
            trim = Rgb{255, 255, 255};
            break;
        case Hat::Halo:
            main = Rgb{255, 245, 157};
            shade = Rgb{255, 238, 88};
            trim = Rgb{255, 255, 255};
            break;
        case Hat::Scarf:
            main = Rgb{77, 208, 225};
            shade = Rgb{0, 131, 143};
            trim = Rgb{178, 235, 242};
            break;
        case Hat::None:
        default:
            break;
    }

    pal.slot[kHatMain] = main;
    pal.slot[kHatShade] = shade;
    pal.slot[kHatTrim] = trim;
}

// ---------------------------------------------------------------------------
//  Creature rendering
// ---------------------------------------------------------------------------

/// Eyes for the different eye styles.  `mood` is 0 normal, 1 happy,
/// 2 sleeping, 3 angry.
void draw_eyes(Canvas & c, int cx, int cy, int spread, Eye style, int mood) {
    const bool closed = (style == kEyeClosed) || mood == 2;
    const bool happy = mood == 1;

    if (style == kEyeVisor) {
        c.rect(cx - spread - 1, cy - 1, (spread + 1) * 2, 3, kAccentLite);
        c.rect(cx - spread, cy, spread * 2, 1, kBlack);
        return;
    }
    if (style == kEyeSingle) {
        c.ellipse(cx, cy, 2, 2, kWhite);
        c.set(cx, cy, kBlack);
        return;
    }

    for (int side = -1; side <= 1; side += 2) {
        const int ex = cx + side * spread;
        if (closed) {
            c.hline(ex - 2, ex + 2, cy, kBlack);
            continue;
        }
        if (happy) {
            c.set(ex - 1, cy, kBlack);
            c.set(ex + 1, cy, kBlack);
            c.set(ex, cy - 1, kBlack);
            continue;
        }
        c.ellipse(ex, cy, 2, 2, kWhite);
        c.rect(ex, cy, 2, 2, kBlack);
        c.set(ex - 1, cy - 1, kWhite);
        if (style == kEyeAngry) {
            c.set(ex, cy - 2, kBlack);
            c.set(ex + side, cy - 2, kBlack);
        }
        if (style == kEyeSleepy) {
            c.hline(ex - 1, ex + 1, cy - 1, kBlack);
        }
    }
}

void draw_mouth(Canvas & c, int cx, int cy, int anim) {
    switch (anim) {
        case 1:  // Eat A - open mouth
            c.rect(cx - 1, cy, 3, 2, kBlack);
            c.set(cx, cy + 1, kAccent);
            break;
        case 2:  // Eat B - chewing
            c.hline(cx - 2, cx + 2, cy, kBlack);
            c.set(cx + 2, cy + 1, kAccent);
            break;
        case 3:  // Happy - open smile
            c.hline(cx - 2, cx + 2, cy, kBlack);
            c.set(cx - 2, cy - 1, kBlack);
            c.set(cx + 2, cy - 1, kBlack);
            break;
        default:
            c.hline(cx - 1, cx + 1, cy + 1, kBlack);
            break;
    }
}

void draw_ears(Canvas & c, int cx, int top, int spread, Ear style) {
    switch (style) {
        case kEarPointy:
            for (int side = -1; side <= 1; side += 2) {
                const int ex = cx + side * spread;
                c.set(ex - 1, top, kOutline);
                c.set(ex, top - 1, kOutline);
                c.set(ex + 1, top, kOutline);
                c.set(ex, top, kAccent);
            }
            break;
        case kEarRound:
            for (int side = -1; side <= 1; side += 2) {
                c.ellipse(cx + side * spread, top, 2, 2, kAccent);
                c.set(cx + side * spread, top, kAccentLite);
            }
            break;
        case kEarLong:
            for (int side = -1; side <= 1; side += 2) {
                const int ex = cx + side * spread;
                c.vline(ex, top - 3, top + 1, kAccent);
                c.set(ex, top - 4, kAccentLite);
            }
            break;
        case kEarHorn:
            for (int side = -1; side <= 1; side += 2) {
                const int ex = cx + side * (spread - 1);
                c.set(ex, top - 1, kOutline);
                c.set(ex, top - 2, kOutline);
                c.set(ex, top - 3, kAccent);
            }
            break;
        case kEarFlame:
            for (int side = -1; side <= 1; side += 2) {
                const int ex = cx + side * (spread - 1);
                c.set(ex, top - 1, kAccent);
                c.set(ex, top - 2, kAccentLite);
                c.set(ex + side, top - 2, kAccent);
                c.set(ex, top - 3, kAccentLite);
            }
            break;
        case kEarLeaf:
            c.ellipse(cx, top - 2, 2, 3, kAccent);
            c.set(cx, top - 3, kAccentLite);
            c.vline(cx, top - 1, top + 1, kAccentLite);
            break;
        case kEarBolt:
            for (int side = -1; side <= 1; side += 2) {
                const int ex = cx + side * (spread - 1);
                c.set(ex, top - 1, kAccent);
                c.set(ex + side, top - 2, kAccent);
                c.set(ex + side, top - 3, kAccentLite);
                c.set(ex, top - 4, kAccentLite);
            }
            break;
        case kEarCrystal:
            c.ellipse(cx, top - 1, 2, 3, kAccent);
            c.set(cx, top - 2, kAccentLite);
            c.set(cx - 1, top, kAccentLite);
            break;
        case kEarGear:
            c.rect(cx - 2, top - 3, 5, 2, kAccent);
            c.set(cx - 2, top - 1, kAccent);
            c.set(cx + 2, top - 1, kAccent);
            c.set(cx, top - 4, kAccentLite);
            break;
        default:
            break;
    }
}

void draw_tail(Canvas & c, int x, int y, Tail style, int bob) {
    switch (style) {
        case kTailCurly:
            c.set(x, y, kAccent);
            c.set(x + 1, y - 1, kAccent);
            c.set(x + 2, y - 1, kAccentLite);
            c.set(x + 2, y - 2, kAccent);
            break;
        case kTailFlame:
            c.set(x, y, kAccent);
            c.set(x + 1, y - 1, kAccent);
            c.set(x + 1, y - 2, kAccentLite);
            c.set(x + 2, y - 2, kAccent);
            c.set(x + 1, y - 3, kAccentLite);
            break;
        case kTailFin:
            c.set(x, y, kAccent);
            c.set(x + 1, y, kAccentLite);
            c.set(x + 1, y - 1, kAccent);
            break;
        case kTailBolt:
            c.set(x, y, kAccent);
            c.set(x + 1, y, kAccent);
            c.set(x + 1, y - 1, kAccentLite);
            c.set(x + 2, y - 1, kAccent);
            break;
        case kTailLeaf:
            c.set(x, y, kAccent);
            c.set(x + 1, y - 1, kAccent);
            c.set(x + 2, y - 1, kAccentLite);
            break;
        case kTailStar:
            c.set(x, y, kAccent);
            c.set(x - 1, y, kAccent);
            c.set(x + 1, y, kAccent);
            c.set(x, y - 1, kAccentLite);
            break;
        case kTailSpike:
            c.set(x, y, kAccent);
            c.set(x + 1, y - 1, kAccent);
            c.set(x + 2, y - 2, kAccentLite);
            break;
        default:
            break;
    }
    (void)bob;
}

void draw_wings(Canvas & c, int cx, int cy, int spread, bool chaotic) {
    for (int side = -1; side <= 1; side += 2) {
        const int wx = cx + side * (spread + 2);
        if (chaotic) {
            c.vline(wx, cy - 5, cy + 1, kOutline);
            c.vline(wx + side, cy - 6, cy, kBodyDark);
            c.set(wx + side * 2, cy - 5, kAccent);
            c.set(wx + side * 2, cy - 2, kAccent);
        } else {
            c.ellipse(wx, cy - 2, 2, 4, kAccent);
            c.ellipse(wx + side, cy - 3, 1, 2, kAccentLite);
            c.set(wx + side, cy - 5, kWhite);
        }
    }
}

void draw_crown(Canvas & c, int cx, int top) {
    const int cy = top < 3 ? 3 : top;
    c.rect(cx - 4, cy, 9, 2, kAccent);
    c.hline(cx - 4, cx + 4, cy + 1, kBodyDark);
    c.set(cx - 4, cy - 1, kAccentLite);
    c.set(cx - 4, cy - 2, kWhite);
    c.set(cx, cy - 1, kAccentLite);
    c.set(cx, cy - 2, kWhite);
    c.set(cx + 4, cy - 1, kAccentLite);
    c.set(cx + 4, cy - 2, kWhite);
}

void draw_aura(Canvas & c, int cx, int cy, int radius, uint32_t phase) {
    if (radius > 14) radius = 14;
    static const int8_t kDirX[8] = {10, 7, 0, -7, -10, -7, 0, 7};
    static const int8_t kDirY[8] = {0, 7, 10, 7, 0, -7, -10, -7};
    for (int i = 0; i < 8; ++i) {
        const int px = cx + (kDirX[i] * radius) / 10;
        const int py = cy + (kDirY[i] * radius) / 10;
        const uint8_t slot = (((i + static_cast<int>(phase)) & 1) == 0) ? kWhite : kAccentLite;
        c.set(px, py, slot);
        if (((i + static_cast<int>(phase)) & 3) == 0) {
            c.set(px + 1, py, kAccent);
            c.set(px - 1, py, kAccent);
        }
    }
}

// ---------------------------------------------------------------------------
//  Body shapes
// ---------------------------------------------------------------------------
void render_body(Canvas & c, const Look & look, const StageMod & mod, int cx, int base_y,
                  int rx, int ry, int mood, int anim) {
    switch (look.shape) {
        case kShapeBot: {
            c.rect(cx - rx - 1, base_y - ry - 1, (rx + 1) * 2, (ry + 1) * 2, kOutline);
            c.rect(cx - rx, base_y - ry, rx * 2, ry * 2, kBody);
            c.rect(cx - rx, base_y + ry - 2, rx * 2, 2, kBodyDark);
            c.rect(cx - rx + 1, base_y - ry + 2, rx * 2 - 2, 5, kAccentLite);
            c.vline(cx, base_y - ry - 1, base_y - ry - 4, kAccent);
            c.set(cx, base_y - ry - 5, kAccentLite);
            c.rect(cx - rx + 1, base_y + ry, 3, 2, kBodyDark);
            c.rect(cx + rx - 3, base_y + ry, 3, 2, kBodyDark);
            break;
        }
        case kShapeGolem: {
            // Angular rock body built from stacked slabs.
            c.rect(cx - rx - 1, base_y - ry, (rx + 1) * 2, ry + 2, kOutline);
            c.rect(cx - rx, base_y - ry + 1, rx * 2, ry, kBody);
            c.rect(cx - rx + 2, base_y - ry - 3, (rx - 2) * 2, 4, kOutline);
            c.rect(cx - rx + 3, base_y - ry - 2, (rx - 3) * 2, 2, kBody);
            c.rect(cx - rx + 1, base_y - 2, rx * 2 - 2, 3, kBodyDark);
            c.rect(cx - rx + 2, base_y + ry, 4, 3, kBodyDark);
            c.rect(cx + rx - 5, base_y + ry, 4, 3, kBodyDark);
            break;
        }
        case kShapeBlob: {
            c.ellipse(cx, base_y, rx + 1, ry + 1, kOutline);
            c.ellipse(cx, base_y, rx, ry, kBody);
            c.ellipse(cx - rx / 2, base_y - ry / 3, 2, 2, kAccentLite);
            c.rect(cx - rx, base_y + ry - 1, rx * 2, 2, kBodyDark);
            break;
        }
        case kShapeWisp: {
            // A floating ghost: round head, wavy bottom.
            c.ellipse(cx, base_y - ry, rx, ry, kOutline);
            c.ellipse(cx, base_y - ry, rx - 1, ry - 1, kBody);
            for (int i = -rx; i <= rx; ++i) {
                const int wave = ((i + rx) / 2) % 2;
                c.set(cx + i, base_y + wave, kOutline);
                c.set(cx + i, base_y + wave + 1, kBody);
            }
            break;
        }
        case kShapeOwl: {
            c.ellipse(cx, base_y - ry, rx + 1, ry + 1, kOutline);
            c.ellipse(cx, base_y - ry, rx, ry, kBody);
            c.ellipse(cx, base_y + 1, rx - 1, ry - 3, kAccentLite);
            c.rect(cx - rx + 1, base_y + ry - 1, rx * 2 - 2, 2, kBodyDark);
            break;
        }
        case kShapeDragon: {
            c.ellipse(cx, base_y - 1, rx + 1, ry, kOutline);
            c.ellipse(cx, base_y - 1, rx, ry - 1, kBody);
            c.ellipse(cx, base_y - ry - 2, rx - 2, 4, kOutline);
            c.ellipse(cx, base_y - ry - 2, rx - 3, 3, kBody);
            c.rect(cx - 2, base_y - ry, 4, 2, kAccentLite);
            c.rect(cx - rx + 1, base_y + ry - 2, 3, 3, kBodyDark);
            c.rect(cx + rx - 3, base_y + ry - 2, 3, 3, kBodyDark);
            break;
        }
        case kShapeSprout: {
            c.ellipse(cx, base_y, rx + 1, ry, kOutline);
            c.ellipse(cx, base_y, rx, ry - 1, kBody);
            c.rect(cx - rx + 1, base_y + ry - 2, rx * 2 - 2, 3, kBodyDark);
            c.vline(cx, base_y - ry - 1, base_y - ry - 3, kAccent);
            break;
        }
        default: {
            // Four legged critter.
            c.ellipse(cx, base_y - 1, rx + 1, ry, kOutline);
            c.ellipse(cx, base_y - 1, rx, ry - 1, kBody);
            c.ellipse(cx, base_y - ry - 1, rx - 2, 4, kOutline);
            c.ellipse(cx, base_y - ry - 1, rx - 3, 3, kBody);
            c.rect(cx - rx + 1, base_y + ry - 1, 3, 3, kBodyDark);
            c.rect(cx + rx - 4, base_y + ry - 1, 3, 3, kBodyDark);
            break;
        }
    }

    (void)mod;
    (void)mood;
    (void)anim;
}

// ---------------------------------------------------------------------------
//  Module state
// ---------------------------------------------------------------------------
Canvas s_canvas;
uint32_t s_pixels[kSpritePixels];
Palette s_palette;

Species s_species = Species::Pyrobit;
Stage s_stage = Stage::Baby;
Anim s_anim = Anim::IdleA;
uint8_t s_hat = 0;
bool s_dirty = true;
uint32_t s_time_ms = 0;
uint32_t s_phase = 0;

// ---------------------------------------------------------------------------
//  Hats
//
//  Every hat is drawn on top of the head, between the head decoration and
//  the face, so the eyes and mouth stay readable.
//
//      cx   horizontal centre of the sprite
//      top  y of the head top (the same anchor the crest / crown use)
//      rx   body radius, so the hat grows with the evolution stage
// ---------------------------------------------------------------------------
void draw_hat(Canvas & c, int cx, int top, int rx) {
    switch (static_cast<Hat>(s_hat)) {
        case Hat::Crown: {
            // A seven pixel band with three points, like the species crown.
            c.hline(cx - 3, cx + 3, top - 4, kHatMain);
            c.hline(cx - 3, cx + 3, top - 3, kHatMain);
            c.hline(cx - 3, cx + 3, top - 2, kHatShade);
            c.set(cx - 3, top - 5, kHatTrim);
            c.set(cx, top - 6, kHatTrim);
            c.set(cx + 3, top - 5, kHatTrim);
            break;
        }
        case Hat::WizardHat: {
            // A tall cone with a wide brim and a sparkle at the tip.
            const int brim = top;                       // brim row
            const int cone_bottom = brim - 1;           // widest cone row
            const int tip = (cone_bottom > 9) ? cone_bottom - 9 : 0;
            const int half = 5;                         // 11 px wide at the base
            const int span = (cone_bottom > tip) ? (cone_bottom - tip) : 1;
            for (int y = tip; y <= cone_bottom; ++y) {
                const int w = (half * (y - tip)) / span;
                c.hline(cx - w, cx + w, y, kHatMain);
                if (w > 1) c.set(cx + w, y, kHatShade);
            }
            c.hline(cx - half - 1, cx + half + 1, brim, kHatMain);
            c.hline(cx - half - 1, cx + half + 1, brim + 1, kHatShade);
            c.set(cx, tip, kHatTrim);
            c.set(cx - 1, tip + 1, kHatTrim);
            c.set(cx + 1, tip + 1, kHatTrim);
            break;
        }
        case Hat::Sunglasses: {
            // A dark band across the eye row with two small glints.
            const int eye_row = top + 4;
            const int half = rx + 1;  // rx * 2 + 2 px wide
            c.hline(cx - half, cx + half, eye_row - 1, kHatMain);
            c.hline(cx - half, cx + half, eye_row, kHatMain);
            c.hline(cx - half, cx + half, eye_row + 1, kHatShade);
            c.set(cx - half + 2, eye_row - 1, kHatTrim);
            c.set(cx + half - 3, eye_row - 1, kHatTrim);
            break;
        }
        case Hat::Cap: {
            // A dome with a visor sticking out to one side.
            const int half = rx / 2;  // about rx px wide
            c.hline(cx - 3, cx + 3, top - 4, kHatMain);
            c.hline(cx - 5, cx + 5, top - 3, kHatMain);
            c.hline(cx - half, cx + half, top - 2, kHatMain);
            c.hline(cx - half, cx + half, top - 1, kHatShade);
            c.hline(cx + half + 1, cx + half + 3, top - 1, kHatShade);
            c.set(cx + half + 3, top - 1, kHatTrim);
            c.set(cx, top - 5, kHatTrim);
            break;
        }
        case Hat::Halo: {
            // A floating ellipse ring drawn as individual pixels.
            static const int kRing[16][2] = {
                {7, 0},   {6, 1},   {5, 1},   {3, 2},   {0, 2},   {-3, 2},  {-5, 1},  {-6, 1},
                {-7, 0},  {-6, -1}, {-5, -1}, {-3, -2}, {0, -2},  {3, -2},  {5, -1},  {6, -1}};
            const int cy = (top > 8) ? top - 6 : 2;
            for (int i = 0; i < 16; ++i) {
                const int x = cx + kRing[i][0];
                const int y = cy + kRing[i][1];
                c.set(x, y, (y > cy) ? kHatShade : kHatMain);
            }
            c.set(cx, cy - 2, kHatTrim);
            break;
        }
        case Hat::Scarf: {
            // A band around the neck plus a tail hanging down on one side.
            const int half = rx - 1;  // about rx * 2 px wide
            const int row = top + 6;
            c.hline(cx - half, cx + half, row, kHatMain);
            c.hline(cx - half, cx + half, row + 1, kHatMain);
            c.hline(cx - half, cx + half, row + 2, kHatShade);
            c.set(cx + half - 2, row + 1, kHatTrim);
            for (int i = 0; i < 5; ++i) {
                c.set(cx + half - 2, row + 3 + i, kHatShade);
            }
            c.set(cx + half - 2, row + 7, kHatTrim);
            break;
        }
        case Hat::None:
        default:
            break;
    }
}

// ---------------------------------------------------------------------------
//  Sprite rendering
// ---------------------------------------------------------------------------
void render() {
    const Look & look = kLooks[static_cast<int>(s_species)];
    const StageMod & mod = kStageMods[static_cast<int>(s_stage)];
    s_palette = build_palette(s_species, s_anim == Anim::Sick);
    apply_hat_palette(s_palette, static_cast<Hat>(s_hat));

    s_canvas.clear();

    const int anim = static_cast<int>(s_anim);
    const bool happy = (s_anim == Anim::Happy);
    const bool sleeping = (s_anim == Anim::Sleep);
    const bool sick = (s_anim == Anim::Sick);

    // Body metrics scale cleanly inside [2..29] across all 7 evolution stages.
    int rx = 3 + (mod.scale_num * 8) / 108;   // 7..11
    int ry = 2 + (mod.scale_num * 7) / 108;   // 5..9
    const int cx = kSpriteSize / 2;

    int bob = 0;
    if (s_anim == Anim::IdleB) bob = 1;
    if (happy) bob = -2;
    if (sleeping) bob = 1;
    if (sick) bob = static_cast<int>((s_time_ms / 120) % 2);

    const int base_y = 21 + bob;
    const bool chaotic = (s_stage == Stage::AdultChaotic);

    // Wings sit behind the body.
    if (mod.wings || chaotic) {
        draw_wings(s_canvas, cx, base_y - ry + 2, rx, chaotic);
    }

    // Aura behind everything for the legend form.
    if (mod.aura) {
        draw_aura(s_canvas, cx, base_y - ry + 2, rx + 3, s_phase);
    }

    render_body(s_canvas, look, mod, cx, base_y, rx, ry, happy ? 1 : 0, anim);

    // Subtle belly highlight on larger forms so evolutions look richer.
    if (rx >= 8 && look.shape != kShapeBot && look.shape != kShapeWisp) {
        s_canvas.ellipse(cx, base_y + 1, rx / 2, ry / 2, kAccentLite);
    }

    // Ears and crest.
    const int ear_top = base_y - ry - (look.shape == kShapeDragon ? 4 : (look.shape == kShapeBot ? 4 : 3));
    draw_ears(s_canvas, cx, ear_top, rx - 2, look.ear);

    if (mod.crest) {
        s_canvas.set(cx - 1, ear_top - 1, kAccentLite);
        s_canvas.set(cx + 1, ear_top - 1, kAccentLite);
        if (chaotic) {
            s_canvas.set(cx - 2, ear_top - 2, kAccent);
            s_canvas.set(cx + 2, ear_top - 2, kAccent);
        }
    }
    if (mod.crown) {
        draw_crown(s_canvas, cx, ear_top - 4);
    }

    // The hat goes on top of the head but below the face.
    draw_hat(s_canvas, cx, ear_top < 6 ? 6 : ear_top, rx);

    // Spikes for the chaotic / elite forms.
    if (mod.spikes) {
        for (int i = -rx + 1; i <= rx - 1; i += 3) {
            s_canvas.set(cx + i, base_y - ry - 1, kAccent);
        }
    }

    // Tail.
    if (look.tail != kTailNone) {
        draw_tail(s_canvas, cx + rx, base_y + (look.shape == kShapeWisp ? 0 : 1), look.tail, bob);
    }

    // Face.
    const int eye_y = base_y - ry + (look.shape == kShapeOwl ? 0 : 1);
    const int eye_spread = (look.shape == kShapeBot) ? rx - 1 : (rx >= 9 ? 4 : 3);
    int mood = 0;
    if (happy) mood = 1;
    if (sleeping) mood = 2;
    if (sick) mood = 3;
    draw_eyes(s_canvas, cx, eye_y, eye_spread, look.eye, mood);
    draw_mouth(s_canvas, cx, eye_y + 4, anim);

    // Animation overlays.
    if (s_anim == Anim::Sleep) {
        const int zx = cx + rx + 1;
        s_canvas.set(zx, base_y - ry - 1, kAccentLite);
        s_canvas.set(zx + 2, base_y - ry - 3, kAccentLite);
        s_canvas.set(zx + 4, base_y - ry - 5, kAccentLite);
    }
    if (s_anim == Anim::Sparkle) {
        const int phase = static_cast<int>((s_time_ms / 90) % 4);
        static const int spots[4][4] = {{-9, -6, 3, 2}, {7, -8, 2, 3}, {-6, 4, 2, 2}, {8, 3, 3, 3}};
        for (int i = 0; i < 4; ++i) {
            s_canvas.set(cx + spots[phase][0], base_y + spots[phase][1], kAccentLite);
            s_canvas.set(cx + spots[phase][2], base_y + spots[phase][3], kWhite);
        }
    }
    if (sick) {
        s_canvas.set(cx + rx - 1, eye_y - 2, kAccentLite);
    }

    // Convert the indexed canvas into ARGB8888.
    for (int i = 0; i < kSpritePixels; ++i) {
        const uint8_t slot = s_canvas.px[i];
        if (slot == kNone) {
            s_pixels[i] = 0x00000000u;
            continue;
        }
        const Rgb c = s_palette.slot[slot];
        s_pixels[i] = 0xFF000000u | (static_cast<uint32_t>(c.r) << 16) |
                      (static_cast<uint32_t>(c.g) << 8) | static_cast<uint32_t>(c.b);
    }
    s_dirty = true;
}

uint32_t s_temp_anim_ms = 0;
Anim s_base_anim = Anim::IdleA;

}  // namespace

// ---------------------------------------------------------------------------
//  Public API
// ---------------------------------------------------------------------------
void sprite_select(Species species, Stage stage, Anim animation) {
    // render() indexes kLooks[] / kStageMods[] directly: never store an
    // out-of-range species or stage (same fallback as species_info()).
    if (static_cast<int>(species) >= kSpeciesCount) species = static_cast<Species>(0);
    if (static_cast<int>(stage) >= kStageCount) stage = Stage::Baby;
    s_species = species;
    s_stage = stage;
    s_anim = animation;
    if (animation == Anim::EatA || animation == Anim::EatB ||
        animation == Anim::Happy || animation == Anim::Sparkle) {
        s_temp_anim_ms = 1000;
    } else {
        s_base_anim = animation;
        s_temp_anim_ms = 0;
    }
    render();
}

void sprite_set_hat(uint8_t hat) {
    if (hat >= static_cast<uint8_t>(Hat::Count)) hat = static_cast<uint8_t>(Hat::None);
    s_hat = hat;
    render();
}

bool sprite_tick(uint32_t dt_ms) {
    s_time_ms += dt_ms;
    bool changed = false;

    if (s_temp_anim_ms > 0) {
        s_temp_anim_ms = (s_temp_anim_ms > dt_ms) ? (s_temp_anim_ms - dt_ms) : 0;
        if (s_temp_anim_ms == 0) {
            s_anim = s_base_anim;
            render();
            return true;
        }
        if (s_anim == Anim::EatA || s_anim == Anim::EatB) {
            const uint32_t eat_phase = (s_time_ms / 180) & 1u;
            const Anim next_eat = eat_phase ? Anim::EatB : Anim::EatA;
            if (next_eat != s_anim) {
                s_anim = next_eat;
                render();
                return true;
            }
        }
    }

    const uint32_t period = (s_anim == Anim::Sick || s_anim == Anim::Sparkle) ? 180u : 500u;
    const uint32_t phase = (s_time_ms / period) & 1u;
    if (phase != s_phase) {
        s_phase = phase;
        if (s_anim == Anim::IdleA || s_anim == Anim::IdleB) {
            s_anim = phase ? Anim::IdleB : Anim::IdleA;
            changed = true;
        } else if (s_anim == Anim::Sparkle || s_anim == Anim::Sick ||
                   s_stage == Stage::Legend) {
            changed = true;
        }
        if (changed) {
            render();
            return true;
        }
    }
    return false;
}

Anim sprite_animation() { return s_anim; }

const uint32_t * sprite_pixels() { return s_pixels; }

}  // namespace game
