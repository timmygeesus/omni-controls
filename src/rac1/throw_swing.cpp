// SPDX-License-Identifier: GPL-3.0-or-later
//
// The throw swing (Omni Controls; first made as the Throw Swing test mod): when Ratchet throws the wrench without the game's own throw animation (No Crouch's
// L2 + Square, or any throw outside the crouch throw), the top half of his body plays his first
// combo swing (sequence 0x17), while his legs keep what they were doing: running, strafing,
// jumping.
//
// How: each tick, the throw is seen by the wrench slot's "thrown" byte (+0x10AA) going to 1. Then,
// for the swing's length, the joints of his upper body are turned to the swing's keys (the hero
// class's sequence 0x17) with hero_set_joints: each joint gets the turn that takes his own pose to
// the swing's (composed after it, as the port composes a mod's joint turns). The swing fades in
// over a few ticks from his own pose and back out at its end. His own pose is read from his moby's
// two keys (+0x68, +0x6C) and their blend (+0x54). With "keep head" on, his head is turned back
// by what the swing turned the body under it, so it faces where his own animation has it (in the
// swing his head turns right as his body turns left), and the joints on it (ears, face) keep
// their own animation. (moby_set_joint_poses is not used: the port's
// per-moby calls do not reach the hero, as Ear & Tail Physics found for moby_joint_frame.)
//
// The key format (a 0x10-byte header, then a quaternion of four s16 per joint, then translation
// records), the class's parent words and rest translations are as OpenRAC's port reads them
// (port/scene/moby_pose.cpp), and as chistianh's Ear & Tail Physics reads them.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "rac1/throw_swing.h"

#include "openrac/mod.hpp"
#include "rac1/skeleton.h"
#include "rac1/throw_pose.h"

namespace omni_controls::rac1::throw_swing {

namespace {

using openrac::gaddr;
using throw_pose::Quat;
using throw_pose::Vec3;

// ---- The game ----

using namespace skeleton;

constexpr std::uint32_t kHeroItemThrown = 0x10AA;  // u8: slot 0's item is out (launch_hero_wrench)
constexpr std::uint32_t kHeroItemId = 0x10B8;      // slot 0's item id: 8 the wrench

constexpr int kSwingSeq = 0x17;  // the first swing of the combo (HeroEnterMoveState, state 0x13)

// States with their own throw or no body to see: the crouch throw, and first person.
constexpr int kStateLook = 0x01;
constexpr int kStateThrow = 0x15;
constexpr int kStateLookRelease = 0x1E;

// Control modes the swing plays over; any other (an attack, a hurt, a ledge, the grapple, a grind,
// swimming, dying) ends it.
bool swing_mode(int mode) {
    switch (mode) {
        case 0x0:  // standing
        case 0x1:  // running
        case 0x2:  // falling
        case 0x4:  // jumping
        case 0x5:  // landing
        case 0x8:  // waiting on an item
        case 0x9:  // the packs' jumps
        case 0xA:
        case 0xB:
            return true;
        default:
            return false;
    }
}

// ---- The mod's state ----

openrac::Mod* s_mod = nullptr;
gaddr s_hero = 0;
bool s_trace = false;
float s_speed = 1.0f;
float s_start = 0.0f;
float s_end = 31.0f;
int s_in_ticks = 3;
float s_out_frames = 4.0f;

bool s_was_thrown = false;
bool s_playing = false;
throw_pose::Play s_play;
gaddr s_moby = 0;    // the hero's moby the joints were set on
gaddr s_class = 0;   // the class the upper body was found for
std::vector<int> s_upper;
std::vector<int> s_parent;      // each joint's parent, for the class the upper body was found for
int s_head = -1;                // the head: the ears' parent
std::vector<bool> s_on_head;    // the joints on the head (ears, face)
bool s_keep_head = true;

void say(const std::string& text) {
    if (s_trace) {
        s_mod->info(text);
    }
}

// Finds the upper body's joints for the hero's class, once per class.
bool find_upper_body(gaddr cls) {
    if (cls == s_class) {
        return !s_upper.empty();
    }
    s_class = cls;
    s_upper.clear();
    const std::vector<int> parent = parents(cls);
    if (parent.empty()) {
        s_mod->warn("Ratchet's skeleton isn't the one expected: the throw swing is off");
        return false;
    }
    const int joints = static_cast<int>(parent.size());
    s_upper = throw_pose::upper_body(parent, kEarJoint, kAnkleJoint);
    s_parent = parent;
    s_head = parent[static_cast<std::size_t>(kEarJoint)];
    s_on_head = s_head >= 0 ? throw_pose::below(parent, s_head)
                            : std::vector<bool>(static_cast<std::size_t>(joints), false);
    if (s_upper.empty() || s_upper.size() > OPENRAC_JOINT_OFFSETS_MAX) {
        s_mod->warn("Couldn't find Ratchet's upper body: the throw swing is off");
        s_upper.clear();
        return false;
    }
    char line[96];
    std::snprintf(line, sizeof line, "upper body: %zu joints from joint %d, head %d",
                  s_upper.size(), s_upper.front(), s_head);
    s_mod->info(line);
    return true;
}

// ---- Setting the joints ----

bool s_warned_set = false;

bool set_joints(const std::vector<openrac_joint_offset>& joints) {
    const bool done = put(kThrow, joints);
    if (!done && !joints.empty() && !s_warned_set) {
        s_warned_set = true;
        s_mod->warn("OpenRAC refused to turn Ratchet's joints: the throw swing can't show");
    }
    return done;
}

void stop(const char* why) {
    if (s_playing) {
        set_joints({});
        say(std::string("swing over: ") + why);
    }
    s_playing = false;
    s_moby = 0;
}

// The swing's keys: their count, and the address of key `i` (0 when it can't be read).
struct Swing {
    gaddr record = 0;
    int count = 0;
    float rate_override = 0.0f;

