// SPDX-License-Identifier: GPL-3.0-or-later
//
// The mod's own projectile (projectile.h).
#include "rac1/projectile.h"

namespace omni_controls::rac1::projectile {

namespace {

constexpr int kSkipsMax = 4;         // objects passed over in one tick's line, at most
constexpr float kPastSkipped = 0.05f;  // how far past a skipped object's hit the line goes on from

}  // namespace

End fly(openrac::Mod& mod, Shot& s, float frame_scale, int ignore, Skip skip, const float from[3]) {
    s.age += frame_scale;
    float start[3] = {s.point[0], s.point[1], s.point[2]};
    const float end[3] = {s.point[0] + s.velocity[0], s.point[1] + s.velocity[1], s.point[2] + s.velocity[2]};
    const float step = std::sqrt(s.velocity[0] * s.velocity[0] + s.velocity[1] * s.velocity[1] + s.velocity[2] * s.velocity[2]);
    End how = FLYING;
    for (int i = 0; i <= kSkipsMax && step > 0.0f; ++i) {
        openrac_line_hit hit{};
        if (!mod.collision_line(start, end, hit, OPENRAC_LINE_LEVEL | OPENRAC_LINE_MOBYS, ignore) || !hit.hit) {
            break;
        }
        if (hit.moby >= 0 && skip != nullptr && skip(hit.moby)) {
            for (int k = 0; k < 3; ++k) {
                start[k] = hit.point[k] + s.velocity[k] * (kPastSkipped / step);
            }
            continue;
        }
        for (int k = 0; k < 3; ++k) {
            s.point[k] = hit.point[k];
            s.normal[k] = hit.normal[k];
        }
        s.hit_slot = hit.moby;
        return hit.moby >= 0 ? HIT_MOBY : HIT_LEVEL;
    }
    for (int k = 0; k < 3; ++k) {
        s.point[k] = end[k];
    }
    if (s.gravity > 0.0f) {
        s.velocity[2] -= s.gravity * frame_scale * frame_scale;
    }
    if (s.life > 0.0f && s.age >= s.life) {
        how = LIFE_OVER;
    } else if (s.reach > 0.0f && from != nullptr) {
        const float d[3] = {s.point[0] - from[0], s.point[1] - from[1], s.point[2] - from[2]};
        if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > s.reach * s.reach) {
            how = OUT_OF_REACH;
        }
    }
    return how;
}

}  // namespace omni_controls::rac1::projectile
