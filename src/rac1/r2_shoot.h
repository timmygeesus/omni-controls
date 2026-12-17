// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "R2 shoots" (r2_shoot), its own feature (1.2.163). The shoot action's button
// (bindings.h, R2) is shown to the game as its fire button (Circle).
#ifndef OMNI_RAC1_R2_SHOOT_H
#define OMNI_RAC1_R2_SHOOT_H

#include <cstdint>

namespace omni_controls::rac1::r2_shoot {

// At load: on or off (the setting, read in game.cpp's read_options), and the shoot action's button.
void load(bool on, std::uint32_t shoot_button);

// Right after the game reads the first pad (the pad hook): on foot, on the Swingshot's line or on a
// rail, the shoot button becomes the fire button in every copy the hero code reads.
void after_pad_poll();

}  // namespace omni_controls::rac1::r2_shoot

#endif  // OMNI_RAC1_R2_SHOOT_H
