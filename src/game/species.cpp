// ---------------------------------------------------------------------------
//  species.cpp — the 10 playable starter species and their evolution lines.
// ---------------------------------------------------------------------------
#include "game/game.h"

namespace game {

namespace {

// The roster.  `stage_names` is indexed by the kStage* constants:
//   Baby, Child, Teen, Heroic, Chaotic, Elite, Legend
constexpr SpeciesInfo kSpecies[kSpeciesCount] = {
    // Pyrobit - Fire Lizard
    {"Pyrobit", "Fire Lizard", {0xFF, 0x57, 0x22}, {0xFF, 0xD5, 0x4F}, Food::SpicyChili,
     Passive::MiniGameXp,
     {"Emberling", "Pyrobit", "Blazetail", "Solarion", "Magmafang", "Ignisrex", "Aureliax"}},

    // Aquapup - Water Otter
    {"Aquapup", "Water Otter", {0x03, 0xA9, 0xF4}, {0x80, 0xDE, 0xEA}, Food::FreshBerry,
     Passive::SlowHygieneDecay,
     {"Droplet", "Aquapup", "Tidepaw", "Marinox", "Abyssal", "Tsunamius", "Poseidrix"}},

    // Leafkin - Forest Sprout
    {"Leafkin", "Forest Sprout", {0x4C, 0xAF, 0x50}, {0xC5, 0xE1, 0xA5}, Food::HoneyApple,
     Passive::SleepRecovery,
     {"Seedlet", "Leafkin", "Thornbud", "Sylvanguard", "Briarhex", "Verdantus", "Yggdrakin"}},

    // Voltkit - Electric Fox
    {"Voltkit", "Electric Fox", {0xFF, 0xEB, 0x3B}, {0xFF, 0x98, 0x00}, Food::BoltCandy,
     Passive::StepXp,
     {"Sparkit", "Voltkit", "Zaptail", "Raijinox", "Glitchfox", "Stormvolt", "Aetherion"}},

    // Ghosted - Spooky Wisp
    {"Ghosted", "Spooky Wisp", {0x9C, 0x27, 0xB0}, {0xE1, 0xBE, 0xE7}, Food::MoonCake,
     Passive::NoNightPenalty,
     {"Wisplet", "Ghosted", "Shadekin", "Lumispirit", "Dreadwraith", "Phantasmos", "Eclipsor"}},

    // Mechapod - Retro Bot
    {"Mechapod", "Retro Bot", {0x60, 0x7D, 0x8B}, {0x00, 0xE5, 0xFF}, Food::BatteryCrisp,
     Passive::SlowHungerDecay,
     {"Microbit", "Mechapod", "Gearbot", "Cyberknight", "Scraplord", "TitanCore", "OmegaUnit"}},

    // Starling - Cosmic Owl
    {"Starling", "Cosmic Owl", {0x3F, 0x51, 0xB5}, {0xFF, 0x80, 0xAB}, Food::StarTart,
     Passive::CoinGain,
     {"Cometchick", "Starling", "Nebulowl", "Astralwing", "Voidbeak", "Celestius", "Novarch"}},

    // Slimey - Bouncy Slime
    {"Slimey", "Bouncy Slime", {0x00, 0xE6, 0x76}, {0xB9, 0xF6, 0xCA}, Food::JellyCube,
     Passive::HealCleanXp,
     {"Blobby", "Slimey", "Jellorking", "Prismslime", "Toxblob", "Royalooze", "Omnigel"}},

    // Draclet - Mini Dragon
    {"Draclet", "Mini Dragon", {0xF4, 0x43, 0x36}, {0xFF, 0xD7, 0x00}, Food::GoldenMeat,
     Passive::AllXp,
     {"Scaleling", "Draclet", "Wyrmkin", "Skywarden", "Ashdrake", "Elderwyrm", "Chronodrake"}},

    // Pebblex - Crystal Golem
    {"Pebblex", "Crystal Golem", {0x79, 0x55, 0x48}, {0x18, 0xFF, 0xFF}, Food::GemCrunch,
     Passive::SicknessResist,
     {"Pebbit", "Pebblex", "Quartzoid", "Aegisrock", "Obsidian", "Monolith", "Astralith"}},
};

constexpr const char * kFoodNames[kFoodCount] = {
    "Rice Ball",  "Tasty Steak", "Sweet Candy",  "Spicy Chili",  "Fresh Berry", "Honey Apple",
    "Bolt Candy", "Moon Cake",   "Battery Crisp", "Star Tart",  "Jelly Cube", "Golden Meat",
    "Gem Crunch",
};

constexpr const char * kHatNames[kHatCount] = {
    "None", "Crown", "Wizard Hat", "Sunglasses", "Cap", "Halo", "Scarf",
};

// Hats get progressively more expensive.
constexpr uint16_t kHatPrices[kHatCount] = {0, 120, 90, 60, 40, 150, 75};

constexpr const char * kPassiveNames[static_cast<int>(Passive::Count)] = {
    "None",
    "+15% Mini-Game XP",
    "Slower Hygiene Decay",
    "+20% Sleep Recovery",
    "+20% Step XP",
    "No Night Mood Penalty",
    "Slower Hunger Decay",
    "+20% Coin Gain",
    "+25% Heal / Clean XP",
    "+10% All XP",
    "High Sickness Resist",
};

}  // namespace

const SpeciesInfo & species_info(Species species) {
    const int index = static_cast<int>(species);
    if (index < 0 || index >= kSpeciesCount) {
        return kSpecies[0];
    }
    return kSpecies[index];
}

const char * stage_name(Species species, Stage stage) {
    const SpeciesInfo & info = species_info(species);
    const int index = static_cast<int>(stage);
    if (index < 0 || index >= kStageCount) {
        return info.stage_names[0];
    }
    return info.stage_names[index];
}

const char * food_name(Food food) {
    const int index = static_cast<int>(food);
    if (index < 0 || index >= kFoodCount) {
        return kFoodNames[0];
    }
    return kFoodNames[index];
}

const char * hat_name(Hat hat) {
    const int index = static_cast<int>(hat);
    if (index < 0 || index >= kHatCount) {
        return kHatNames[0];
    }
    return kHatNames[index];
}

uint16_t hat_price(Hat hat) {
    const int index = static_cast<int>(hat);
    if (index < 0 || index >= kHatCount) {
        return 0;
    }
    return kHatPrices[index];
}

const char * passive_name(Passive passive) {
    const int index = static_cast<int>(passive);
    if (index < 0 || index >= static_cast<int>(Passive::Count)) {
        return kPassiveNames[0];
    }
    return kPassiveNames[index];
}

}  // namespace game
