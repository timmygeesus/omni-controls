// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ratchet's skeleton as the joint parts read it (the throw swing, throw_swing.cpp): his class's keys, joints and parents in game memory, and the one
// list of joint turns the mod gives OpenRAC. hero_set_joints keeps one list per mod, so each part
// puts its own joints here and the list sent is all of them together.
//
// The key format (a 0x10-byte header, then a quaternion of four s16 per joint, then translation
// records), the class's parent words and rest translations are as OpenRAC's port reads them
// (port/scene/moby_pose.cpp), and as chistianh's Ear & Tail Physics reads them.
#ifndef G1_UYA_MOVEMENT_SKELETON_H
#define G1_UYA_MOVEMENT_SKELETON_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "openrac/mod.hpp"
#include "rac1/throw_pose.h"

namespace omni_controls::rac1::skeleton {

using openrac::gaddr;
using throw_pose::Quat;
using throw_pose::Vec3;

// ---- The game ----

constexpr gaddr kHeroPal = 0x0013F450u;
constexpr gaddr kHeroNtsc = 0x0013F350u;

constexpr std::uint32_t kHeroMoby = 0x2080;
constexpr std::uint32_t kHeroState = 0x2084;
constexpr std::uint32_t kHeroControlMode = 0x208C;
constexpr std::uint32_t kHeroVehicleMode = 0x20A4;  // u8: 0 on foot

constexpr std::uint32_t kMobyFrame = 0x50;    // u8: key A's index in the sequence
constexpr std::uint32_t kMobyNext = 0x51;     // u8: key B's
constexpr std::uint32_t kMobySeq = 0x52;      // u8
constexpr std::uint32_t kMobyPrevSeq = 0x53;  // u8: the sequence unless a blend is pending
constexpr std::uint32_t kMobyBlend = 0x54;    // f32: how far from key A to key B
constexpr std::uint32_t kMobyClass = 0x24;
constexpr std::uint32_t kMobyKeyA = 0x68;
constexpr std::uint32_t kMobyKeyB = 0x6C;

constexpr std::uint32_t kClassJoints = 0x08;  // u8
constexpr std::uint32_t kClassCommon = 0x18;  // the rest translations and parent words, 0x10 a joint
constexpr std::uint32_t kClassSeqs = 0x48;    // the sequences, a pointer each

constexpr std::uint32_t kSeqFrameCount = 0x10;  // u8
constexpr std::uint32_t kSeqRate = 0x18;        // f32: replaces every key's rate when not 0
constexpr std::uint32_t kSeqFrames = 0x1C;      // the keys, a pointer each

// The skeleton joints used to find the upper body and the legs: an ear and an ankle (Ear & Tail
// Physics: ears 41-46, ankles 94 and 100).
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

// The hero's address on this disc, 0 for another disc.
inline gaddr hero_address(const std::string& version) {
    return version == "pal" ? kHeroPal : version == "ntsc" ? kHeroNtsc : 0;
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
    const int joints = rd<std::uint8_t>(cls + kClassJoints);
    const gaddr common = rd<std::uint32_t>(cls + kClassCommon);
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

// ---- The mod's one list of joint turns ----

enum Part { kThrow = 0, kParts = 1 };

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
        all.insert(all.end(), l.begin(), l.end());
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
