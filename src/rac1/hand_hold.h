// SPDX-License-Identifier: GPL-3.0-or-later
//
// The left hand on a two-handed weapon: the decisions, apart from game memory (throw_swing.cpp reads the game and
// applies them).
//
// The game fixes the item in his hand to his right hand only. His left hand is on it only as far as the animation
// playing puts it there, so it wanders as he walks and runs, and anything laid over his arms (the Sprint animation)
// takes it off. The rule here: his left hand keeps one place on the weapon. That place is where the game's own
// animation has the left hand, measured from the right hand and steadied over time (`steadied`), so it needs no number
// for any weapon. Each tick the left arm is bent to it: the elbow opened or closed for the distance, the arm swung
// from the shoulder onto the place, the hand turned as it sits on the weapon (`solve`).
//
// Turns are in glTF's form here (a joint's turn in the model = its parent's times its own); the joints' own turns go
// in and come out in the game's form, as the keys store them.
#ifndef OMNI_RAC1_HAND_HOLD_H
#define OMNI_RAC1_HAND_HOLD_H

#include <algorithm>
#include <cmath>

#include "rac1/throw_pose.h"

namespace hand_hold {

using throw_pose::Quat;
using throw_pose::Vec3;

// A joint in the model: its turn and its place.
struct Frame {
    Quat turn;
    Vec3 place;
};

inline Vec3 add(const Vec3& a, const Vec3& b) {
    return Vec3{a.x + b.x, a.y + b.y, a.z + b.z};
}

inline Vec3 sub(const Vec3& a, const Vec3& b) {
    return Vec3{a.x - b.x, a.y - b.y, a.z - b.z};
}

inline float length(const Vec3& v) {
    return std::sqrt(throw_pose::dot(v, v));
}

inline Quat unit(const Quat& q) {
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!(l > 1e-6f)) {
        return Quat{};
    }
    return Quat{q.x / l, q.y / l, q.z / l, q.w / l};
}

// The joint under `parent` whose own turn is `turn` (game form) and whose place on its parent is `place`.
inline Frame under(const Frame& parent, const Quat& turn, const Vec3& place) {
    return Frame{unit(throw_pose::mul(parent.turn, throw_pose::conj(turn))),
                 add(parent.place, throw_pose::rotate(parent.turn, place))};
}

// `f` as seen from `base`: its turn and place measured on `base`.
inline Frame within(const Frame& base, const Frame& f) {
    const Quat back = throw_pose::conj(base.turn);
    return Frame{unit(throw_pose::mul(back, f.turn)), throw_pose::rotate(back, sub(f.place, base.place))};
}

// The other way: what sits at `on` measured on `base`, in the model.
inline Frame out_of(const Frame& base, const Frame& on) {
    return Frame{unit(throw_pose::mul(base.turn, on.turn)), add(base.place, throw_pose::rotate(base.turn, on.place))};
}

// The shortest turn that takes the direction of `from` to that of `to`; none when either has no length or they are
// opposite (no one shortest way).
inline Quat between(const Vec3& from, const Vec3& to) {
    const Vec3 u = throw_pose::normalise(from), v = throw_pose::normalise(to);
    const Vec3 c = throw_pose::cross(u, v);
    const float s = length(c);
    if (!(s > 1e-6f)) {
        return Quat{};
    }
    return throw_pose::about_axis(Vec3{c.x / s, c.y / s, c.z / s}, std::atan2(s, throw_pose::dot(u, v)));
}

// How far apart two frames are: their places' distance, and the angle between their turns (radians).
inline float apart(const Frame& a, const Frame& b) {
    return length(sub(a.place, b.place));
}
inline float turned(const Frame& a, const Frame& b) {
    const float d = std::fabs(a.turn.x * b.turn.x + a.turn.y * b.turn.y + a.turn.z * b.turn.z + a.turn.w * b.turn.w);
    return 2.0f * std::acos(std::min(1.0f, d));
}

