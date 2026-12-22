// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the mouse turns the passive camera (settings `mouse_camera_speed` and
// `aim_mouse_sensitivity`, "Mouse camera speed" and "Mouse aim speed": 1.2.527; one setting and an invert
// switch 1.2.304-1.2.526). OpenRAC's own mouse turns the game's Active Camera (Vanilla), which the
// passive camera replaces with the mod's view, so in that camera the mod turns its own view by
// the mouse's motion: added straight to the aim, no easing, as a mouse look does. The right stick
// still turns it as before; both add up. Since 1.2.540 it follows OpenRAC's own mouse settings (its
// keyboard and mouse controls' Horizontal and Vertical sensitivity and Invert vertical, read through the
// SDK's list of loaded mods about once a second), so the player sets the mouse in one place; the two
// settings are shares of that. Not found (an OpenRAC without the list): sensitivity 1, not inverted.
#ifndef OMNI_RAC1_MOUSE_AIM_H
#define OMNI_RAC1_MOUSE_AIM_H

#include "openrac/mod.hpp"

namespace omni_controls::rac1::mouse_aim {

// Each speed in percent of OpenRAC's own mouse camera at the player's sensitivity (at 1.0: about 9 degrees
// for 100 pixels), 0 = the mouse doesn't turn it: `camera_speed` while not aiming, `aim_speed` while aiming (tag Aiming). Returns
// whether it can run (either above 0 and the port gives mods the mouse).
bool load(openrac::Mod& mod, int camera_speed, int aim_speed);

// This tick's turn from the mouse, in radians: `yaw` grows to the left (as the aim's yaw does),
// `pitch` up. 0, 0 while the cursor isn't captured (menus, another window) or OpenRAC's overlay is
// open. The same answer every time in one tick, so the aim worked out ahead for the guns and the
// camera's own step agree.
void turn(float& yaw, float& pitch);

}  // namespace omni_controls::rac1::mouse_aim

#endif  // OMNI_RAC1_MOUSE_AIM_H
