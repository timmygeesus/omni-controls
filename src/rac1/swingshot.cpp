// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Swingshot's targets and the crosshair (swingshot.h): the game's own first-person search, with the
// crosshair's view as its camera.
#include "rac1/swingshot.h"

#include "rac1/data/memory.h"
#include "rac1/data/weapons.h"
#include "rac1/game_access.h"
#include "rac1/lock_cam.h"
#include "rac1/move/angles.h"

#include <cmath>

namespace omni_controls::rac1::swingshot {

using openrac::gaddr;

namespace {

using game::peek;
using game::peek3;
using game::valid;

constexpr float kSightUp = 0.5f;  // the clear-line test starts this far over his place (L00 0x222AEC)

// Whether he stands inside the level's box `index` (the box test, L00 0x2609D8).
bool inside_box(int index, const float hero[3]) {
    const std::uint32_t boxes = game::disc().cuboids;
    if (index < 0 || boxes == 0) {
        return false;  // no box, or not known on this disc
    }
    const gaddr table = peek<std::uint32_t>(game::level_at(boxes));
    if (!valid(table)) {
        return false;
    }
    const gaddr box = table + G1_CUBOID_SIZE * static_cast<std::uint32_t>(index);
    float place[3], d[3], row[3][3];
    peek3(box + G1_CUBOID_PLACE, place);
    for (unsigned r = 0; r < 3; ++r) {
        peek3(box + G1_CUBOID_ROWS + 16 * r, row[r]);
        d[r] = hero[r] - place[r];
    }
    for (int k = 0; k < 3; ++k) {
        const float v = row[0][k] * d[0] + row[1][k] * d[1] + row[2][k] * d[2];
        if (!(v >= -1.0f && v <= 1.0f)) {
            return false;
        }
    }
    return true;
}

// Whether the search takes it, and its score, as the scorer (L00 0x20DD48) gives it in first person, the
// crosshair's view as the camera. The angle gaps are the game's (0x2001A0: 0..pi), omni_angle_gap.
bool score(gaddr o, const G1SwingTarget& t, const float hero[3], const float eye[3], float yaw, float pitch,
           float& out) {
    if ((peek<std::uint16_t>(o + OMNI_MOBY_FLAGS) & G1_MOBY_FLAG_NO_SWING) != 0) {
        return false;
    }
    const gaddr vars = peek<std::uint32_t>(o + OMNI_MOBY_DATA);
    if (!valid(vars) || (peek<std::uint32_t>(vars) != 0) != t.on_when_set) {
        return false;  // off
    }
    float place[3];
    peek3(o + OMNI_MOBY_POS, place);
    if (t.below_most > 0.0f && hero[2] - place[2] > t.below_most) {
        return false;
    }
    const float own = peek<float>(vars + G1_SWING_TARGET_REACH);
    const float reach = own != 0.0f ? own : t.reach;
    const float dx = place[0] - hero[0], dy = place[1] - hero[1], dz = place[2] - hero[2];
    const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (dist > reach) {
        return false;
    }
    // Seen from the camera: its yaw and pitch against the camera's, each within the cone.
    const float ex = place[0] - eye[0], ey = place[1] - eye[1], ez = place[2] - eye[2];
    const float yaw_gap = omni_angle_gap(std::atan2(ey, ex), yaw);
    const float pitch_gap = omni_angle_gap(std::atan2(ez, std::sqrt(ex * ex + ey * ey)), pitch);
    if (std::fmax(yaw_gap, pitch_gap) > G1_SWINGSHOT_CONE) {
        return false;
    }
    if (t.nearest_across > 0.0f && dx * dx + dy * dy < t.nearest_across * t.nearest_across) {
        return false;
    }
    out = dist + (yaw_gap + pitch_gap) * dist;
    if (peek<std::uint8_t>(o + G1_SWING_TARGET_RANK) == 0) {
        out += G1_SWINGSHOT_RANK_PENALTY;
    }
    return !inside_box(peek<std::int32_t>(vars + G1_SWING_TARGET_BOX), hero);
}

// Whether the level stands on the line from his place (raised) to it (the line test L00 0x1EFFF0).
bool blocked(const float hero[3], gaddr o) {
    const float from[3] = {hero[0], hero[1], hero[2] + kSightUp};
    float place[3];
    peek3(o + OMNI_MOBY_POS, place);
    openrac_line_hit hit{};
    return game::mod().collision_line(from, place, hit, OPENRAC_LINE_LEVEL) && hit.hit;
}

// The level's mobys as the searches walk them: the update list where this disc's is known, else the live list.
template <class Each>
void walk(Each each) {
    const auto all = [&](gaddr o) {
        each(o);
        return true;
    };
    if (!game::each_updated_moby(all)) {
        game::each_live_moby(all);
    }
}

}  // namespace

gaddr crosshair_target() {
    openrac_camera view{};
    if (!lock_cam::crosshair_view(view)) {
        return 0;
    }
    const float* f = view.forward;
    if (!(f[0] * f[0] + f[1] * f[1] + f[2] * f[2] > 1e-8f)) {
        return 0;
    }
    const float yaw = std::atan2(f[1], f[0]);
    const float pitch = std::atan2(f[2], std::sqrt(f[0] * f[0] + f[1] * f[1]));
    float hero[3];
    peek3(game::hero_at(OMNI_HERO_POS), hero);
    // Each kind's own search, in the order the marker asks them: the first kind with a pick wins.
    for (const G1SwingTarget& t : k_g1_swing_targets) {
        gaddr best = 0;
        float best_score = G1_SWINGSHOT_NO_SCORE;
        walk([&](gaddr o) {
            if (peek<std::int16_t>(o + OMNI_MOBY_OCLASS) != t.oclass) {
                return;
            }
            float s = 0.0f;
            if (score(o, t, hero, view.eye, yaw, pitch, s) && s < best_score) {
                best_score = s;
                best = o;
            }
        });
        if (best != 0 && !(t.clear_line && blocked(hero, best))) {
            return best;
        }
    }
    return 0;
}

}  // namespace omni_controls::rac1::swingshot
