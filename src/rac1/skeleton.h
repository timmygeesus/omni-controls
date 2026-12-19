// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ratchet's skeleton as the joint parts read it (the throw swing, throw_swing.cpp): his class's keys, joints and parents in game memory, and the one
// list of joint turns the mod gives OpenRAC. hero_set_joints keeps one list per mod, so each part
// puts its own joints here and the list sent is all of them together.
//
// The key format (a 0x10-byte header, then a quaternion of four s16 per joint, then translation
// records), the class's parent words and rest translations are as OpenRAC's port reads them
// (port/scene/moby_pose.cpp).
#ifndef G1_UYA_MOVEMENT_SKELETON_H
#define G1_UYA_MOVEMENT_SKELETON_H

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "openrac/mod.hpp"
#include "rac1/data/memory.h"
#include "rac1/throw_pose.h"

namespace omni_controls::rac1::skeleton {

using openrac::gaddr;
using throw_pose::Quat;
using throw_pose::Vec3;

// ---- The game ----

// The skeleton joints used to find the upper body and the legs: an ear and an ankle
// (ears 41-46, ankles 94 and 100).
constexpr int kEarJoint = 41;
constexpr int kAnkleJoint = 94;
constexpr int kMaxJoints = 128;

constexpr gaddr kRam = 0x02000000u;
constexpr gaddr kScratchpad = 0x70000000u;

// The mod, set by set_mod before any read.
inline openrac::Mod*& mod() {
    static openrac::Mod* m = nullptr;
    return m;
}

inline void set_mod(openrac::Mod& m) {
    mod() = &m;
}

// ---- Game memory ----

inline bool ok(gaddr a, std::uint32_t bytes) {
    return a != 0 && a < kRam && bytes <= kRam - a;
}

template <class T>
T rd(gaddr a) {
    return ok(a, sizeof(T)) ? mod()->memory().read<T>(a) : T{};
}

// Whether `key` is a key of a class of `joints` joints: it holds a quaternion for each.
inline bool key_ok(gaddr key, int joints) {
    if (!ok(key, 0x10u + 8u * static_cast<std::uint32_t>(joints))) {
        return false;
    }
    const std::uint16_t quat_bytes = rd<std::uint16_t>(key + 8);
    return quat_bytes >= 8 * joints && quat_bytes <= 8 * kMaxJoints;
}

// Joint `j`'s turn in `key`, normalised, in the game's form.
inline Quat key_quat(gaddr key, int j) {
    const gaddr at = key + 0x10 + 8u * static_cast<std::uint32_t>(j);
    Quat q{rd<std::int16_t>(at) / 32768.0f, rd<std::int16_t>(at + 2) / 32768.0f,
           rd<std::int16_t>(at + 4) / 32768.0f, rd<std::int16_t>(at + 6) / 32768.0f};
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!(l > 1e-4f)) {
        return Quat{};
    }
    return Quat{q.x / l, q.y / l, q.z / l, q.w / l};
}

// Joint `j`'s translation in `key` (in the skeleton's packed units, 1/1024 of the model's): its
// record's when the key has one, else `rest`.
inline Vec3 key_trans(gaddr key, int j, const Vec3& rest) {
    const std::uint16_t quat_bytes = rd<std::uint16_t>(key + 8);
    const std::uint16_t scale_count = rd<std::uint16_t>(key + 0xA);
    const std::uint16_t offset = rd<std::uint16_t>(key + 0xC);
    const std::uint16_t count = rd<std::uint16_t>(key + 0xE);
    if (offset != quat_bytes + 8u * scale_count || count > kMaxJoints
        || !ok(key, 0x10u + offset + 8u * count)) {
        return rest;
    }
    for (std::uint32_t i = 0; i < count; ++i) {
        const gaddr r = key + 0x10 + offset + 8 * i;
        if (static_cast<std::int8_t>(rd<std::uint8_t>(r + 6)) == j) {
            return Vec3{static_cast<float>(rd<std::int16_t>(r)),
                        static_cast<float>(rd<std::int16_t>(r + 2)),
                        static_cast<float>(rd<std::int16_t>(r + 4))};
        }
    }
    return rest;
}

