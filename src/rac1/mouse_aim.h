// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the mouse turns the passive camera (settings `aim_mouse_sensitivity`,
// `aim_mouse_invert`, 1.2.304). OpenRAC's own mouse turns the game's Active Camera (Vanilla), which the
// passive camera replaces with the mod's view, so in that camera the mod turns its own view by
// the mouse's motion: added straight to the aim, no easing, as a mouse look does. The right stick
// still turns it as before; both add up.
#ifndef OMNI_RAC1_MOUSE_AIM_H
#define OMNI_RAC1_MOUSE_AIM_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1::mouse_aim {

// `sensitivity` in percent (100 = OpenRAC's own mouse camera at 1.0: about 9 degrees for 100
// pixels), 0 = no mouse; `invert` turns the up and down round. Returns whether it can run (the port
// gives mods the mouse).
bool load(openrac::Mod& mod, int sensitivity, bool invert);

// This tick's turn from the mouse, in radians: `yaw` grows to the left (as the aim's yaw does),
// `pitch` up. 0, 0 while the cursor isn't captured (menus, another window) or OpenRAC's overlay is
// open. The same answer every time in one tick, so the aim worked out ahead for the guns and the
// camera's own step agree.
void turn(float& yaw, float& pitch);

}  // namespace omni_controls::rac1::mouse_aim

#endif  // OMNI_RAC1_MOUSE_AIM_H
