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

struct CycleSample {
    int key = 0;
    int next = 0;
    float blend = 0.0f;
};

// A destination loop sampled at the same fraction of a cycle as the source.
inline CycleSample match_cycle(int key, float blend, int source_count, int destination_count) {
    if (key < 0 || key >= source_count || destination_count < 2) {
        return {};
    }
    if (!(blend >= 0.0f && blend <= 1.0f)) {
        blend = 0.0f;
    }
    const float position = (key + blend) * destination_count / source_count;
    const int index = static_cast<int>(position);
    const int first = index % destination_count;
    return {first, (first + 1) % destination_count, position - index};
}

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

// `v` turned by the unit quaternion `q` (glTF form): q * v * conj(q).
inline Vec3 rotate(const Quat& q, const Vec3& v) {
    const Quat r = mul(mul(q, Quat{v.x, v.y, v.z, 0.0f}), conj(q));
    return Vec3{r.x, r.y, r.z};
}

inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return Vec3{a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

inline float dot(const Vec3& a, const Vec3& b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

// `v` at length 1, or nothing (all 0) when it has almost no length.
inline Vec3 normalise(const Vec3& v) {
    const float l = std::sqrt(dot(v, v));
    if (!(l > 1e-6f)) {
        return Vec3{};
    }
    return Vec3{v.x / l, v.y / l, v.z / l};
}

// The turn by `angle` radians about the unit `axis` (glTF form: positive turns the right-hand way).
inline Quat about_axis(const Vec3& axis, float angle) {
    const float s = std::sin(angle * 0.5f);
    return Quat{axis.x * s, axis.y * s, axis.z * s, std::cos(angle * 0.5f)};
}

// A joint's turn (game form, `turn`) with `share` (0 to 1) of the change from `from` to `to` added
// after it: an animation layer. With `turn` equal to `from` and the whole share it gives `to`; with
// none it gives `turn`. Whatever else `turn` is doing (a run's swing) carries on under the layer.
inline Quat layer(const Quat& turn, const Quat& from, const Quat& to, float share) {
    return mul(turn, nlerp(Quat{}, delta(from, to), share));
}

// The part of the turn `q` (glTF form) about the unit `axis`: the twist of its swing-twist split,
// the identity when it has none.
inline Quat twist_about(const Quat& q, const Vec3& axis) {
    const float along = q.x * axis.x + q.y * axis.y + q.z * axis.z;
    const Quat t{axis.x * along, axis.y * along, axis.z * along, q.w};
    const float l = std::sqrt(t.x * t.x + t.y * t.y + t.z * t.z + t.w * t.w);
    if (!(l > 1e-6f)) {
        return Quat{};
    }
    return Quat{t.x / l, t.y / l, t.z / l, t.w / l};
}

// The turn `q` scaled by `k`: the same axis, `k` times the angle (0 none, 1 itself, 2 twice as
// far), the shorter way round.
inline Quat scale_turn(const Quat& q, float k) {
    Quat u = q.w < 0.0f ? Quat{-q.x, -q.y, -q.z, -q.w} : q;
    const float s = std::sqrt(u.x * u.x + u.y * u.y + u.z * u.z);
    if (!(s > 1e-6f)) {
        return Quat{};
    }
    const float half = std::atan2(s, u.w) * k;
    const float f = std::sin(half) / s;
    return Quat{u.x * f, u.y * f, u.z * f, std::cos(half)};
}

// The normalised average of unit turns (each flipped to agree with the first): the middle of an
// animation's movement.
inline Quat average(const std::vector<Quat>& qs) {
    if (qs.empty()) {
        return Quat{};
    }
    Quat sum{0.0f, 0.0f, 0.0f, 0.0f};
    for (const Quat& q : qs) {
        const float d = q.x * qs[0].x + q.y * qs[0].y + q.z * qs[0].z + q.w * qs[0].w;
        const float s = d < 0.0f ? -1.0f : 1.0f;
        sum.x += q.x * s;
        sum.y += q.y * s;
        sum.z += q.z * s;
        sum.w += q.w * s;
    }
    const float l = std::sqrt(sum.x * sum.x + sum.y * sum.y + sum.z * sum.z + sum.w * sum.w);
    if (!(l > 1e-6f)) {
        return qs[0];
    }
    return Quat{sum.x / l, sum.y / l, sum.z / l, sum.w / l};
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
