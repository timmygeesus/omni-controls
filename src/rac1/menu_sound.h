// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the game's menu sounds, played in play (the cursor's beep, a choice's...: G1_MENU_SOUND_*).
//
// The menus play them on their own sound mobys (class 1138), which the pause menu makes when it opens and deletes
// when it closes, so in play there is none; the class itself is loaded with the level. The game's sound call
// (Moby_PlaySound, addresses.h play_sound) plays an entry of a moby's class sound table; so for one call the hero's
// class is shown class 1138's table and count (found through the level's class tables, addresses.h class_slots /
// class_headers), then given its own back, and the sound plays with the flags the menus use. (1.2.465-1.2.466 used
// the startup program's table 0x1862E0, not there in a level: refused, silent; 1.2.467 asked for a name the port
// has not: off.)
#ifndef OMNI_RAC1_MENU_SOUND_H
#define OMNI_RAC1_MENU_SOUND_H

#include <cstdint>
#include <string>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::menu_sound {

// Finds the sound call and this disc's class tables; false (and why) when one is missing. With trace, each sound goes
// to the log: the slot it was booked in, and what became of the one before (state 7 booked, 1 or 2 playing).
bool load(openrac::Mod& mod, bool trace, std::string& why);

// Plays menu sound `which` (G1_MENU_SOUND_*) now, if the hero is there; nothing when not loaded.
void play(int which);

// (In the menus themselves the menu sounds are Omni Menus' since 1.2.501.)

}  // namespace omni_controls::rac1::menu_sound

#endif
