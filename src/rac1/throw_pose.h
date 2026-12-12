// SPDX-License-Identifier: GPL-3.0-or-later
//
// The decisions of the throw's upper-body swing, apart from game memory (mod.cpp reads the game
// and applies them): which joints are the upper body, how the swing's time moves on, how much it
// shows (fading in and out), and blending two joint turns. Quaternions are in the game's own form
// (x, y, z negated from glTF's), as its keys store them and moby_set_joint_poses takes them.
#pragma once

#include <cmath>
#include <cstddef>
#include <vector>

namespace throw_pose {

struct Quat {
    float x = 0.0f, y = 0.0f, z = 0.0f, w = 1.0f;
};

struct Vec3 {
    float x = 0.0f, y = 0.0f, z = 0.0f;
};

// The normalised blend from `a` to `b` by `t` (0 to 1), the shorter way round, as the game blends
// two keys. `a` comes back when the result has no length.
inline Quat nlerp(const Quat& a, const Quat& b, float t) {
    const float d = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w;
    const float s = d < 0.0f ? -t : t;
    const float u = 1.0f - t;
    Quat q{a.x * u + b.x * s, a.y * u + b.y * s, a.z * u + b.z * s, a.w * u + b.w * s};
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!(l > 1e-6f)) {
        return a;
    }
    return Quat{q.x / l, q.y / l, q.z / l, q.w / l};
}

// The Hamilton product a * b, as the port composes a joint modifier with the pose (pose * turn).
inline Quat mul(const Quat& a, const Quat& b) {
    return Quat{a.w * b.x + b.w * a.x + (a.y * b.z - a.z * b.y),
                a.w * b.y + b.w * a.y + (a.z * b.x - a.x * b.z),
                a.w * b.z + b.w * a.z + (a.x * b.y - a.y * b.x),
                a.w * b.w - (a.x * b.x + a.y * b.y + a.z * b.z)};
}

// The turn that takes the unit quaternion `from` to `to` when composed after it: from * d = to.
inline Quat delta(const Quat& from, const Quat& to) {
    return mul(Quat{-from.x, -from.y, -from.z, from.w}, to);
}

// The conjugate: the inverse of a unit quaternion, and the switch between the game's form and
// glTF's (x, y, z negated), in which a joint's turn in the model is its parent's times its own.
inline Quat conj(const Quat& q) {
    return Quat{-q.x, -q.y, -q.z, q.w};
}

// The turn (game form) that gives joint `head` the same turn in the model as `own_world` (glTF
// form) when its parent's turn in the model is `parent_world` (glTF form): what keeps his head
// facing where his own animation has it while the body under it swings.
inline Quat keep_world(const Quat& parent_world, const Quat& own_world) {
    return conj(mul(conj(parent_world), own_world));
}

// The straight blend of two translations.
inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) {
    return Vec3{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
}

// The joints of the upper body, from each joint's parent (-1 for the root, parents before their
// children): the subtree of the joint below the waist that leads to `head_side` (an ear), apart
// from the one that leads to `leg` (an ankle). Empty when the two are not in one tree.
inline std::vector<int> upper_body(const std::vector<int>& parent, int head_side, int leg) {
    const int n = static_cast<int>(parent.size());
    std::vector<int> out;
    if (head_side < 0 || head_side >= n || leg < 0 || leg >= n) {
        return out;
    }

    // The leg's ancestors, itself included.
    std::vector<bool> leg_line(n, false);
    for (int j = leg, guard = 0; j >= 0 && guard <= n; j = parent[j], ++guard) {
        leg_line[j] = true;
    }

    // Up from the head's side to the first joint on the leg's line: the waist. The joint before it
    // is the upper body's root.
    int root = -1;
    for (int j = head_side, guard = 0; j >= 0 && guard <= n; j = parent[j], ++guard) {
        if (leg_line[j]) {
            break;
        }
        root = j;
        if (parent[j] < 0) {
            return out;  // no joint in common
        }
    }
    if (root < 0) {
        return out;
    }

    // Every joint whose line up reaches the root.
    for (int j = 0; j < n; ++j) {
        for (int a = j, guard = 0; a >= 0 && guard <= n; a = parent[a], ++guard) {
            if (a == root) {
                out.push_back(j);
                break;
            }
        }
    }
    return out;
}

// The joints under `top` (not `top` itself), from each joint's parent.
inline std::vector<bool> below(const std::vector<int>& parent, int top) {
    const int n = static_cast<int>(parent.size());
    std::vector<bool> out(static_cast<std::size_t>(n), false);
    for (int j = 0; j < n; ++j) {
        for (int a = parent[j], guard = 0; a >= 0 && guard <= n; a = parent[a], ++guard) {
            if (a == top) {
                out[static_cast<std::size_t>(j)] = true;
                break;
            }
        }
    }
    return out;
}

// Where the swing is: `frame` its key (and the fraction toward the next), `ticks` how long it has
// shown.
struct Play {
    float frame = 0.0f;
    int ticks = 0;
};

// Moves the swing on by one tick at `rate` (the current key's: its fraction a tick) times `speed`.
inline void step(Play& p, float rate, float speed) {
    p.frame += (rate > 0.0f ? rate : 1.0f) * speed;
    p.ticks += 1;
}

// How much of the swing shows (0 to 1): up over `in_ticks` ticks from the start, and down over the
// last `out_frames` frames before `end`.
inline float weight(const Play& p, float end, int in_ticks, float out_frames) {
    float w = in_ticks > 0 ? static_cast<float>(p.ticks + 1) / static_cast<float>(in_ticks) : 1.0f;
    if (w > 1.0f) {
        w = 1.0f;
    }
    if (out_frames > 0.0f) {
        const float o = (end - p.frame) / out_frames;
        if (o < w) {
            w = o;
        }
    }
    return w < 0.0f ? 0.0f : w;
}

}  // namespace throw_pose
