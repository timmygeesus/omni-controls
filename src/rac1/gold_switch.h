// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "Gold weapon switch (Comma)" (gold_weapon_switch), a testing feature (1.2.164; every
// weapon since 1.2.165), its own file so it can be removed whole. The , key turns the weapon in his hand
// gold or back, if it has a gold version (G1_MARK_HAS_GOLD, data/weapons.h): the game's own gold flag for
// it (weapon_gold + its item id, data/addresses.h), so everything the game decides by gold changes with
// it. The flag stays as set (the game keeps it, saves included).
#ifndef OMNI_RAC1_GOLD_SWITCH_H
#define OMNI_RAC1_GOLD_SWITCH_H

#include <string>

#include "openrac/mod.hpp"
#include "rac1/data/addresses.h"

namespace omni_controls::rac1::gold_switch {

// Takes a callback once a tick, during load. False when this disc's gold flags aren't known or this
// OpenRAC has no keyboard for mods; `why` says which.
// `on`: the setting; called again when it changes while playing (connect.h). Returns whether it is on.
bool load(openrac::Mod& mod, bool on, const omni_disc& disc, std::string& why);

}  // namespace omni_controls::rac1::gold_switch

#endif  // OMNI_RAC1_GOLD_SWITCH_H
