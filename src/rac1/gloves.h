// SPDX-License-Identifier: GPL-3.0-or-later
//
// The throwing gloves' shared rules (owner 1.2.229): the Bomb, Mine and Decoy Gloves and the Glove of Doom. Each
// glove's own update (hooked here) is the game's; around it, by the glove's line in the weapon table:
//   - "Gloves throw instantly" (gloves_throw_at_once; G1_MARK_GLOVE_RELEASE): the glove lets go on the throw's first
//     tick, standing or moving, as the wrench throw does. The glove waits for an exact tick of his state timer
//     (standing) or of the item animation's ticks (moving) (G1_GLOVE_*_RELEASE); before its update that timer is
//     shown at its release tick, put back after unless changed. Once it has let go, the real release tick is shown
//     one later, so one throw lets go once. The animations are the game's.
//   - "Gloves aim with the passive camera" (gloves_aim_camera; G1_MARK_AIMS_WITH_LOOK): in the passive camera the
//     glove's update sees a look button held (L1 in OMNI_PAD_HELD, put back after unless it wrote it), so it takes
//     its own aimed throw, which follows the game camera, at its own vanilla distance (1.2.202's rule, now for every
//     glove that has an aimed throw). The Modified Bomb Glove needs it, so it is on for the Bomb Glove with that. The
//     Mine, Doom and Decoy gloves' landing point is then the mod's (owner 1.2.235): the screen's middle within each
//     one's vanilla reach, thrown with its own vanilla shape (k_g1_glove_throws), so the marker follows steadily.
//   - "Gloves: no lock-on in the Active Camera (Vanilla)" (gloves_no_classic_lock; G1_MARK_PICKS_ENEMY): outside the
//     passive camera a glove's own enemy pick for its unaimed throw is undone (only the Bomb Glove has one), so it
//     throws straight ahead (owner 1.2.231; room kept for a better lock-on there later).
//   - The Modified Bomb Glove's aim (bomb_glove::before_glove / after_glove).
#ifndef OMNI_RAC1_GLOVES_H
#define OMNI_RAC1_GLOVES_H

#include <cstdint>
#include <string>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::gloves {

struct Settings {
    bool at_once = false;     // gloves_throw_at_once
    bool passive_camera = false;  // gloves_aim_camera
    bool no_classic_lock = false;  // gloves_no_classic_lock
    bool modified_bomb = false;  // the Modified Bomb Glove is loaded (bomb_glove::load)
};

// Takes the gloves' update hooks the settings need. False when none runs; `why` says why.
bool load(openrac::Mod& mod, const Settings& settings, bool trace, std::string& why);

}  // namespace omni_controls::rac1::gloves

#endif  // OMNI_RAC1_GLOVES_H