// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: Activate, the keyboard's one key for what is in front of him (bindings.txt's `activate`, 1.2.638):
// his ship, a vendor, someone to talk to, a teleporter, a taxi, a hint to close. The game answers every such prompt with
// its Quick Select button, so the key presses that while a prompt is up and nothing otherwise: it never opens the Quick
// Select ring. In the Gadgetron vendor's screen it leaves, as that button does there (1.2.641). Gadgets used at a pad
// (the Trespasser, the Hydrodisplacer) are not Activate: they stay on Fire, as in vanilla (owner, 1.2.641; Fire there
// 1.2.638-1.2.640).
#ifndef OMNI_RAC1_ACTIVATE_H
#define OMNI_RAC1_ACTIVATE_H

#include <cstdint>

namespace omni_controls::rac1::activate {

// The game's button (G1_BUTTON_*) the Activate key presses, 0 for none. Asked once a pad report with a level loaded,
// `held`: the key is down. What it does is settled when it goes down and kept until it is let go, so holding it
// while he walks up to his ship doesn't take him aboard. Asked in the game's menus too (`in_play` false), where it
// presses nothing but in the vendor's screen; a key that went down there does nothing back in play until it is pressed again.
std::uint32_t button(bool held, bool in_play);

// The key that opened a menu is still down in it. OpenRAC gives the same key a button of the menu's (E is Circle there,
// which plays a planet's film in his ship), and the game would take that for a new press.
bool held_from_play();

}  // namespace omni_controls::rac1::activate

#endif  // OMNI_RAC1_ACTIVATE_H
