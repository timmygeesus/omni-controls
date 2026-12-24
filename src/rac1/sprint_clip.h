// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Sprint animation (the Clip of docs-archive/ANIMATION-FRAMEWORK.md): a whole run of its own, made from the
// vanilla run (sequence 4). The game has no number for it, so the mod lays it over the run at the same point of the
// step: his legs, the ground and the footstep sounds stay together, and at its full share he shows the animation itself.
//
// The mod's own (data/sprint_clip_data.h) holds only what differs from the run. An animation named "Sprint" that another
// mod offers whole (the service my-animations/player) is used in its place, so it can be changed without a new build.
#ifndef OMNI_RAC1_SPRINT_CLIP_H
#define OMNI_RAC1_SPRINT_CLIP_H

#include <vector>

#include "openrac/mod.hpp"
#include "rac1/skeleton.h"
#include "rac1/throw_pose.h"

namespace omni_controls::rac1::sprint_clip {

// What takes a joint from the run's pose to the Sprint's: a turn after its own, and a move (packed units).
struct Change {
    throw_pose::Quat turn;
    throw_pose::Vec3 move;
};

// Where he is in the run: between its key `key` and the next, of `count`; the two keys' addresses.
struct RunPlace {
    int key = 0;
    float between = 0.0f;
    int count = 0;
    openrac::gaddr a = 0, b = 0;
};

// Looks for an offered Sprint once every mod has loaded. Only at the start.
void load(openrac::Mod& mod);

// Each joint's change at that place of the run, into `out` (one for each of his `joints`; `common` his rest places).
// False when the animation isn't for this skeleton.
bool sample(const RunPlace& run, openrac::gaddr common, int joints, std::vector<Change>& out);

// Which Sprint it is, for the log.
const char* source();

}  // namespace omni_controls::rac1::sprint_clip

#endif  // OMNI_RAC1_SPRINT_CLIP_H