// The place kept on the weapon, moved one tick toward where the game's animation has the hand now (`now`, measured on
// the right hand): `tick` seconds of `time` seconds. A time of 0 follows the animation exactly. Steadying is for the
// animation's small wander only: the kept place is never left further than `slack` from the animation's, nor turned
// more than `slack_turn` (radians) from it, so when the animation really moves the hand (an item taken out, another
// pose) the place goes with it at once and nothing is left to creep.
inline Frame steadied(const Frame& kept, const Frame& now, float tick, float time, float slack, float slack_turn) {
    const float share = time > 0.0f ? std::min(1.0f, tick / time) : 1.0f;
    Frame f{throw_pose::nlerp(kept.turn, now.turn, share), throw_pose::lerp(kept.place, now.place, share)};
    if (const float far = apart(f, now); far > slack) {
        f.place = throw_pose::lerp(now.place, f.place, slack > 0.0f ? slack / far : 0.0f);
    }
    if (const float angle = turned(f, now); angle > slack_turn) {
        f.turn = throw_pose::nlerp(now.turn, f.turn, slack_turn > 0.0f ? slack_turn / angle : 0.0f);
    }
    return f;
}

// An arm as it stands: the joint its upper arm hangs on (in the model), then the upper arm, the elbow, the forearm
// and the hand, each its own turn (game form) and its place on the joint before it.
struct Arm {
    Frame shoulder;
    Quat upper, elbow, fore, hand;
    Vec3 upper_at, elbow_at, fore_at, hand_at;
};

// The turns (game form) of the three joints that put the hand on a place. The forearm keeps its own.
struct Solved {
    Quat upper, elbow, hand;
    float short_by = 0.0f;  // how far the place is past his reach (0 when he reaches it)
};

// Bends `arm` so its hand sits at `target` (in the model): the elbow opens or closes, in the plane it is bent in now,
// until the hand is as far from the upper arm as the target is; the whole arm then swings the shortest way onto it;
// the hand takes the target's turn. A target past his reach leaves the arm almost straight, pointing at it.
inline Solved solve(const Arm& arm, const Frame& target) {
    const Frame upper = under(arm.shoulder, arm.upper, arm.upper_at);
    const Frame elbow = under(upper, arm.elbow, arm.elbow_at);
    const Frame fore = under(elbow, arm.fore, arm.fore_at);
    const Frame hand = under(fore, arm.hand, arm.hand_at);
    Solved out{arm.upper, arm.elbow, arm.hand, 0.0f};

    const Vec3 a = upper.place, b = elbow.place, c = hand.place;
    const float l1 = length(sub(b, a)), l2 = length(sub(c, b));
    const Vec3 want = sub(target.place, a);
    const float far = length(want);
    if (!(l1 > 1e-4f) || !(l2 > 1e-4f) || !(far > 1e-4f)) {
        return out;
    }
    const float most = (l1 + l2) * 0.999f, least = std::fabs(l1 - l2) + (l1 + l2) * 0.001f;
    const float d = std::clamp(far, least, most);
    out.short_by = std::max(0.0f, far - most);

    // The elbow: the angle between its two bones now, and the one that gives the distance.
    const Vec3 to_a = sub(a, b), to_c = sub(c, b);
    Vec3 axis = throw_pose::cross(to_a, to_c);
    if (!(length(axis) > 1e-5f * l1 * l2)) {
        // A straight arm bends about any line across it.
        axis = throw_pose::cross(to_a, Vec3{0.0f, 0.0f, 1.0f});
        if (!(length(axis) > 1e-5f * l1)) {
            axis = throw_pose::cross(to_a, Vec3{1.0f, 0.0f, 0.0f});
        }
    }
    axis = throw_pose::normalise(axis);
    const float now = std::acos(std::clamp(throw_pose::dot(to_a, to_c) / (l1 * l2), -1.0f, 1.0f));
    const float then = std::acos(std::clamp((l1 * l1 + l2 * l2 - d * d) / (2.0f * l1 * l2), -1.0f, 1.0f));
    const Quat bend = throw_pose::about_axis(axis, then - now);
    const Vec3 c_bent = add(b, throw_pose::rotate(bend, to_c));

    // The whole arm onto the target.
    const Quat swing = between(sub(c_bent, a), want);
    const Quat upper_turn = unit(throw_pose::mul(swing, upper.turn));
    const Quat lower = throw_pose::mul(swing, bend);
    const Quat elbow_turn = unit(throw_pose::mul(lower, elbow.turn));
    const Quat fore_turn = unit(throw_pose::mul(lower, fore.turn));

    out.upper = throw_pose::keep_world(arm.shoulder.turn, upper_turn);
    out.elbow = throw_pose::keep_world(upper_turn, elbow_turn);
    out.hand = throw_pose::keep_world(fore_turn, target.turn);
    return out;
}

}  // namespace hand_hold

#endif  // OMNI_RAC1_HAND_HOLD_H
