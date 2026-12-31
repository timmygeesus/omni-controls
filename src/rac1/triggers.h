// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: what a DualSense's triggers feel like while playing (owner, 2026-12-31; 1.2.730). The feels
// themselves: trigger_feel.h. The pad: dualsense.h. Which feel each weapon has: data/weapons.h k_g1_trigger_feels.
//
// The rule, asked once a pad poll: the trigger Shoot is on feels like the weapon in his hand (with the wrench in hand,
// the weapon Fire takes out again), stiff with nothing to fire; the trigger Strafe is on is normal.
// Wherever those actions do nothing (a menu, a scene, a vehicle, the Quick Select, the keyboard in use) a trigger is
// normal, and it is again as soon as nobody asks (dualsense.h). Switched off, nothing is asked: the pad is never opened, or let
// go within moments.
//
// "Shoot fires at the click": with Click the shot leaves as the trigger gives way, not at OpenRAC's own press
// point long before it. Only for a press made on the DualSense itself, and only while the pad says where its trigger is.
#ifndef OMNI_RAC1_TRIGGERS_H
#define OMNI_RAC1_TRIGGERS_H

#include "openrac/mod.hpp"
#include "rac1/bindings.h"

namespace omni_controls::rac1::triggers {

struct Config {
    int strength = 0;     // "Trigger strength (%)" (trigger_strength); 0: off, as with "DualSense (experimental)" off
    bool shoot = false;   // "Trigger feel: Shoot" (trigger_shoot), while the Shoot action is on
    bool empty = false;   // "Trigger feel: out of ammo" (trigger_empty)
    bool at_click = false;  // "Shoot fires at the click" (trigger_fires_at_click)
    bool trace = false;
    Bindings buttons;
};

// At each settings pass. Its pad callback is taken at the start, after the ones that press buttons for keys (they are
// left alone) and before the ones that read Shoot from the report.
void load(openrac::Mod& mod, const Config& config);

// Right after the game reads the first pad: the feels the triggers should have now. `strafe_works`: Strafe does something
// where he is.
void after_pad_poll(bool strafe_works);

// The program is ending.
void unload();

}  // namespace omni_controls::rac1::triggers

#endif  // OMNI_RAC1_TRIGGERS_H