// Joint `j`'s rest translation (common_trans), packed units.
inline Vec3 rest_trans(gaddr common, int j) {
    const gaddr at = common + 0x10u * static_cast<std::uint32_t>(j);
    return Vec3{rd<float>(at), rd<float>(at + 4), rd<float>(at + 8)};
}

// Each joint's parent in class `cls` (-1 for the root; parents come before children), or nothing
// when the class has too few joints for the ear and the ankle, or its table can't be read.
inline std::vector<int> parents(gaddr cls) {
    const int joints = rd<std::uint8_t>(cls + OMNI_CLASS_JOINTS);
    const gaddr common = rd<std::uint32_t>(cls + OMNI_CLASS_COMMON);
    if (joints <= kAnkleJoint || joints > kMaxJoints || !ok(common, 0x10u * joints)) {
        return {};
    }
    std::vector<int> parent(static_cast<std::size_t>(joints), -1);
    for (int j = 0; j < joints; ++j) {
        const std::uint32_t word = rd<std::uint32_t>(common + 0x10u * j + 0xC);
        int p = -1;
        if (word >= kScratchpad && ((word - kScratchpad) & 0x3F) == 0) {
            p = static_cast<int>((word - kScratchpad) / 0x40);
        }
        parent[static_cast<std::size_t>(j)] = p < j ? p : -1;
    }
    return parent;
}

// The joint turn that takes his own pose (`own_q`, `own_t`) to `want_q`, `want_t` (packed units),
// as hero_set_joints takes it (the move in the model's units).
inline openrac_joint_offset offset(int j, const Quat& own_q, const Quat& want_q, const Vec3& own_t,
                                   const Vec3& want_t) {
    const Quat q = throw_pose::delta(own_q, want_q);
    openrac_joint_offset o{};
    o.joint = static_cast<std::uint32_t>(j);
    o.rotation[0] = q.x;
    o.rotation[1] = q.y;
    o.rotation[2] = q.z;
    o.rotation[3] = q.w;
    o.translation[0] = (want_t.x - own_t.x) / 1024.0f;
    o.translation[1] = (want_t.y - own_t.y) / 1024.0f;
    o.translation[2] = (want_t.z - own_t.z) / 1024.0f;
    return o;
}

// ---- What OpenRAC draws ----

struct JointPose {
    Quat turn;
    Vec3 position;
};

