// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the triggers' feels from the Trigger Maker, live (owner, 2026-12-31; 1.2.734). The program (developer/ in
// the working folder; never in the public upload) shapes feels on the pad and gives them to weapons; while it runs, the
// game uses its feels in place of the mod's own, and the mod's own come back when it closes. Opt-in with the developer
// program's link (developer_link.h): game.cpp calls load only then.
//
// Its file, trigger-feels.txt in the mod's data folder, one line a moment: "shoot 15 2528000700000000000000": the moment
// (shoot, empty, strafe), the weapon's item id (0 for strafe; -1: every weapon with no line of its own), and the pad's
// block of 11 bytes at full strength (trigger_feel.h). The mod answers in trigger-status.txt, so the program can say that the
// game uses them, and which weapon is in hand: "holding = 15" (-1: none yet; -2: the player's DualSense switch is off).
#ifndef OMNI_RAC1_TRIGGER_TUNING_H
#define OMNI_RAC1_TRIGGER_TUNING_H

#include "openrac/mod.hpp"
#include "rac1/trigger_feel.h"

namespace omni_controls::rac1::trigger_tuning {

enum class Moment { Shoot, Empty, Strafe };

void load(openrac::Mod& mod);

constexpr int kSwitchedOff = -2;

// Every pad poll: reads the program's file when due. `holding`: the weapon Shoot would use now, -1 none; kSwitchedOff.
void poll(int holding);

// The program's feel for a moment; null: the mod's own.
const trigger_feel::Block* find(Moment moment, int item);

}  // namespace omni_controls::rac1::trigger_tuning

#endif  // OMNI_RAC1_TRIGGER_TUNING_H
