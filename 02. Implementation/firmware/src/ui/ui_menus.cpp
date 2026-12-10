// ---------------------------------------------------------------------------
//  ui_menus.cpp — the menu screens of PIXELPOCKET COLOUR.
//
//    Feed, Play, More, Shop, Wardrobe, Stats & Dex, Settings and the
//    hidden debug menu.
//
//  HARD RULE: pure LVGL v9 + plain C++.  No ESP32 / Arduino headers.
// ---------------------------------------------------------------------------
#include "ui/ui_screens.h"

#include <stdio.h>
#include <string.h>

#include "assets/assets.h"
#include "game/game.h"
#include "ui/ui_icons.h"
#include "ui/ui_main.h"
#include "ui/ui_theme.h"
#include "ui/ui_widgets.h"
#include "ui/ui_fx.h"

namespace stopwatch {
namespace ui {
namespace {

// ---------------------------------------------------------------------------
//  Page scaffolding
// ---------------------------------------------------------------------------

enum PageId {
    kFeed = 0,
    kPlay,
    kMore,
    kShop,
    kWardrobe,
    kStats,
    kSettings,
    kDebug,
    kPageCount,
};

struct Page {
    lv_obj_t * root = nullptr;
    lv_obj_t * title = nullptr;
    lv_obj_t * coins = nullptr;
    List list;
    bool built = false;
};

lv_obj_t * s_menu_parent = nullptr;
Page s_pages[kPageCount];

// Extra widgets that live outside of a list.
lv_obj_t * s_xp_bar = nullptr;
lv_obj_t * s_dex_cell[10] = {nullptr};
lv_obj_t * s_dex[10] = {nullptr};
lv_obj_t * s_dex_star[10] = {nullptr};

lv_obj_t * s_bright_slider = nullptr;
lv_obj_t * s_bright_label = nullptr;
lv_obj_t * s_reset_modal = nullptr;

Screen s_visible = Screen::Feed;
bool s_dirty = false;
bool s_reveal_pending = false;
bool s_reset_modal_open = false;
int s_selected_row = 0;
uint32_t s_stats_refresh_ms = 0;

PageId page_of(Screen screen) {
    switch (screen) {
        case Screen::Play:     return kPlay;
        case Screen::More:     return kMore;
        case Screen::Shop:     return kShop;
        case Screen::Wardrobe: return kWardrobe;
        case Screen::Stats:    return kStats;
        case Screen::Settings: return kSettings;
        case Screen::Debug:    return kDebug;
        default:               return kFeed;
    }
}

void go_back() {
    if (s_reset_modal_open) {
        s_reset_modal_open = false;
        if (s_reset_modal != nullptr) lv_obj_set_hidden(s_reset_modal, true);
        return;
    }
    switch (s_visible) {
        case Screen::Shop:
        case Screen::Wardrobe:
        case Screen::Stats:
        case Screen::Settings:
        case Screen::Debug:
            ui::show(Screen::More);
            break;
        default:
            ui::show(Screen::Stage);
            break;
    }
}

// ---------------------------------------------------------------------------
//  Small helpers
// ---------------------------------------------------------------------------

void update_coins(Page & p) {
    char buf[24];
    snprintf(buf, sizeof(buf), "%luC", (unsigned long)game::state().stats.coins);
    set_label_text_if_changed(p.coins, buf);
}

void on_back(lv_event_t * e) {
    LV_UNUSED(e);
    go_back();
}

void on_navigate(lv_event_t * e) {
    const intptr_t target = (intptr_t)lv_event_get_user_data(e);
    ui::show(static_cast<Screen>(target));
}

void do_feed(int index) {
    static const game::Action actions[4] = {
        game::Action::FeedRice, game::Action::FeedSteak,
        game::Action::FeedFavorite, game::Action::FeedCandy
    };

    if (index < 0 || index > 3) return;

    const uint32_t coins_before = game::state().stats.coins;
    if (game::apply(actions[index], 0)) {
        toast("YUMMY!", kColGold);
        // Feedback on the picked row; the pet chomps when the stage returns.
        Page & p = s_pages[kFeed];
        const lv_coord_t row_y = 106 + 24 + index * (p.list.row_height + 4);
        BurstSpec spec;
        spec.x = 322;
        spec.y = row_y;
        spec.count = (index == 2) ? 5 : 3;
        spec.angle_min = 230;
        spec.angle_max = 310;
        spec.speed_min = 12;
        spec.speed_max = 24;
        spec.gravity = 2;
        spec.life_ms = 900;
        spec.size = 20;
        fx_burst(index == 2 ? Icon::Heart : Icon::Sparkle, spec);
        const uint32_t spent = coins_before - game::state().stats.coins;
        if (spent > 0u && spent <= coins_before) {
            char buf[16];
            snprintf(buf, sizeof(buf), "-%luC", static_cast<unsigned long>(spent));
            fx_popup(buf, kColGold, 330, row_y - 8, font_sub());
        }
        stage_queue_fx(StageFx::Feed);
    } else if (!game::state().hatched) {
        toast("HATCH EGG FIRST", kColTextDim);
    } else {
        toast("NOT ENOUGH COINS", kColRed);
    }
    s_dirty = true;
}

void on_feed_row(lv_event_t * e) {
    do_feed((int)(intptr_t)lv_event_get_user_data(e));
}

void do_play(int index) {
    static const game::MiniGameKind kinds[3] = {
        game::MiniGameKind::BerryCatch,
        game::MiniGameKind::TimingStrike,
        game::MiniGameKind::RetroMemory
    };

    if (index < 0 || index > 2) return;

    if (game::minigame_start(kinds[index])) {
        ui::show(Screen::MiniGame);
    } else {
        toast("BUSY!", kColRed);
    }
}

void on_play_row(lv_event_t * e) {
    do_play((int)(intptr_t)lv_event_get_user_data(e));
}

void on_shop_row(lv_event_t * e) {
    const intptr_t hat = (intptr_t)lv_event_get_user_data(e);

    if (hat < 0) {
        if (game::apply(game::Action::BuyVitamin, 0)) {
            toast("BOOSTED!", kColGreen);
            particle_spawn(Icon::Sparkle, kColGreen);
        } else {
            toast("NOT ENOUGH COINS", kColRed);
        }
        s_dirty = true;
        return;
    }

    const uint16_t bit = static_cast<uint16_t>(1u << hat);
    if (game::state().hat_owned & bit) {
        toast("ALREADY OWNED", kColTextDim);
    } else if (game::apply(game::Action::BuyHat, static_cast<uint32_t>(hat))) {
        toast("PURCHASED!", kColGreen);
        particle_spawn(Icon::Coin, kColGold);
    } else {
        toast("NOT ENOUGH COINS", kColRed);
    }
    s_dirty = true;
}

void on_wardrobe_row(lv_event_t * e) {
    const intptr_t hat = (intptr_t)lv_event_get_user_data(e);
    if (hat < 0) return;

    if (game::apply(game::Action::EquipHat, static_cast<uint32_t>(hat))) {
        toast(game::hat_name(static_cast<game::Hat>(hat)), kColCyan);
    } else {
        toast("NOT OWNED", kColRed);
    }
    s_dirty = true;
}

void update_brightness_ui(uint8_t value) {
    char buf[24];
    snprintf(buf, sizeof(buf), "BRIGHTNESS  %u%%", (unsigned)value);
    set_label_text_if_changed(s_bright_label, buf);
    if (s_bright_slider != nullptr && lv_slider_get_value(s_bright_slider) != value) {
        lv_slider_set_value(s_bright_slider, value, LV_ANIM_OFF);
    }
}

void on_settings_row(lv_event_t * e) {
    const intptr_t index = (intptr_t)lv_event_get_user_data(e);

    switch (index) {
        case 0: game::apply(game::Action::ToggleSound, 0); break;
        case 1: game::apply(game::Action::ToggleVoice, 0); break;
        case 2: game::apply(game::Action::ToggleChiptune, 0); break;
        case 3: game::apply(game::Action::ToggleHaptics, 0); break;
        case 4: {
            uint8_t next = static_cast<uint8_t>(game::state().brightness + 20u);
            if (next > 100u) next = 20u;
            game::apply(game::Action::SetBrightness, next);
            update_brightness_ui(next);
            break;
        }
        case 5:
            s_reset_modal_open = true;
            if (s_reset_modal != nullptr) {
                lv_obj_set_hidden(s_reset_modal, false);
                lv_obj_move_to_index(s_reset_modal, -1);
            }
            break;
        default: break;
    }
    s_dirty = true;
}

void on_brightness_changed(lv_event_t * e) {
    lv_obj_t * obj = static_cast<lv_obj_t *>(lv_event_get_target(e));
    if (obj == nullptr) return;
    const uint32_t val = static_cast<uint32_t>(lv_slider_get_value(obj));
    game::apply(game::Action::SetBrightness, val);
    update_brightness_ui(static_cast<uint8_t>(val));
}

void on_reset_yes(lv_event_t * e) {
    LV_UNUSED(e);
    s_reset_modal_open = false;
    if (s_reset_modal != nullptr) lv_obj_set_hidden(s_reset_modal, true);
    game::wipe_save();
    toast("SAVE ERASED", kColRed);
    ui::show(Screen::Title);
}

void on_reset_no(lv_event_t * e) {
    LV_UNUSED(e);
    s_reset_modal_open = false;
    if (s_reset_modal != nullptr) lv_obj_set_hidden(s_reset_modal, true);
}

struct DebugRow {
    Icon id;
    const char * title;
    game::Action action;
    uint32_t param;
};

DebugRow s_debug_rows[] = {
    { Icon::Star,     "+1 LEVEL",       game::Action::DebugLevelUp,          0   },
    { Icon::Chart,    "SET LV 1",       game::Action::DebugSetLevel,         1   },
    { Icon::Chart,    "SET LV 10",      game::Action::DebugSetLevel,         10  },
    { Icon::Chart,    "SET LV 25",      game::Action::DebugSetLevel,         25  },
    { Icon::Chart,    "SET LV 50",      game::Action::DebugSetLevel,         50  },
    { Icon::Chart,    "SET LV 80",      game::Action::DebugSetLevel,         80  },
    { Icon::Chart,    "SET LV 100",     game::Action::DebugSetLevel,         100 },
    { Icon::Energy,   "HEROIC/CHAOTIC", game::Action::DebugToggleCareBranch, 0   },
    { Icon::Sparkle,  "NEXT SPECIES",   game::Action::DebugSetSpecies,       0   },
    { Icon::Skull,    "TRIGGER SICK",   game::Action::DebugSick,             0   },
    { Icon::Poop,     "POOP +1",        game::Action::DebugPoop,             0xFFu },
    { Icon::Coin,     "+500 COINS",     game::Action::DebugCoins,            0   },
    { Icon::Energy,   "+100 STEPS",     game::Action::DebugSteps,            0   },
    { Icon::Star,     "FORCE DAY",      game::Action::DebugTimeOfDay,        0   },
    { Icon::Star,     "FORCE SUNSET",   game::Action::DebugTimeOfDay,        1   },
    { Icon::Star,     "FORCE NIGHT",    game::Action::DebugTimeOfDay,        2   },
    { Icon::Egg,      "HATCH NOW",      game::Action::DebugHatch,            0   },
    { Icon::Trophy,   "EVOLVE NOW",     game::Action::DebugEvolve,           0   },
};

void on_debug_row(lv_event_t * e) {
    const intptr_t index = (intptr_t)lv_event_get_user_data(e);
    if (index < 0 || index >= (int)(sizeof(s_debug_rows) / sizeof(s_debug_rows[0]))) return;

    game::apply(s_debug_rows[index].action, s_debug_rows[index].param);
    toast("OK", kColGreen);
    s_dirty = true;
}

void trigger_row(Page & p, int row) {
    if (row < 0 || row >= p.list.count) return;
    if (p.list.rows[row] == nullptr || p.list.cbs[row] == nullptr) return;
    lv_obj_send_event(p.list.rows[row], LV_EVENT_CLICKED, p.list.args[row]);
}

// ---------------------------------------------------------------------------
//  Page refresh
// ---------------------------------------------------------------------------

void refresh_feed() {
    Page & p = s_pages[kFeed];
    list_clear(&p.list);

    const game::SpeciesInfo & info = game::species_info(game::state().species);

    list_add(&p.list, Icon::Feed,  "Rice Ball",  "FREE", kColGreen, on_feed_row, (void *)(intptr_t)0);
    list_add(&p.list, Icon::Feed,  "Tasty Steak", "10 C", kColGold, on_feed_row, (void *)(intptr_t)1);
    list_add(&p.list, Icon::Heart, game::food_name(info.favorite), "20 C", kColGold,
             on_feed_row, (void *)(intptr_t)2);
    list_add(&p.list, Icon::Star,  "Sweet Candy", "5 C", kColGold, on_feed_row, (void *)(intptr_t)3);

    update_coins(p);
}

void refresh_play() {
    Page & p = s_pages[kPlay];
    list_clear(&p.list);

    list_add(&p.list, Icon::Sparkle, "Berry Catch", "25 SEC", kColGreen, on_play_row, (void *)(intptr_t)0);
    list_add(&p.list, Icon::Energy,  "Timing Strike", "5 ROUNDS", kColGold, on_play_row, (void *)(intptr_t)1);
    list_add(&p.list, Icon::Chart,   "Retro Memory", "SIMON", kColPurple, on_play_row, (void *)(intptr_t)2);

    update_coins(p);
}

void refresh_more() {
    Page & p = s_pages[kMore];
    list_clear(&p.list);

    list_add(&p.list, Icon::Bag,   "Shop",       "", kColText,   on_navigate, (void *)(intptr_t)Screen::Shop);
    list_add(&p.list, Icon::Hat,   "Wardrobe",   "", kColText,   on_navigate, (void *)(intptr_t)Screen::Wardrobe);
    list_add(&p.list, Icon::Chart, "Stats & Dex", "", kColText,  on_navigate, (void *)(intptr_t)Screen::Stats);
    list_add(&p.list, Icon::Gear,  "Settings",   "", kColText,   on_navigate, (void *)(intptr_t)Screen::Settings);
    list_add(&p.list, Icon::Count, "Test Mode",  "", kColOrange, on_navigate, (void *)(intptr_t)Screen::Debug);

    update_coins(p);
}

void refresh_shop() {
    Page & p = s_pages[kShop];
    list_clear(&p.list);

    const game::State & st = game::state();
    for (int i = 1; i < game::kHatCount; ++i) {
        const game::Hat hat = static_cast<game::Hat>(i);
        const bool owned = (st.hat_owned & (1u << i)) != 0u;
        char price[16];
        snprintf(price, sizeof(price), "%u C", (unsigned)game::hat_price(hat));

        list_add(&p.list, Icon::Hat, game::hat_name(hat),
                 owned ? "OWNED" : price, owned ? kColGreen : kColGold,
                 on_shop_row, (void *)(intptr_t)i);
    }

    list_add(&p.list, Icon::Energy, "Vitamin Boost", "30 C", kColGold, on_shop_row, (void *)(intptr_t)-1);

    update_coins(p);
}

void refresh_wardrobe() {
    Page & p = s_pages[kWardrobe];
    list_clear(&p.list);

    const game::State & st = game::state();
    int owned = 0;
    for (int i = 1; i < game::kHatCount; ++i) {
        if ((st.hat_owned & (1u << i)) == 0u) continue;
        ++owned;
        const bool equipped = (st.hat == i);
        list_add(&p.list, Icon::Hat, game::hat_name(static_cast<game::Hat>(i)),
                 equipped ? "EQUIPPED" : "WEAR IT", equipped ? kColCyan : kColTextDim,
                 on_wardrobe_row, (void *)(intptr_t)i);
    }

    if (owned == 0) {
        list_add(&p.list, Icon::Bag, "No hats yet", "VISIT SHOP", kColTextDim, nullptr, nullptr);
    }

    update_coins(p);
}

void update_stats_values() {
    Page & p = s_pages[kStats];
    const game::State & st = game::state();
    char buf[32];

    const uint32_t need = game::xp_to_next(st.level);
    const uint32_t percent = (need > 0u && st.xp < need) ? ((st.xp * 100u) / need) : 100u;
    progress_bar_set(s_xp_bar, static_cast<uint8_t>(percent > 100u ? 100u : percent));

    snprintf(buf, sizeof(buf), "LV.%u", (unsigned)st.level);
    list_set_value(p.list.rows[0], buf, kColGold);

    list_set_value(p.list.rows[1], game::stage_name(st.species, st.stage), kColCyan);

    snprintf(buf, sizeof(buf), "%u", (unsigned)st.stats.care_score);
    list_set_value(p.list.rows[2], buf, care_color(st.stats.care_score));

    const uint8_t values[4] = {
        st.stats.hunger, st.stats.happiness, st.stats.energy, st.stats.hygiene
    };
    for (int i = 0; i < 4; ++i) {
        snprintf(buf, sizeof(buf), "%u%%", (unsigned)values[i]);
        list_set_value(p.list.rows[3 + i], buf, stat_color(values[i]));
    }

    list_set_value(p.list.rows[7], st.stats.sick ? "YES" : "NO",
                   st.stats.sick ? kColRed : kColGreen);

    snprintf(buf, sizeof(buf), "%u", (unsigned)st.stats.poop);
    list_set_value(p.list.rows[8], buf, st.stats.poop ? kColOrange : kColGreen);

    snprintf(buf, sizeof(buf), "%lu C", (unsigned long)st.stats.coins);
    list_set_value(p.list.rows[9], buf, kColGold);

    snprintf(buf, sizeof(buf), "%lu", (unsigned long)st.stats.total_steps);
    list_set_value(p.list.rows[10], buf, kColText);

    const uint32_t days = st.stats.age_seconds / 86400u;
    const uint32_t hours = (st.stats.age_seconds % 86400u) / 3600u;
    snprintf(buf, sizeof(buf), "%ud %uh", (unsigned)days, (unsigned)hours);
    list_set_value(p.list.rows[11], buf, kColTextDim);

    update_coins(p);

    for (int i = 0; i < 10; ++i) {
        if (s_dex[i] == nullptr) continue;
        const bool unlocked = (st.trophies & (1u << i)) != 0u;
        const bool legend = (st.legend_flags & (1u << i)) != 0u;

        if (unlocked) {
            const lv_image_dsc_t * dsc = static_cast<const lv_image_dsc_t *>(assets::portrait(i));
            if (dsc != nullptr) lv_image_set_src(s_dex[i], dsc);
            lv_obj_set_style_image_opa(s_dex[i], LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_size(s_dex[i], 40, 40);
            lv_image_set_inner_align(s_dex[i], LV_IMAGE_ALIGN_STRETCH);
            lv_obj_center(s_dex[i]);
        } else {
            const lv_image_dsc_t * dsc = icon(Icon::Egg);
            if (dsc != nullptr) lv_image_set_src(s_dex[i], dsc);
            lv_obj_set_style_image_opa(s_dex[i], LV_OPA_40, LV_PART_MAIN);
            lv_obj_set_size(s_dex[i], 28, 28);
            lv_image_set_inner_align(s_dex[i], LV_IMAGE_ALIGN_CENTER);
            lv_obj_center(s_dex[i]);
        }

        if (s_dex_cell[i] != nullptr) {
            const uint32_t ring = legend ? kColGold : (unlocked ? kColCyan : kColTrack);
            lv_obj_set_style_border_color(s_dex_cell[i], lv_color_hex(ring), LV_PART_MAIN);
            lv_obj_set_style_border_width(s_dex_cell[i], unlocked ? 2 : 1, LV_PART_MAIN);
        }

        if (s_dex_star[i] != nullptr) {
            lv_obj_set_hidden(s_dex_star[i], !legend);
        }
    }
}

void refresh_stats() {
    Page & p = s_pages[kStats];
    list_clear(&p.list);

    list_add(&p.list, Icon::Star,    "Level",       "", kColText, nullptr, nullptr);
    list_add(&p.list, Icon::Energy,  "Stage",       "", kColCyan, nullptr, nullptr);
    list_add(&p.list, Icon::Heart,   "Care Score",  "", kColText, nullptr, nullptr);
    list_add(&p.list, Icon::Feed,    "Hunger",      "", kColText, nullptr, nullptr);
    list_add(&p.list, Icon::Sparkle, "Happy",       "", kColText, nullptr, nullptr);
    list_add(&p.list, Icon::Energy,  "Energy",      "", kColText, nullptr, nullptr);
    list_add(&p.list, Icon::Clean,   "Clean",       "", kColText, nullptr, nullptr);
    list_add(&p.list, Icon::Skull,   "Sick",        "", kColText, nullptr, nullptr);
    list_add(&p.list, Icon::Poop,    "Poop",        "", kColText, nullptr, nullptr);
    list_add(&p.list, Icon::Coin,    "Coins",       "", kColGold, nullptr, nullptr);
    list_add(&p.list, Icon::Chart,   "Total Steps", "", kColText, nullptr, nullptr);
    list_add(&p.list, Icon::Count,   "Age",         "", kColText, nullptr, nullptr);

    update_stats_values();
}

void refresh_settings() {
    Page & p = s_pages[kSettings];
    list_clear(&p.list);

    const game::State & st = game::state();
    char bright_buf[16];
    snprintf(bright_buf, sizeof(bright_buf), "%u%%", (unsigned)st.brightness);

    list_add(&p.list, Icon::Energy,  "Sound",      st.sound_on ? "ON" : "OFF",
             st.sound_on ? kColGreen : kColRed, on_settings_row, (void *)(intptr_t)0);
    list_add(&p.list, Icon::Heart,   "Voice Clips", st.voice_on ? "ON" : "OFF",
             st.voice_on ? kColGreen : kColRed, on_settings_row, (void *)(intptr_t)1);
    list_add(&p.list, Icon::Sparkle, "Chiptune",   st.chiptune_on ? "ON" : "OFF",
             st.chiptune_on ? kColGreen : kColRed, on_settings_row, (void *)(intptr_t)2);
    list_add(&p.list, Icon::Energy,  "Haptics",    st.haptics_on ? "ON" : "OFF",
             st.haptics_on ? kColGreen : kColRed, on_settings_row, (void *)(intptr_t)3);
    list_add(&p.list, Icon::Gear,    "Brightness", bright_buf, kColGold,
             on_settings_row, (void *)(intptr_t)4);
    list_add(&p.list, Icon::Skull,   "Reset Save", "WIPE", kColRed,
             on_settings_row, (void *)(intptr_t)5);

    update_brightness_ui(st.brightness);
    update_coins(p);
}

void refresh_debug() {
    Page & p = s_pages[kDebug];
    list_clear(&p.list);

    s_debug_rows[8].param = static_cast<uint32_t>(game::state().species) + 1u;

    for (int i = 0; i < (int)(sizeof(s_debug_rows) / sizeof(s_debug_rows[0])); ++i) {
        list_add(&p.list, s_debug_rows[i].id, s_debug_rows[i].title, "",
                 kColText, on_debug_row, (void *)(intptr_t)i);
    }

    update_coins(p);
}

void refresh_page(PageId id) {
    switch (id) {
        case kFeed:     refresh_feed(); break;
        case kPlay:     refresh_play(); break;
        case kMore:     refresh_more(); break;
        case kShop:     refresh_shop(); break;
        case kWardrobe: refresh_wardrobe(); break;
        case kStats:    refresh_stats(); break;
        case kSettings: refresh_settings(); break;
        case kDebug:    refresh_debug(); break;
        default: break;
    }

    Page & p = s_pages[id];
    if (p.list.count <= 0) {
        s_selected_row = -1;
    } else {
        if (s_selected_row < 0 || s_selected_row >= p.list.count) s_selected_row = 0;
        list_set_selected(&p.list, s_selected_row);
    }
}

void ensure_page(PageId id);

void show_page(PageId active) {
    ensure_page(active);
    for (int i = 0; i < kPageCount; ++i) {
        lv_obj_t * root = s_pages[i].root;
        if (root == nullptr) continue;
        const bool on = (i == static_cast<int>(active));
        lv_obj_set_hidden(root, !on);
        if (on) lv_obj_move_to_index(root, -1);
    }
}

void ensure_page(PageId id) {
    if (s_menu_parent == nullptr) return;
    const int i = static_cast<int>(id);
    if (i < 0 || i >= kPageCount || s_pages[i].built) return;

    struct PageSpec {
        const char * title;
        lv_coord_t list_y;
        lv_coord_t list_h;
        lv_coord_t row_h;
    };
    static constexpr PageSpec kLayout[kPageCount] = {
        { "FEED",      106, 256, 46 },
        { "PLAY",      106, 256, 46 },
        { "MORE",      106, 256, 46 },
        { "SHOP",      106, 256, 46 },
        { "WARDROBE",  106, 256, 46 },
        { "STATS",     102, 116, 36 },
        { "SETTINGS",  104, 148, 44 },
        { "TEST MODE", 106, 256, 46 },
    };

    Page & p = s_pages[i];
    p.root = layer(s_menu_parent);

    lv_obj_t * hud = card(p.root, 106, 48, 256, 46, kColBgSoft, 23);
    lv_obj_set_style_border_color(hud, lv_color_hex(kColTrack), LV_PART_MAIN);
    lv_obj_set_style_border_width(hud, 1, LV_PART_MAIN);

    icon_button(hud, Icon::Back, 4, 2, 42, kColCard, on_back, nullptr);

    p.title = make_label(hud, kLayout[i].title, font_sub(), kColText);
    lv_obj_set_pos(p.title, 54, 12);

    p.coins = make_label(hud, "0C", font_sub(), kColGold);
    lv_obj_set_width(p.coins, 72);
    lv_obj_set_style_text_align(p.coins, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_set_pos(p.coins, 256 - 14 - 72, 12);

    list_create(&p.list, p.root, 88, kLayout[i].list_y, 292, kLayout[i].list_h);
    list_set_row_height(&p.list, kLayout[i].row_h);

    if (id != kStats) {
        lv_obj_t * hint = card(p.root, 102, 370, 264, 26, kColCard, 13);
        lv_obj_set_style_border_color(hint, lv_color_hex(kColCyan), LV_PART_MAIN);
        lv_obj_set_style_border_opa(hint, LV_OPA_60, LV_PART_MAIN);
        lv_obj_set_style_border_width(hint, 1, LV_PART_MAIN);
        lv_obj_t * hl = make_label(hint, "A: NEXT  •  B: PICK  •  HOLD A: BACK",
                                   font_micro(), kColText);
        lv_obj_set_width(hl, 256);
        lv_obj_set_style_text_align(hl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_center(hl);
    }

    if (id == kStats) {
        lv_obj_t * dex_card = card(p.root, 88, 224, 292, 158, kColBgSoft, 28);
        lv_obj_set_style_border_color(dex_card, lv_color_hex(kColTrack), LV_PART_MAIN);
        lv_obj_set_style_border_width(dex_card, 1, LV_PART_MAIN);

        lv_obj_t * xp_lbl = make_label(dex_card, "XP TO NEXT LEVEL", font_micro(), kColTextDim);
        lv_obj_set_pos(xp_lbl, 16, 8);

        s_xp_bar = progress_bar(dex_card, 16, 22, 260, 8, kColCyan);

        lv_obj_t * dex_lbl = make_label(dex_card, "TROPHY DEX", font_micro(), kColTextDim);
        lv_obj_set_pos(dex_lbl, 16, 34);

        for (int idx = 0; idx < 10; ++idx) {
            const lv_coord_t x = 16 + (idx % 5) * 54;
            const lv_coord_t y = 52 + (idx / 5) * 50;

            lv_obj_t * cell = card(dex_card, x, y, 44, 44, kColCard, LV_RADIUS_CIRCLE);
            lv_obj_set_style_clip_corner(cell, true, LV_PART_MAIN);
            lv_obj_set_style_border_color(cell, lv_color_hex(kColTrack), LV_PART_MAIN);
            lv_obj_set_style_border_width(cell, 1, LV_PART_MAIN);
            s_dex_cell[idx] = cell;

            lv_obj_t * img = lv_image_create(cell);
            lv_image_set_antialias(img, false);
            lv_obj_set_size(img, 40, 40);
            lv_obj_center(img);
            s_dex[idx] = img;

            lv_obj_t * star = icon_image(dex_card, Icon::Star, 0, 16);
            if (star != nullptr) {
                lv_obj_set_pos(star, x + 28, y + 28);
                lv_obj_set_hidden(star, true);
                s_dex_star[idx] = star;
            }
        }

        lv_obj_t * stat_hint = card(p.root, 124, 388, 220, 24, kColCard, 12);
        lv_obj_set_style_border_color(stat_hint, lv_color_hex(kColCyan), LV_PART_MAIN);
        lv_obj_set_style_border_opa(stat_hint, LV_OPA_60, LV_PART_MAIN);
        lv_obj_set_style_border_width(stat_hint, 1, LV_PART_MAIN);
        lv_obj_t * shl = make_label(stat_hint, "A: PAGE  •  B / HOLD A: BACK",
                                    font_micro(), kColText);
        lv_obj_set_width(shl, 212);
        lv_obj_set_style_text_align(shl, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_center(shl);
    } else if (id == kSettings) {
        lv_obj_t * bright_card = card(p.root, 88, 260, 292, 64, kColBgSoft, 28);
        lv_obj_set_style_border_color(bright_card, lv_color_hex(kColTrack), LV_PART_MAIN);
        lv_obj_set_style_border_width(bright_card, 1, LV_PART_MAIN);

        s_bright_label = make_label(bright_card, "BRIGHTNESS  80%", font_micro(), kColText);
        lv_obj_set_pos(s_bright_label, 22, 10);

        s_bright_slider = lv_slider_create(bright_card);
        lv_obj_set_size(s_bright_slider, 248, 12);
        lv_obj_set_pos(s_bright_slider, 22, 36);
        lv_slider_set_range(s_bright_slider, 10, 100);
        lv_slider_set_value(s_bright_slider, game::state().brightness, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(s_bright_slider, lv_color_hex(kColTrack), LV_PART_MAIN);
        lv_obj_set_style_bg_opa(s_bright_slider, LV_OPA_COVER, LV_PART_MAIN);
        lv_obj_set_style_radius(s_bright_slider, LV_RADIUS_CIRCLE, LV_PART_MAIN);
        lv_obj_set_style_bg_color(s_bright_slider, lv_color_hex(kColGold), LV_PART_INDICATOR);
        lv_obj_set_style_bg_opa(s_bright_slider, LV_OPA_COVER, LV_PART_INDICATOR);
        lv_obj_set_style_radius(s_bright_slider, LV_RADIUS_CIRCLE, LV_PART_INDICATOR);
        lv_obj_set_style_bg_color(s_bright_slider, lv_color_hex(kColText), LV_PART_KNOB);
        lv_obj_set_style_border_color(s_bright_slider, lv_color_hex(kColGold), LV_PART_KNOB);
        lv_obj_set_style_border_width(s_bright_slider, 2, LV_PART_KNOB);
        lv_obj_add_event_cb(s_bright_slider, on_brightness_changed, LV_EVENT_VALUE_CHANGED, nullptr);

        s_reset_modal = card(p.root, 94, 140, 280, 176, kColCard, 32);
        lv_obj_set_style_border_color(s_reset_modal, lv_color_hex(kColRed), LV_PART_MAIN);
        lv_obj_set_style_border_width(s_reset_modal, 2, LV_PART_MAIN);
        lv_obj_set_hidden(s_reset_modal, true);

        lv_obj_t * reset_title = make_label(s_reset_modal, "ARE YOU SURE?", font_small(), kColRed);
        lv_obj_set_width(reset_title, 250);
        lv_obj_set_style_text_align(reset_title, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_align(reset_title, LV_ALIGN_TOP_MID, 0, 22);

        lv_obj_t * reset_sub = make_label(s_reset_modal, "ERASE ALL PET PROGRESS", font_micro(), kColTextDim);
        lv_obj_set_width(reset_sub, 250);
        lv_obj_set_style_text_align(reset_sub, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
        lv_obj_align(reset_sub, LV_ALIGN_TOP_MID, 0, 56);

        text_button(s_reset_modal, "YES", 24, 108, 104, 44, kColRed, kColText,
                    on_reset_yes, nullptr);
        text_button(s_reset_modal, "NO", 152, 108, 104, 44, kColBgSoft, kColText,
                    on_reset_no, nullptr);
    }

    p.built = true;
}

// ---------------------------------------------------------------------------
//  Screen API
// ---------------------------------------------------------------------------

void menus_create(lv_obj_t * parent) {
    s_menu_parent = parent;
}

void menus_enter(Screen screen) {
    s_visible = screen;
    s_dirty = true;
    s_reveal_pending = true;
    s_selected_row = 0;
    s_stats_refresh_ms = 0;
    s_reset_modal_open = false;
    if (s_reset_modal != nullptr) lv_obj_set_hidden(s_reset_modal, true);
    show_page(page_of(screen));
    // Over the static control hint, not over the first list row (y 106+),
    // which is usually the row the toast is about.
    toast_set_anchor(366);
}

void menus_tick(uint32_t dt_ms) {
    if (s_visible == Screen::Stats) {
        s_stats_refresh_ms += dt_ms;
        if (!s_dirty && s_stats_refresh_ms >= 500u) {
            s_stats_refresh_ms = 0;
            update_stats_values();
            return;
        }
    }

    if (!s_dirty) return;
    s_dirty = false;
    s_stats_refresh_ms = 0;

    refresh_page(page_of(s_visible));
    if (s_reveal_pending) {
        s_reveal_pending = false;
        list_reveal(&s_pages[page_of(s_visible)].list);
    }
}

bool menus_key(Key key, uint32_t param) {
    LV_UNUSED(param);

    if (s_reset_modal_open) {
        if (key == Key::A || key == Key::ALong || key == Key::Back) {
            on_reset_no(nullptr);
            return true;
        }
        if (key == Key::B) {
            on_reset_yes(nullptr);
            return true;
        }
        return false;
    }

    Page & p = s_pages[page_of(s_visible)];

    switch (key) {
        case Key::ALong:
        case Key::Back:
            go_back();
            return true;

        case Key::A:
            if (p.list.count <= 0) return false;
            if (s_visible == Screen::Stats) {
                s_selected_row = (s_selected_row + 3) % p.list.count;
                list_set_selected(&p.list, s_selected_row);
                const int view_idx = (s_selected_row == 0)
                                         ? 0
                                         : ((s_selected_row + 2 < p.list.count)
                                                ? s_selected_row + 2
                                                : p.list.count - 1);
                if (p.list.rows[view_idx] != nullptr) {
                    lv_obj_scroll_to_view(p.list.rows[view_idx], LV_ANIM_OFF);
                }
            } else {
                s_selected_row = (s_selected_row + 1) % p.list.count;
                list_set_selected(&p.list, s_selected_row);
            }
            return true;

        case Key::B:
            if (s_visible == Screen::Stats) {
                go_back();
                return true;
            }
            if (p.list.count > 0 && s_selected_row >= 0 && s_selected_row < p.list.count) {
                trigger_row(p, s_selected_row);
                return true;
            }
            return false;

        default:
            return false;
    }
}

}  // namespace

const ScreenApi & menus_api(void) {
    static const ScreenApi api = { menus_create, menus_enter, menus_tick, menus_key };
    return api;
}

}  // namespace ui
}  // namespace stopwatch