// OpenRAC applies its own pose layers and joint modifiers before hero_set_joints. Measure the
// correction from the resulting pose on the joints a pose replaces (`mask`), from his own pose
// (`own` turns, keys `own_a` and `own_b` and their `blend`).
inline std::vector<JointPose> rendered_joints(gaddr moby, gaddr common, const std::vector<Quat>& own,
                                              gaddr own_a, gaddr own_b, float blend, const std::vector<bool>& mask) {
    const int joints = static_cast<int>(own.size());
    std::vector<JointPose> pose(own.size());
    for (int j = 0; j < joints; ++j) {
        if (mask[j]) {
            const Vec3 rest = rest_trans(common, j);
            const Vec3 a = key_trans(own_a, j, rest);
            pose[j] = {own[j], own_b ? throw_pose::lerp(a, key_trans(own_b, j, rest), blend) : a};
        }
    }
    // Moby +0x60: pose layers. Each lists the joints it blends between its own keys.
    gaddr node = rd<gaddr>(moby + 0x60);
    for (int count = 0; count < 6 && ok(node, 0x40); ++count, node = rd<gaddr>(node + 0x1C)) {
        const auto size = rd<std::uint16_t>(node + 2);
        const auto list = rd<gaddr>(node + 0x0C);
        const float weight = rd<float>(node + 8);
        const float time = rd<float>(node + 0x24);
        const auto a = rd<gaddr>(node + 0x38);
        const auto b = time > 0.0f && time <= 1.0f ? rd<gaddr>(node + 0x3C) : 0;
        if (size > joints || !ok(list, size) || !(weight > 0.0f) || !key_ok(a, joints)
            || (time > 0.0f && time <= 1.0f && !key_ok(b, joints))) {
            continue;
        }
        for (unsigned i = 0; i < size; ++i) {
            const int j = rd<std::uint8_t>(list + i);
            if (j >= joints || !mask[j]) {
                continue;
            }
            const Vec3 rest = rest_trans(common, j);
            const Quat qa = key_quat(a, j);
            const Vec3 ta = key_trans(a, j, rest);
            const Quat q = b ? throw_pose::nlerp(qa, key_quat(b, j), time) : qa;
            const Vec3 t = b ? throw_pose::lerp(ta, key_trans(b, j, rest), time) : ta;
            pose[j].turn = throw_pose::nlerp(pose[j].turn, q, weight);
            pose[j].position = throw_pose::lerp(pose[j].position, t, weight);
        }
    }
    // Moby +0x64: procedural joint modifiers. Mode 0 adds a turn and translation.
    node = rd<gaddr>(moby + 0x64);
    for (int count = 0; count < 32 && ok(node, 0x40); ++count, node = rd<gaddr>(node + 8)) {
        const auto record = rd<gaddr>(node + 4);
        if (record < kScratchpad || (record - kScratchpad) % 0x40 != 0) {
            continue;
        }
        const auto j = (record - kScratchpad) / 0x40;
        if (j >= own.size() || !mask[j]) {
            continue;
        }
        const Quat q{rd<float>(node + 0x10), rd<float>(node + 0x14), rd<float>(node + 0x18), rd<float>(node + 0x1C)};
        const Vec3 t{rd<float>(node + 0x30), rd<float>(node + 0x34), rd<float>(node + 0x38)};
        auto& p = pose[j];
        if (rd<std::uint8_t>(node + 3) == 0) {
            p.turn = throw_pose::mul(p.turn, throw_pose::nlerp(Quat{}, q, 1.0f));
            p.position = Vec3{p.position.x + t.x, p.position.y + t.y, p.position.z + t.z};
        } else {
            const float weight = rd<float>(node + 0x0C);
            p.turn = throw_pose::nlerp(p.turn, q, weight);
            p.position = throw_pose::lerp(p.position, t, weight);
        }
    }
    return pose;
}

// ---- The mod's one list of joint turns ----

// Each part keeps its own list; a later part's entry for a joint replaces an earlier part's (the
// demo idle's whole-body pose over a face layer).
enum Part { kThrow = 0, kDemoIdle = 1, kParts = 2 };

inline std::vector<openrac_joint_offset>& part_list(Part p) {
    static std::vector<openrac_joint_offset> lists[kParts];
    return lists[p];
}

// Resets every part's list (at load).
inline void reset() {
    for (int p = 0; p < kParts; ++p) {
        part_list(static_cast<Part>(p)).clear();
    }
}

// Sets part `p`'s joints and sends every part's together; an empty list takes `p`'s off. Returns
// whether OpenRAC took the list (true for nothing to send).
inline bool put(Part p, std::vector<openrac_joint_offset> joints) {
    const bool was_empty = part_list(p).empty();
    part_list(p) = std::move(joints);
    std::vector<openrac_joint_offset> all;
    for (int i = 0; i < kParts; ++i) {
        const auto& l = part_list(static_cast<Part>(i));
        for (const openrac_joint_offset& o : l) {
            // A later part's entry for the same joint replaces the earlier one.
            auto same = std::find_if(all.begin(), all.end(),
                                     [&](const openrac_joint_offset& a) { return a.joint == o.joint; });
            if (same != all.end()) {
                *same = o;
            } else {
                all.push_back(o);
            }
        }
    }
    if (all.size() > OPENRAC_JOINT_OFFSETS_MAX) {
        all.resize(OPENRAC_JOINT_OFFSETS_MAX);
    }
    // Nothing was on and nothing is: no call.
    if (all.empty() && was_empty) {
        return true;
    }
    return mod()->hero_set_joints(all) || all.empty();
}

}  // namespace omni_controls::rac1::skeleton

#endif  // G1_UYA_MOVEMENT_SKELETON_H