    gaddr key(int i, int joints) const {
        if (i < 0 || i >= count) {
            return 0;
        }
        const gaddr k = rd<std::uint32_t>(record + kSeqFrames + 4u * static_cast<std::uint32_t>(i));
        return key_ok(k, joints) ? k : 0;
    }

    float rate(int i) const {
        if (rate_override != 0.0f) {
            return rate_override;
        }
        const gaddr k = rd<std::uint32_t>(record + kSeqFrames + 4u * static_cast<std::uint32_t>(i));
        const float r = rd<float>(k);
        return r > 0.0f && r < 8.0f ? r : 1.0f;
    }
};

Swing swing_of(gaddr cls) {
    Swing s;
    s.record = rd<std::uint32_t>(cls + kClassSeqs + 4u * kSwingSeq);
    if (!ok(s.record, kSeqFrames)) {
        s.record = 0;
        return s;
    }
    s.count = rd<std::uint8_t>(s.record + kSeqFrameCount);
    s.rate_override = rd<float>(s.record + kSeqRate);
    return s;
}

// One tick of the swing: his upper body set from the swing's keys, faded with his own pose.
void play_tick(gaddr moby) {
    const gaddr cls = rd<std::uint32_t>(moby + kMobyClass);
    const int joints = rd<std::uint8_t>(cls + kClassJoints);
    const gaddr common = rd<std::uint32_t>(cls + kClassCommon);
    const Swing swing = swing_of(cls);
    const float end = std::min(s_end, static_cast<float>(swing.count - 1));
    if (swing.record == 0 || swing.count < 2 || s_play.frame >= end) {
        stop("done");
        return;
    }

    const int i = static_cast<int>(s_play.frame);
    const float f = s_play.frame - static_cast<float>(i);
    const gaddr ka = swing.key(i, joints);
    const gaddr kb = swing.key(std::min(i + 1, swing.count - 1), joints);

    // His own pose now: the moby's two keys and their blend.
    gaddr own_a = rd<std::uint32_t>(moby + kMobyKeyA);
    gaddr own_b = rd<std::uint32_t>(moby + kMobyKeyB);
    float own_t = rd<float>(moby + kMobyBlend);
    if (!key_ok(own_a, joints)) {
        own_a = own_b;
        own_t = 0.0f;
    }
    if (!key_ok(own_b, joints) || !(own_t > 0.0f && own_t <= 1.0f)) {
        own_b = 0;
        own_t = 0.0f;
    }
    if (ka == 0 || kb == 0 || own_a == 0) {
        stop("a key couldn't be read");
        return;
    }

    const float w = throw_pose::weight(s_play, end, s_in_ticks, s_out_frames);

    // Every joint's own turn, and the turn it should have (the blend with the swing's on the upper
    // body), in the game's form.
    const int n = static_cast<int>(s_parent.size());
    std::vector<Quat> own(static_cast<std::size_t>(n)), want(static_cast<std::size_t>(n));
    std::vector<bool> upper(static_cast<std::size_t>(n), false);
    for (int j : s_upper) {
        upper[static_cast<std::size_t>(j)] = true;
    }
    for (int j = 0; j < n; ++j) {
        Quat q = key_quat(own_a, j);
        if (own_b != 0) {
            q = throw_pose::nlerp(q, key_quat(own_b, j), own_t);
        }
        own[static_cast<std::size_t>(j)] = q;
        want[static_cast<std::size_t>(j)] =
            upper[static_cast<std::size_t>(j)]
                ? throw_pose::nlerp(
                      q, throw_pose::nlerp(key_quat(ka, j), key_quat(kb, j), f), w
                  )
                : q;
    }

    // Keep the head: its turn in the model stays its own animation's, whatever the swing did to the
    // body under it; the joints on it keep their own.
    const bool keep = s_keep_head && s_head > 0 && s_head < n;
    if (keep) {
        Quat own_world{}, parent_world{};
        std::vector<int> line;
        for (int a = s_head, guard = 0; a >= 0 && guard <= n; a = s_parent[static_cast<std::size_t>(a)], ++guard) {
            line.push_back(a);
        }
        // From the root down to the head; the parent's turn stops before the head.
        for (auto it = line.rbegin(); it != line.rend(); ++it) {
            const std::size_t a = static_cast<std::size_t>(*it);
            own_world = throw_pose::mul(own_world, throw_pose::conj(own[a]));
            if (*it != s_head) {
                parent_world = throw_pose::mul(parent_world, throw_pose::conj(want[a]));
            }
        }
        want[static_cast<std::size_t>(s_head)] = throw_pose::keep_world(parent_world, own_world);
    }

    std::vector<openrac_joint_offset> out;
    out.reserve(s_upper.size());
    for (int j : s_upper) {
        const std::size_t u = static_cast<std::size_t>(j);
        // With the head kept, the joints on it keep their own animation.
        if (keep && s_on_head[u]) {
            continue;
        }
        const Vec3 rest = rest_trans(common, j);
        const Vec3 target_t = throw_pose::lerp(key_trans(ka, j, rest), key_trans(kb, j, rest), f);
        Vec3 own_tr = key_trans(own_a, j, rest);
        if (own_b != 0) {
            own_tr = throw_pose::lerp(own_tr, key_trans(own_b, j, rest), own_t);
        }
        // The turn and the move that take his own pose to the one it should have. The head keeps
        // its own place.
        const Quat q = throw_pose::delta(own[u], want[u]);
        const Vec3 to = keep && j == s_head ? own_tr : throw_pose::lerp(own_tr, target_t, w);
        const Vec3 t{to.x - own_tr.x, to.y - own_tr.y, to.z - own_tr.z};
        openrac_joint_offset o{};
        o.joint = static_cast<std::uint32_t>(j);
        o.rotation[0] = q.x;
        o.rotation[1] = q.y;
        o.rotation[2] = q.z;
        o.rotation[3] = q.w;
        // Packed units to the model's.
        o.translation[0] = t.x / 1024.0f;
        o.translation[1] = t.y / 1024.0f;
        o.translation[2] = t.z / 1024.0f;
        out.push_back(o);
    }
    if (!set_joints(out)) {
        stop("OpenRAC refused the joints");
        return;
    }
    s_moby = moby;
    throw_pose::step(s_play, swing.rate(i), s_speed);
}

// Each game tick.
void tick() {
    const gaddr moby = rd<std::uint32_t>(s_hero + kHeroMoby);
    if (s_mod->loaded_level() < 0 || moby == 0 || rd<std::uint8_t>(s_hero + kHeroVehicleMode) != 0) {
        stop("out of play");
        s_was_thrown = false;
        return;
    }

    const int state = rd<std::int32_t>(s_hero + kHeroState);
    const int mode = rd<std::int32_t>(s_hero + kHeroControlMode);
    const bool thrown = rd<std::uint8_t>(s_hero + kHeroItemThrown) != 0;

    // A new throw, other than the crouch throw (its own animation) or in first person.
    if (thrown && !s_was_thrown && rd<std::int32_t>(s_hero + kHeroItemId) == 8 && state != kStateThrow
        && state != kStateLook && state != kStateLookRelease && swing_mode(mode)) {
        const gaddr cls = rd<std::uint32_t>(moby + kMobyClass);
        if (find_upper_body(cls)) {
            if (s_playing && s_moby != moby) {
                stop("moby changed");
            }
            s_playing = true;
            s_play = throw_pose::Play{s_start, 0};
            say("throw seen: swing starts");
        }
    }
    s_was_thrown = thrown;

    if (!s_playing) {
        return;
    }
    if (s_moby != 0 && moby != s_moby) {
        stop("moby changed");
        return;
    }
    if (!swing_mode(mode) || state == kStateThrow) {
        stop("another move took over");
        return;
    }
    play_tick(moby);
}

}  // namespace

void load(openrac::Mod& mod, bool keep_head, bool trace) {
    s_mod = &mod;
    set_mod(mod);
    s_hero = hero_address(std::string(mod.version()));
    if (s_hero == 0) {
        return;
    }

    // Joint turns came with mod interface 1.12: an older OpenRAC plays the game's throw as it is.
    if (mod.api().api_minor < 12) {
        mod.warn("This OpenRAC is too old for the throw swing (mod interface 1.12 or later): it is off");
        return;
    }

    s_trace = trace;
    s_keep_head = keep_head;
    s_speed = 1.0f;
    s_start = 0.0f;
    s_end = 31.0f;
    s_was_thrown = false;
    s_playing = false;
    s_moby = 0;
    s_warned_set = false;
    s_class = 0;
    s_upper.clear();

    mod.on_frame([] { tick(); });
}

}  // namespace omni_controls::rac1::throw_swing
