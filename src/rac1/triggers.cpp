// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: what a DualSense's triggers feel like while playing (triggers.h).
#include "rac1/triggers.h"

#include <cstdint>
#include <cstdio>

#include "rac1/connect.h"
#include "rac1/data/memory.h"
#include "rac1/data/weapons.h"
#include "rac1/dualsense.h"
#include "rac1/game_access.h"
#include "rac1/lock_cam.h"
#include "rac1/move/pad.h"
#include "rac1/tags.h"
#include "rac1/trigger_tuning.h"

namespace omni_controls::rac1::triggers {

namespace {
using namespace game;
using dualsense::Side;
using trigger_feel::Block;
using trigger_feel::Feel;
using trigger_feel::Pull;
using trigger_tuning::Moment;

openrac::Mod* s_mod = nullptr;
Config s_cfg;
int s_weapon = -1;          // the last weapon in his hand (never the wrench): what Fire takes out again
const Block k_normal = trigger_feel::full_block(Feel::Normal);
Block s_shoot = k_normal;    // the feel of the trigger Shoot is on
bool s_through = false;     // Shoot counted as pressed at the last report
// Reports in a row with Shoot down while the DualSense's own trigger isn't pulled. After kNotOurs the press is another
// controller's, or a mod's. (A few: as a trigger is let go, the game's report can be a moment behind the pad.)
int s_not_ours = 0;
constexpr int kNotOurs = 8;
dualsense::Link s_told = dualsense::Link::None;
int s_traced = 0;

// The trigger a button is on, if it is one.
bool side_of(std::uint32_t button, Side& side) {
    side = button == OMNI_PAD_L2 ? Side::Left : Side::Right;
    return button == OMNI_PAD_L2 || button == OMNI_PAD_R2;
}

// A moment's feel at the strength asked: the Trigger Maker's while it runs (trigger_tuning.h), else the mod's own.
Block feel_at(Moment moment, int item, Feel own) {
    const Block* made = trigger_tuning::find(moment, item);
    return trigger_feel::scaled(made != nullptr ? *made : trigger_feel::full_block(own), s_cfg.strength);
}

// The feel of what Shoot would use now.
Block weapon_feel() {
    const int item = peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_ID));
    if (item > 0 && item != G1_ITEM_NONE && item != G1_ITEM_WRENCH) {
        s_weapon = item;
    }
    if (s_weapon < 0) {
        return k_normal;
    }
    const G1TriggerFeel& feel = g1_trigger_feel(s_weapon);
    const G1Weapon* weapon = g1_weapon_by_item(s_weapon);
    // (Holding no enemy, the Suck Cannon isn't out of ammo: it pulls them in.)
    const bool empty = !lock_cam::has_ammo(weapon) && (s_cfg.empty || g1_marked(weapon, G1_MARK_AMMO_HELD));
    return empty ? feel_at(Moment::Empty, s_weapon, feel.empty) : feel_at(Moment::Shoot, s_weapon, feel.loaded);
}

// "Shoot fires at the click": whether Shoot, down in the pad's report, counts yet.
bool counts() {
    Side side;
    Pull pull;
    if (!s_cfg.at_click || !trigger_feel::gives_way(s_shoot) || !side_of(s_cfg.buttons.shoot, side)
        || tags::has(tags::Tag::ControllerReplay) || !dualsense::pull(side, s_shoot, pull)) {
        return true;
    }
    if (pull.far == 0) {
        s_not_ours = s_not_ours < kNotOurs ? s_not_ours + 1 : s_not_ours;
        return s_not_ours >= kNotOurs || s_through;
    }
    s_not_ours = 0;
    const bool now = trigger_feel::clicked(s_shoot, s_through, pull);
    if (s_cfg.trace && now && !s_through && s_traced < 200) {
        ++s_traced;
        char line[80];
        std::snprintf(line, sizeof line, "Triggers: Shoot gave way at a pull of %d of 255 (the pad's mark %d)", pull.far,
                      pull.mark);
        s_mod->info(line);
    }
    return now;
}

void on_report(int port, std::uint8_t* report, int size) {
    const int bit = omni_pad_raw_bit(s_cfg.buttons.shoot);
    if (port != 0 || size < 2 || bit < 0 || s_cfg.strength <= 0 || !on_controller()) {
        return;
    }
    std::uint8_t& byte = report[bit / 8];  // (0 = pressed)
    const std::uint8_t mask = static_cast<std::uint8_t>(1u << (bit % 8));
    if ((byte & mask) != 0) {
        s_through = false;
        if (s_not_ours < kNotOurs) {
            s_not_ours = 0;  // (once another controller has shot, it isn't asked again until this trigger moves)
        }
        return;
    }
    s_through = counts();
    if (!s_through) {
        byte |= mask;
    }
}

// The pad found, or lost: one line in the log each time.
void tell_link() {
    const dualsense::Link now = dualsense::link();
    if (now == s_told) {
        return;
    }
    s_told = now;
    switch (now) {
        case dualsense::Link::Cable: s_mod->info("Triggers: DualSense found, by cable."); break;
        case dualsense::Link::Wireless: s_mod->info("Triggers: DualSense found, by Bluetooth."); break;
        case dualsense::Link::Refused: s_mod->info("Triggers: Windows would not open the DualSense for the mod."); break;
        case dualsense::Link::None: s_mod->info("Triggers: no DualSense in use any more."); break;
    }
}
}  // namespace

void load(openrac::Mod& mod, const Config& config) {
    s_mod = &mod;
    s_cfg = config;
    if (connect::first()) {
        s_weapon = -1;
        s_shoot = k_normal;
        s_through = false;
        s_not_ours = 0;
        mod.on_pad(on_report);
    }
}

void after_pad_poll(bool strafe_works) {
    if (s_mod == nullptr) {
        return;
    }
    const bool on = s_cfg.strength > 0;
    trigger_tuning::poll(on ? s_weapon : trigger_tuning::kSwitchedOff);
    tell_link();
    s_shoot = k_normal;
    if (!on) {
        return;
    }
    Block feels[2] = {k_normal, k_normal};  // by Side
    if (tags::has(tags::Tag::Playing) && !tags::has(tags::Tag::InQuickSelect) && on_controller()) {
        Side side;
        if (strafe_works && side_of(s_cfg.buttons.strafe, side)) {
            feels[static_cast<int>(side)] = feel_at(Moment::Strafe, 0, Feel::Normal);  // (the Trigger Maker's alone)
        }
        const Block weapon = weapon_feel();  // (asked always: it remembers the weapon)
        if (s_cfg.shoot && fire_works_his_item() && side_of(s_cfg.buttons.shoot, side)) {
            feels[static_cast<int>(side)] = weapon;
            s_shoot = weapon;
        }
    }
    dualsense::want(feels[static_cast<int>(Side::Left)], feels[static_cast<int>(Side::Right)]);
}

void unload() { dualsense::stop(); }

}  // namespace omni_controls::rac1::triggers
