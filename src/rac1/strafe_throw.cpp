// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the Strafe throw (strafe_throw.h).
#include "rac1/strafe_throw.h"

#include "rac1/lock_cam.h"

namespace omni_controls::rac1::strafe_throw {

namespace {
bool s_on = false;
modes::OnWhen s_aiming = modes::OnWhen::StrafeHeld;
int s_now = 0;
int s_thrown_tick = -1;  // the tick it last threw
}  // namespace

void set(bool on, modes::OnWhen aiming) {
    s_on = on;
    s_aiming = aiming;
}

void load(bool on, modes::OnWhen aiming) {
    s_on = on;
    s_aiming = aiming;
    s_now = 0;
    s_thrown_tick = -1;
}

bool on() {
    return s_on;
}

void new_tick(int now) {
    s_now = now;
}

bool asked(const wrench_throw::Presses& p) {
    return s_on && modes::asked_since(s_aiming, p.strafe_held, p.strafe_down, p.square_down + wrench_throw::kButtonLate);
}

bool owns_square(bool strafe_held) {
    return s_on && modes::asked(s_aiming, strafe_held);
}

void thrown() {
    s_thrown_tick = s_now;
}

bool this_tick() {
    return s_thrown_tick == s_now;
}

void aim() {
    lock_cam::throw_aim_begin();
}

}  // namespace omni_controls::rac1::strafe_throw
