// SPDX-License-Identifier: GPL-3.0-or-later
//
// Lobbed shots: the one rule for where a weapon's falling shot lands and how it is launched, used by
// the Modified Suck Cannon (suck_cannon.cpp), for any weapon whose shots are lobbed (1.2.201's Bomb Glove arc:
// removed-features/bomb_glove_arc/). A shot keeps
// the speed it is fired at, falls by one gravity, and is tilted (projectile::lob_at, the flatter way) to
// land where land_point says:
// - the crosshair's enemy, if it has one (where weapons aim on it);
// - else, in the passive camera or first person, where the laser from the middle of the screen meets
//   something (lock_cam::crosshair_aim_point) within the weapon's reach;
// - else the way Ratchet faces (hero +0x670, as the weapons fire): the first thing on that line within
//   the reach, or its end.
// Too far for its speed: 45 degrees, its longest throw, landing short. Also the Debug arc line
// (arc_lines, the Slash key shows and hides it): the arc a shot fired now would fly, with its shadow.
#ifndef UYA_MOVEMENT_LOB_H
#define UYA_MOVEMENT_LOB_H

#include "openrac/mod.hpp"
#include "rac1/debug_view.h"
#include "rac1/projectile.h"

namespace omni_controls::rac1::lob {

// Which point a shot was launched at.
enum class Lob { kStraight, kEnemy, kPoint, kAhead, kTooFar };

// For the trace: ", arcs onto ..." (kStraight: no point known).
const char* name(Lob lob);

// Where a shot from `from` lands: the target enemy given (`height` over its place), else by the rule
// above within `reach`. The line ahead passes over `ignore` and what `skip` names. kStraight: nowhere
// known (out unset).
Lob land_point(const float from[3], openrac::gaddr target, float height, float reach, int ignore, projectile::Skip skip,
               float (&out)[3]);

// Aims a shot (velocity v, from `from`, falling `gravity` a tick a tick, frame scale included) to land
// where land_point says, keeping its speed; returns which point and the point (aim). kStraight: none
// known, v left as it was. kTooFar: aimed at 45 degrees, it lands short.
Lob launch(float v[3], const float from[3], openrac::gaddr target, float height, float reach, float gravity, int ignore,
           projectile::Skip skip, float (&aim)[3]);

// The Debug arc line: the arc a shot would fly, worked out by the weapon's own update (work_out, while
// the aim is this tick's) and drawn after the level's tick (lines: only the tick it was worked out).
class ArcPreview {
public:
    // A point a tick from `from` along v (falling `gravity`), as projectile::fly moves a shot, until it
    // is over `aim` (or, kTooFar, below the aim's height going down); and its shadow on the ground.
    void work_out(const float from[3], const float v_in[3], float gravity, const float aim[3], Lob lob);
    // Nothing to draw this tick (no weapon, no point).
    void clear();
    // White at half opacity, its shadow dark, thin drop lines between; up to max into out; how many.
    int lines(debug_view::Line* out, int max);

private:
    static constexpr int kPointsMax = 128;
    float points_[kPointsMax][3] = {};
    float shadow_[kPointsMax][3] = {};
    bool shadow_found_[kPointsMax] = {};
    int count_ = 0;
    bool fresh_ = false;
};

// The Debug arc line's Slash key (hides and shows every weapon's arc line): taken once at load.
void load_arc_key(openrac::Mod& mod);
bool arc_shown();

}  // namespace omni_controls::rac1::lob

#endif  // UYA_MOVEMENT_LOB_H
