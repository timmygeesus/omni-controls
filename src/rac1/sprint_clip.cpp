// SPDX-License-Identifier: GPL-3.0-or-later
//
// The Sprint animation at a point of his run (sprint_clip.h).
#include "rac1/sprint_clip.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>

#include "rac1/data/sprint_clip_data.h"

namespace omni_controls::rac1::sprint_clip {

namespace {

using throw_pose::Quat;
using throw_pose::Vec3;

// ---- An animation another mod offers (its service's table, as its provider declares it) ----

struct OfferedClip {
    std::uint32_t size;
    std::int32_t joints, keys, loop;
    const float* speeds;
    const float* poses;  // 7 a joint, `joints` a key: the turn (the game's form), then the place (packed units)
};

struct Player {
    std::uint32_t size;
    int (*play)(openrac_mod* caller, const char* name, int blend_ticks);
    void (*stop)(openrac_mod* caller, int blend_ticks);
    int (*playing)(openrac_mod* caller);
    const OfferedClip* (*clip)(const char* name);  // since version 2
};

constexpr int kNumbers = 7;
const OfferedClip* s_offered = nullptr;

Quat offered_turn(int key, int joint) {
    const float* p = s_offered->poses + (key * s_offered->joints + joint) * kNumbers;
    return Quat{p[0], p[1], p[2], p[3]};
}

Vec3 offered_place(int key, int joint) {
    const float* p = s_offered->poses + (key * s_offered->joints + joint) * kNumbers + 4;
    return Vec3{p[0], p[1], p[2]};
}

// The same point of an animation of `keys` keys: a loop's last key goes on to its first; one that isn't a loop is gone
// through from its first key to its last each cycle.
throw_pose::CycleSample same_point(const RunPlace& run, int keys, bool loop) {
    if (loop || keys < 2) {
        return throw_pose::match_cycle(run.key, run.between, run.count, keys);
    }
    throw_pose::CycleSample s = throw_pose::match_cycle(run.key, run.between, run.count, keys - 1);
    s.next = s.key + 1;
    return s;
}

// The mod's own: the changes as they are kept.
void sample_own(const RunPlace& run, std::vector<Change>& out) {
    const throw_pose::CycleSample s = same_point(run, kKeys, true);
    const auto turn = [](const Row& r) {
        return Quat{r.turn[0] / 32767.0f, r.turn[1] / 32767.0f, r.turn[2] / 32767.0f, r.turn[3] / 32767.0f};
    };
    const auto move = [](const Row& r) { return Vec3{r.place[0] / 8.0f, r.place[1] / 8.0f, r.place[2] / 8.0f}; };
    for (const JointRows& j : kJoints) {
        if (j.joint < static_cast<int>(out.size())) {
            const Row &a = j.keys[s.key], &b = j.keys[s.next];
            out[static_cast<std::size_t>(j.joint)] = {throw_pose::nlerp(turn(a), turn(b), s.blend),
                                                      throw_pose::lerp(move(a), move(b), s.blend)};
        }
    }
}

// An offered one is whole: the change is from the run's own pose there to its pose.
void sample_offered(const RunPlace& run, openrac::gaddr common, std::vector<Change>& out) {
    const throw_pose::CycleSample s = same_point(run, s_offered->keys, s_offered->loop != 0);
    for (int j = 0; j < static_cast<int>(out.size()); ++j) {
        const Vec3 rest = skeleton::rest_trans(common, j);
        const Quat q = throw_pose::nlerp(skeleton::key_quat(run.a, j), skeleton::key_quat(run.b, j), run.between);
        const Vec3 t = throw_pose::lerp(skeleton::key_trans(run.a, j, rest), skeleton::key_trans(run.b, j, rest), run.between);
        const Quat its_q = throw_pose::nlerp(offered_turn(s.key, j), offered_turn(s.next, j), s.blend);
        const Vec3 its_t = throw_pose::lerp(offered_place(s.key, j), offered_place(s.next, j), s.blend);
        out[static_cast<std::size_t>(j)] = {throw_pose::delta(q, its_q), Vec3{its_t.x - t.x, its_t.y - t.y, its_t.z - t.z}};
    }
}

}  // namespace

void load(openrac::Mod& mod) {
    s_offered = nullptr;
    if (!mod.has_services()) {
        return;  // an older OpenRAC: the mod's own
    }
    openrac::Mod* m = &mod;
    mod.on_mods_loaded([m] {
        const Player* player = m->service<Player>("my-animations/player", 2);
        if (player == nullptr || player->size < sizeof(Player) || player->clip == nullptr) {
            return;
        }
        const OfferedClip* clip = player->clip("Sprint");
        if (clip != nullptr && clip->size >= sizeof(OfferedClip) && clip->joints > 0 && clip->keys > 1 && clip->poses != nullptr) {
            s_offered = clip;
            m->info("Ready sprint: plays the Sprint animation another mod offers (" + std::to_string(clip->keys) + " keys)");
        }
    });
}

bool sample(const RunPlace& run, openrac::gaddr common, int joints, std::vector<Change>& out) {
    out.assign(static_cast<std::size_t>(std::max(joints, 0)), Change{});
    if (run.count < 2 || run.key < 0 || run.key >= run.count) {
        return false;
    }
    if (s_offered != nullptr && s_offered->joints == joints) {
        if (!skeleton::key_ok(run.a, joints) || !skeleton::key_ok(run.b, joints)) {
            return false;
        }
        sample_offered(run, common, out);
        return true;
    }
    sample_own(run, out);
    return true;
}

const char* source() {
    return s_offered != nullptr ? "another mod's" : "the mod's own";
}

}  // namespace omni_controls::rac1::sprint_clip
