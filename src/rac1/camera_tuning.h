// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: live camera tuning (Debug "Live camera tuning (camera.txt)", 1.2.362). For trying numbers
// while playing: at load the mod writes camera.txt in its folder (beside bindings.txt) with the numbers in
// use, then reads it again about twice a second whenever it changes, so a number changed in the file takes
// effect within a second, with no restart. Only numbers registered with add() are in it. The launcher's
// settings and the built-in numbers win again at the next start (the file is written afresh then).
#ifndef OMNI_RAC1_CAMERA_TUNING_H
#define OMNI_RAC1_CAMERA_TUNING_H

#include <string>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::camera_tuning {

// One number of the file: its name there, where it lives, how the file shows it (file value x `scale` =
// the value: e.g. pi/180 for degrees, 0.01 for a percent), the line's note.
void add(const char* name, float* value, float scale, const char* note);

// Writes the file with the numbers now. False (with `why`) when it can't.
bool load(openrac::Mod& mod, std::string& why);

// Each frame (the passive camera's frame callback): reads the file again when it changed, checked
// about twice a second.
void watch();

}  // namespace omni_controls::rac1::camera_tuning

#endif  // OMNI_RAC1_CAMERA_TUNING_H
