// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ratchet's body poses (throw_swing.h): the throw swing, the Sprint animation, the everyday
// crouch face and the left hand's hold on a two-handed weapon. All turn his joints with hero_set_joints, in one list.
//
// The throw swing (first made as the Throw Swing test mod): when Ratchet throws the wrench without
// the game's own throw animation (Strafe + Wrench, Stance + Wrench), his upper body plays the vanilla
// crouch throw (0x1A) over whatever his hips and legs do (its root set to the clip's turn in the model,
// so it sits as in the standing throw). Stationary Stance + Wrench is the game's own crouch throw
// (stance_throw.cpp), so it plays nothing here.
//
// How: each tick, the throw is seen by the wrench slot's "thrown" byte (+0x10AA) going to 1. Then,
// until the catch ends, the joints of his upper body are turned to the clip's keys with
// hero_set_joints: each joint gets the turn that takes his own pose to the clip's (composed after it,
// as the port composes a mod's joint turns). It fades in over a few ticks from his own pose, loops its
// waiting keys while the wrench flies and fades out at the catch's end. His own pose is read from his
// moby's two keys (+0x68, +0x6C) and their blend (+0x54). (moby_set_joint_poses is not used: the
// port's per-moby calls do not reach the hero.)
//
// The sprint ("Ready sprint: Sprint animation"): while he sprints (the tag SprintMoves: running with Ready held, not
// strafing) in the run, the Sprint animation (sprint_clip.h) is laid over his run at the same point of the step: at its
// full share he shows that animation, all of him. It eases in and out, and its upper body gives way to the throw swing
// while the swing plays. Anywhere else Ready shows nothing (owner, 1.2.652: one thing he does, one animation; the Ready
// pose and the sprint worked out from his run, until 1.2.651, are in removed-features/ready_pose_and_layered_sprint).
//
// The everyday face ("Everyday crouch face" slider): the crouch's face, all the time while he
// stands, walks or runs (eased off in jumps, attacks, scenes...).
//
// The left hand on a two-handed weapon ("Left hand stays on the weapon", hand_hold.h; 1.2.659): the game fixes the item
// to his right hand and holds it with one animation for each hand it needs (the hero's hand slots, +0xD00: the same
// sequence and key as his own animation, played from classes 1 and 2, laid over his arms), so his left hand is on the
// weapon only as far as those keys put it there, and the Sprint animation's change, added over them, takes it off. While
// the item in his hand is one the game holds in both hands (hero +0x20AB) and he stands, walks or runs, the place of his
// left hand measured on his right hand is read from what the game draws, steadied over time, and his left arm is bent
// to it after every other pose (pose_tick's last step), whatever his right arm does.
//
// The key format (a 0x10-byte header, then a quaternion of four s16 per joint, then translation
// records), the class's parent words and rest translations are as OpenRAC's port reads them
// (port/scene/moby_pose.cpp).
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "rac1/throw_swing.h"

#include "openrac/mod.hpp"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/connect.h"
#include "rac1/grapple_quiet.h"
#include "rac1/hand_hold.h"
#include "rac1/stance_throw.h"
#include "rac1/strafe_throw.h"
#include "rac1/tags.h"
#include "rac1/skeleton.h"
#include "rac1/sprint_clip.h"
#include "rac1/throw_pose.h"

namespace omni_controls::rac1::throw_swing {

namespace {

using openrac::gaddr;
using throw_pose::Quat;
using throw_pose::Vec3;

// ---- The game ----

using namespace skeleton;

constexpr int kThrowCatch = G1_THROW_CATCH_KEY;
constexpr int kWrenchReturning = 11;

// The crouch (HeroEnterMoveState, state 4): sequence 0xD, which the game starts at key 2 and holds
// in a loop from key 3 to key 0x12 (hero_queue_sequence(3, 0x12): loop and end keys of the same
// sequence). The crouch's face used here is a key in the middle of that hold.
constexpr int kCrouchSeq = 0xD;
constexpr int kCrouchKey = 10;

// Ratchet's ear joints (each ear's chain): on his head, but not his face.
constexpr int kFirstEarJoint = 41;
constexpr int kLastEarJoint = 46;

// Control modes the swing plays over; any other (an attack, a hurt, a ledge, the grapple, a grind,
// swimming, dying) ends it.
bool swing_mode(int mode) {
    switch (mode) {
        case G1_MODE_IDLE:
        case G1_MODE_RUN:
        case G1_MODE_FALL:
        case G1_MODE_JUMP:
        case G1_MODE_LAND:
        case G1_MODE_ITEM_RELEASE_WAIT:
        case G1_MODE_NO_CONTROL:  // 0x9-0xB: seen in the packs' jumps
        case G1_MODE_PUSHBACK:
        case G1_MODE_UNKNOWN_B:
            return true;
        default:
            return false;
    }
}

// Moves that turn his whole body over (the double jump's flip, the high jump: the strafe flip). The
// throw's upper body is set in the model (its root turned in the model), so it would hold his top half
// upright through them: such a move takes over from it, blending it out over kGiveWayTicks (1.2.351).
bool turns_whole_body(int state) {
    return state == G1_STATE_DOUBLE_JUMP || state == G1_STATE_HIGH_JUMP;
}
constexpr int kGiveWayTicks = 4;

// Control modes the everyday face shows in: on the ground (standing, running and strafing, landing).
bool stance_mode(int mode) {
    return mode == 0x0 || mode == 0x1 || mode == 0x5;
}

// ---- Easing ----

constexpr int kEaseInTicks = 9;    // easing in: about 0.15 s
constexpr int kEaseOutTicks = 12;  // easing out: about 0.2 s

// Moves `weight` one tick toward 1 when `on`, toward 0 when not.
void ease(float& weight, bool on) {
    weight = on ? std::min(1.0f, weight + 1.0f / kEaseInTicks) : std::max(0.0f, weight - 1.0f / kEaseOutTicks);
}

// Slow at both ends.
float smooth(float w) {
    return w * w * (3.0f - 2.0f * w);
}

// ---- The mod's state ----

bool s_trace = false;

// The throw swing.
bool s_swing_on = false;  // the throw swing is switched on
bool s_grapple_on = false;  // the grapple's fire on his upper body (grapple_quiet::kFireAnimation)
int s_ropes_seen = 0;       // grapple_quiet::ropes_started() last tick
constexpr float kClipSpeed = 1.0f;       // the clip's own speed
constexpr float kWindupSpeed = stance_throw::kWindupSpeed;  // the Stance throw's wind-up and throw
constexpr float kFirstKey = 0.0f;       // first key played
constexpr int kBlendInTicks = 3;         // ticks to blend in
constexpr float kBlendOutKeys = 4.0f;  // keys to blend out
bool s_was_thrown = false;
bool s_playing = false;
throw_pose::Play s_play;
// The playing throw's animation: its own line (strafe_throw.h, stance_throw.h).
const wrench_throw::Animation* s_anim = &stance_throw::kAnimation;
bool s_catching = false;
float s_give_way = 1.0f;  // 1 while it plays; going down to 0 while a move that turns his whole body takes over
const char* s_last_path = "off";  // for the trace: how the last tick's pose was set
float s_last_w = 0.0f;

// The Sprint animation and the everyday face.
Amounts s_amounts;              // the settings
bool s_callback_taken = false;         // its frame callback taken (connect.h)
bool s_active = false;          // any pose on now (the frame callback does its work)
bool s_face_off = false;        // the everyday face turned off for a reason (kept off when the sliders change)
bool s_sprint_on = false;       // the Sprint animation is switched on
float s_clip = 0.0f;            // how much of the Sprint animation shows, 0 to 1 (eased)
sprint_clip::RunPlace s_clip_at;  // the place in the run it shows: his last one in it, while it eases out
std::vector<sprint_clip::Change> s_clip_change;  // the animation there, joint by joint
float s_everyday = 0.0f;        // how far into the everyday face, 0 to 1 (eased)
float s_ready = 0.0f;           // how far into the Ready pose, 0 to 1 (eased)

// The left hand on a two-handed weapon (hand_hold.h).
bool s_hold_on = false;         // it is switched on
float s_hold_steady = 1.0f;     // seconds its place on the weapon is steadied over
bool s_arms_ok = false;         // his arms are the chains expected (find_parts)
float s_hold = 0.0f;            // how much of it shows, 0 to 1 (eased)
hand_hold::Frame s_grip;        // the left hand's place on the weapon: measured on his right hand
int s_grip_item = -1;           // the item it was measured with (-1: not measured yet)
float s_hold_gap = 0.0f;        // for the trace: how far the hand was from its place before the arm was bent
float s_hold_lag = 0.0f;        // ...how far the kept place is from the animation's
float s_hold_weight = 0.0f;     // ...the game's own left-hand hold, 0 to 1 (-1: no such slot)
bool s_hold_settled = false;    // ...the place was steadied this tick
// Steadying takes out the animation's small wander only: the kept place is never further than this from the
// animation's (packed units: a tenth of the model's unit, about a fourteenth of his upper arm), nor turned more.
constexpr float kHoldSlack = 0.1f * 1024.0f;
constexpr float kHoldSlackTurn = 0.15f;  // radians
bool s_hold_unread = false;     // said once: a hold animation couldn't be read

// His skeleton, for the class it was found for.
gaddr s_moby = 0;    // the hero's moby the joints were set on
gaddr s_class = 0;   // the class the parts were found for
int s_level = -1;    // the level it was found on
std::vector<int> s_upper;       // the upper body's joints (the throw swing's)
std::vector<int> s_parent;      // each joint's parent
std::vector<bool> s_face;       // the face's joints (on the head; not the head itself, not the ears)

void say(const std::string& text) {
    if (s_trace) {
        game::mod().info(text);
    }
}

// The upper body's root: its one joint whose parent isn't in it (`upper` marks the upper body).
int upper_root(const std::vector<bool>& upper) {
    for (int j : s_upper) {
        const int p = s_parent[static_cast<std::size_t>(j)];
        if (p < 0 || !upper[static_cast<std::size_t>(p)]) {
            return j;
        }
    }
    return -1;
}

// Finds the upper body and the face for the hero's class, once per class.
bool find_parts(gaddr cls) {
    if (cls == s_class) {
        return !s_upper.empty();
    }
    s_class = cls;
    s_upper.clear();
    s_face.clear();
    s_arms_ok = false;
    const std::vector<int> parent = parents(cls);
    if (parent.empty()) {
        game::mod().warn("Ratchet's skeleton isn't the one expected: the throw swing and Sprint animation are off");
        return false;
    }
    const int n = static_cast<int>(parent.size());
    s_upper = throw_pose::upper_body(parent, kEarJoint, kAnkleJoint);
    s_parent = parent;
    // His arms, for the left hand's hold: two chains off one joint.
    s_arms_ok = arm_ok(parent, kRightArm) && arm_ok(parent, kLeftArm)
                && parent[static_cast<std::size_t>(kRightArm.shoulder)] == parent[static_cast<std::size_t>(kLeftArm.shoulder)];
    if (!s_arms_ok && s_hold_on) {
        game::mod().warn("Ratchet's arms aren't the joints expected: his left hand isn't kept on the weapon");
    }
    const int head = parent[static_cast<std::size_t>(kEarJoint)];
    const std::vector<bool> on_head = head >= 0 ? throw_pose::below(parent, head)
                                                : std::vector<bool>(static_cast<std::size_t>(n), false);
    if (s_upper.empty() || s_upper.size() > OPENRAC_JOINT_OFFSETS_MAX) {
        game::mod().warn("Couldn't find Ratchet's upper body: the throw swing and Sprint animation are off");
        s_upper.clear();
        return false;
    }

    std::vector<bool> upper(static_cast<std::size_t>(n), false);
    for (int j : s_upper) {
        upper[static_cast<std::size_t>(j)] = true;
    }
    s_face.assign(static_cast<std::size_t>(n), false);
    int faces = 0;
    for (int j = 0; j < n; ++j) {
        const std::size_t u = static_cast<std::size_t>(j);
        bool ear = false;
        for (int a = j, guard = 0; a >= 0 && guard <= n; a = parent[static_cast<std::size_t>(a)], ++guard) {
            if (a >= kFirstEarJoint && a <= kLastEarJoint) {
                ear = true;
                break;
            }
        }
        s_face[u] = !ear && j != head && on_head[u];
        faces += s_face[u] ? 1 : 0;
    }

    char line[128];
    std::snprintf(line, sizeof line, "skeleton: %d joints; upper body %zu from joint %d, head %d; face %d", n, s_upper.size(),
                  upper_root(upper), head, faces);
    game::mod().info(line);
    return true;
}

// ---- Setting the joints ----

bool s_warned_set = false;
bool s_joints_on = false;  // the mod's joints may still be on him: a list was sent, or OpenRAC refused to take one off

bool set_joints(const std::vector<openrac_joint_offset>& joints) {
    const bool done = put(kThrow, joints);
    if (!done && !joints.empty() && !s_warned_set) {
        s_warned_set = true;
        game::mod().warn("OpenRAC refused to turn Ratchet's joints: the throw swing and Sprint animation can't show");
    }
    // Still on while OpenRAC holds a list: it refuses a call outside a level (a save being loaded), and what it held
    // would stay on him in the next level in the pose of that moment (1.2.662). clear_joints asks again until it is off.
    s_joints_on = held();
    return done;
}

// Takes the mod's turns off his joints (asked each tick nothing shows, until OpenRAC has taken them off).
void clear_joints() {
    if (s_joints_on) {
        set_joints({});
    }
    s_moby = 0;
}

void stop_swing(const char* why) {
    if (s_playing) {
        say(std::string("swing over: ") + why);
    }
    s_playing = false;
}

// An animation sequence's keys: their count, and the address of key `i` (0 when it can't be read).
struct Sequence {
    gaddr record = 0;
    int count = 0;
    float rate_override = 0.0f;

    gaddr key(int i, int joints) const {
        if (i < 0 || i >= count) {
            return 0;
        }
        const gaddr k = rd<std::uint32_t>(game::key_word(record, i));
        return key_ok(k, joints) ? k : 0;
    }

    float rate(int i) const {
        if (rate_override != 0.0f) {
            return rate_override;
        }
        const gaddr k = rd<std::uint32_t>(game::key_word(record, i));
        const float r = rd<float>(k);
        return r > 0.0f && r < 8.0f ? r : 1.0f;
    }
};

Sequence sequence_of(gaddr cls, int seq) {
    Sequence s;
    s.record = rd<std::uint32_t>(cls + OMNI_CLASS_SEQS + 4u * static_cast<std::uint32_t>(seq));
    if (!ok(s.record, OMNI_SEQ_FRAMES)) {
        s.record = 0;
        return s;
    }
    s.count = rd<std::uint8_t>(s.record + OMNI_SEQ_FRAME_COUNT);
    s.rate_override = rd<float>(s.record + OMNI_SEQ_RATE);
    return s;
}

bool wrench_about_to_return() {
    const gaddr wrench = rd<gaddr>(game::hero_at(OMNI_HERO_ITEM_MOBY));
    return ok(wrench, OMNI_MOBY_STATE + 1) && rd<std::uint8_t>(wrench + OMNI_MOBY_STATE) == kWrenchReturning
           && rd<std::int32_t>(game::hero_at(OMNI_HERO_ANIM_QUEUED)) == 2
           && rd<std::int32_t>(game::hero_at(OMNI_HERO_ANIM_QUEUED_FRAME)) == kThrowCatch;
}

// What shows this tick besides the throw, each 0 to 1 (already eased).
struct Layers {
    float face = 0.0f;         // the everyday face (times its slider)
    float sprint_clip = 0.0f;  // the Sprint animation's share
    float crouch = 0.0f;       // the Ready pose: all of him toward the vanilla crouch (times its slider)

    bool any() const {
        return face > 0.0f || sprint_clip > 0.0f || crouch > 0.0f;
    }
};

// Where he is in the run (sequence 4), or a place with no keys (count 0) when he plays another animation. While the run
// blends in from another, it waits at the key it starts from.
sprint_clip::RunPlace run_place(gaddr moby, gaddr cls, int joints) {
    sprint_clip::RunPlace at;
    const int sequence = rd<std::uint8_t>(moby + OMNI_MOBY_SEQ);
    const bool blending_in = sequence == OMNI_SEQ_BLENDING;
    if (rd<std::uint8_t>(moby + OMNI_MOBY_PREV_SEQ) != OMNI_SEQ_RUN || (sequence != OMNI_SEQ_RUN && !blending_in)) {
        return at;
    }
    const Sequence run = sequence_of(cls, OMNI_SEQ_RUN);
    const int now = rd<std::uint8_t>(moby + OMNI_MOBY_FRAME), next = rd<std::uint8_t>(moby + OMNI_MOBY_NEXT);
    const int key = blending_in ? next : now;
    if (run.count < 2 || key >= run.count) {
        return at;
    }
    const float t = rd<float>(moby + OMNI_MOBY_ANIM_TIME);
    const int after = (key + 1) % run.count;
    at.a = run.key(key, joints);
    at.b = run.key(after, joints);
    if (at.a == 0 || at.b == 0) {
        return at;
    }
    at.key = key;
    at.between = !blending_in && next == after && t > 0.0f && t <= 1.0f ? t : 0.0f;
    at.count = run.count;
    return at;
}

// Moves the throw swing on by one tick (`key`: the key it shows now).
void advance_swing(const Sequence& swing, int key) {
    // Its wind-up and throw (up to the waiting loop) kWindupSpeed times as fast, as the standing
    // throw's (stance_throw.cpp), and its catch by its slider; every key still shows. The waiting loop
    // loops while the wrench flies.
    const int first = s_anim->loop_first, last = s_anim->loop_last;
    if (!s_anim->waits_for_catch) {  // its own speed; its loop while `holds` says so, then on to its end
        throw_pose::step(s_play, swing.rate(key), kClipSpeed);
        if (!s_catching && (last < first || last > swing.count - 1 || (s_anim->holds != nullptr && !s_anim->holds()))) {
            s_catching = true;  // out of the loop
        }
        if (!s_catching && s_play.frame >= static_cast<float>(last) + 1.0f) {
            s_play.frame -= static_cast<float>(last + 1 - first);
        }
        return;
    }
    const float speed = kClipSpeed * (s_catching ? s_amounts.catch_speed : s_play.frame < first ? kWindupSpeed : 1.0f);
    throw_pose::step(s_play, swing.rate(key), speed);
    if (!s_catching && s_play.frame >= static_cast<float>(last) + 1.0f) {
        s_play.frame -= static_cast<float>(last + 1 - first);
    }
}

// ---- The left hand on a two-handed weapon (hand_hold.h) ----

// Whether the Ready pose shows this tick (owner, 1.2.663): Ready held (the tag StanceMoves) while he stands still on
// plain ground, in strafing mode too (1.2.664). Not moving, not on ice or other slippery ground, not on
// Magneboots ground (where Ready still crouches), not in first person, the crouch throw or a scene.
bool ready_stands(int mode, int state) {
    return s_amounts.ready_pose > 0.0f && mode == 0x0 && tags::has(tags::Tag::StanceMoves)
           && !tags::has(tags::Tag::InQuickSelect) && !game::in_scene()
           && state != G1_STATE_LOOK && state != G1_STATE_CROUCH_SWING && state != G1_STATE_LOOK_RELEASE_WAIT
           && rd<std::uint8_t>(game::hero_at(OMNI_HERO_ON_ICE)) == 0 && rd<std::uint8_t>(game::hero_at(OMNI_HERO_ON_SLIP)) == 0
           && rd<std::int16_t>(game::hero_at(OMNI_HERO_UNK308)) != 1;
}

// Whether his left hand belongs on what he holds now: an item the game holds in both hands, out, ready and drawn,
// while he stands, walks or runs in play. (A jump, an attack, a hurt: the game's own arms.)
bool hold_wanted(gaddr cls, int mode) {
    if (!s_hold_on || (mode != G1_MODE_IDLE && mode != G1_MODE_RUN) || game::in_scene()) {
        return false;
    }
    if (rd<std::uint8_t>(game::hero_at(OMNI_HERO_ITEM_HANDS)) != G1_ITEM_HANDS_BOTH
        || rd<std::uint8_t>(game::hero_at(OMNI_HERO_ITEM_HIDDEN)) != 0 || rd<std::uint8_t>(game::hero_at(OMNI_HERO_HIDDEN)) != 0
        || rd<std::int32_t>(game::hero_at(OMNI_HERO_ITEM_STATE)) != G1_ITEM_READY) {
        return false;
    }
    return find_parts(cls) && s_arms_ok;
}

// An arm's five joints (ArmJoints' order): as the game draws them, and as they show with the mod's poses over that.
struct ArmPose {
    JointPose game[5], shown[5];
};

// Which of an arm's joints `j` is (0 the shoulder to 4 the hand), or -1.
int arm_place(const ArmJoints& arm, int j) {
    const int joints[5] = {arm.shoulder, arm.upper, arm.elbow, arm.fore, arm.hand};
    for (int i = 0; i < 5; ++i) {
        if (joints[i] == j) {
            return i;
        }
    }
    return -1;
}

// The hand of an arm's five joints, in the frame of the joint both shoulders hang on.
hand_hold::Frame hand_frame(const JointPose* arm) {
    hand_hold::Frame f;
    for (int i = 0; i < 5; ++i) {
        f = hand_hold::under(f, arm[i].turn, arm[i].position);
    }
    return f;
}

// The hold's step, after every other pose: the place of his left hand on the weapon moves toward where the game's own
// animation has it (while `tracks`), and `share` of the way his left arm is bent to it from where the poses left it.
// Its three joints' entries in `out` are replaced.
void hold_left_hand(const ArmPose& right, const ArmPose& left, float share, bool tracks, std::vector<openrac_joint_offset>& out) {
    using namespace hand_hold;
    const Frame now = within(hand_frame(right.game), hand_frame(left.game));
    const int item = rd<std::int32_t>(game::hero_at(OMNI_HERO_ITEM_ID));
    if (item != s_grip_item) {
        s_grip = now;  // another item: its own place, at once
        s_grip_item = item;
    } else if (tracks) {
        // Steadied only while nothing is changing his pose: the game's own hold of the left hand fully in (it eases in
        // as he takes the item out and gives way while he fires), and no animation of his blending in. Otherwise the
        // place is the animation's own, so the hand comes to the weapon as the game brings it (1.2.660). And however
        // that is judged, the kept place never trails the animation's by more than the slack (1.2.661).
        const gaddr slot = rd<gaddr>(game::hero_at(OMNI_HERO_HAND_SLOTS + 4));
        const gaddr moby = rd<gaddr>(game::hero_at(OMNI_HERO_MOBY));
        s_hold_weight = ok(slot, OMNI_ANIM_SLOT_SIZE) ? rd<float>(slot + OMNI_ANIM_SLOT_WEIGHT) : -1.0f;
        s_hold_settled = s_hold_weight >= 1.0f && rd<std::uint8_t>(slot + OMNI_ANIM_SLOT_BLENDING) == 0
                         && rd<std::int16_t>(slot + OMNI_ANIM_SLOT_SEQ_CHANGED) == 0
                         && rd<std::uint8_t>(moby + OMNI_MOBY_SEQ) != OMNI_SEQ_BLENDING;
        s_grip = steadied(s_grip, now, game::read_tick().ft, s_hold_settled ? s_hold_steady : 0.0f, kHoldSlack, kHoldSlackTurn);
    }
    s_hold_lag = apart(s_grip, now) / 1024.0f;
    s_hold_gap = 0.0f;
    if (!(share > 0.0f)) {
        return;
    }
    const Frame target = out_of(hand_frame(right.shown), s_grip);
    s_hold_gap = length(sub(hand_frame(left.shown).place, target.place)) / 1024.0f;
    Arm arm;
    arm.shoulder = under(Frame{}, left.shown[0].turn, left.shown[0].position);
    arm.upper = left.shown[1].turn;
    arm.upper_at = left.shown[1].position;
    arm.elbow = left.shown[2].turn;
    arm.elbow_at = left.shown[2].position;
    arm.fore = left.shown[3].turn;
    arm.fore_at = left.shown[3].position;
    arm.hand = left.shown[4].turn;
    arm.hand_at = left.shown[4].position;
    const Solved bent = solve(arm, target);
    const int places[3] = {1, 2, 4};
    const int joints[3] = {kLeftArm.upper, kLeftArm.elbow, kLeftArm.hand};
    const Quat turns[3] = {bent.upper, bent.elbow, bent.hand};
    for (int k = 0; k < 3; ++k) {
        const JointPose &game = left.game[places[k]], &shown = left.shown[places[k]];
        const openrac_joint_offset o =
            offset(joints[k], game.turn, throw_pose::nlerp(shown.turn, turns[k], share), game.position, shown.position);
        const bool none = std::fabs(o.rotation[3]) > 0.9999995f
                          && std::fabs(o.translation[0]) + std::fabs(o.translation[1]) + std::fabs(o.translation[2]) < 1e-7f;
        const auto same = std::find_if(out.begin(), out.end(),
                                       [&](const openrac_joint_offset& a) { return a.joint == o.joint; });
        if (same == out.end()) {
            if (!none) {
                out.push_back(o);
            }
        } else if (none) {
            out.erase(same);
        } else {
            *same = o;
        }
    }
}

// One tick of his pose: his own, the everyday face and the Sprint animation over it, the throw on the upper body
// while it plays, and last his left hand's hold on a two-handed weapon (`hold_share` of it; `hold_tracks`: its place
// on the weapon follows the game's animation this tick).
void pose_tick(gaddr moby, Layers layers, float hold_share, bool hold_tracks) {
    const bool holding = hold_share > 0.0f || hold_tracks;
    const gaddr cls = rd<std::uint32_t>(moby + OMNI_MOBY_CLASS);
    const int joints = rd<std::uint8_t>(cls + OMNI_CLASS_JOINTS);
    const gaddr common = rd<std::uint32_t>(cls + OMNI_CLASS_COMMON);

    // The swing's keys this tick, while it plays.
    Sequence swing;
    gaddr ka = 0, kb = 0;
    float f = 0.0f, end = 0.0f;
    int i = 0;
    if (s_playing) {
        swing = sequence_of(cls, s_anim->seq);
        const float last = static_cast<float>(swing.count - 1);
        end = last;
        // While it loops (its loop may end on its last key, as the grapple fire's 10-14 may), it never ends.
        const bool looping = !s_catching && s_anim->loop_first <= s_anim->loop_last && s_anim->loop_last <= swing.count - 1;
        if (swing.record == 0 || swing.count < 2 || (s_play.frame >= end && !looping)) {
            stop_swing("done");
        } else {
            i = static_cast<int>(s_play.frame);
            f = s_play.frame - static_cast<float>(i);
            ka = swing.key(i, joints);
            const bool wrap = !s_catching && i == s_anim->loop_last && s_anim->loop_first <= s_anim->loop_last;
            kb = swing.key(wrap ? s_anim->loop_first : std::min(i + 1, swing.count - 1), joints);
            if (ka == 0 || kb == 0) {
                stop_swing("a key couldn't be read");
            }
        }
    }
    s_last_w = 0.0f;
    s_last_path = "off";
    s_hold_gap = 0.0f;
    if (!s_playing && !layers.any() && !holding) {
        clear_joints();
        return;
    }

    const float fade_out = !s_catching ? 0.0f : kBlendOutKeys;  // not while it loops
    const float w = s_playing ? throw_pose::weight(s_play, end, kBlendInTicks, fade_out) * s_give_way : 0.0f;
    s_last_w = w;
    s_last_path = s_playing ? s_anim->path : layers.any() ? "pose" : "hand";
    // His own pose now: the moby's two keys and their blend.
    gaddr own_a = rd<std::uint32_t>(moby + OMNI_MOBY_FRAME_DATA);
    gaddr own_b = rd<std::uint32_t>(moby + OMNI_MOBY_NEXT_DATA);
    float own_t = rd<float>(moby + OMNI_MOBY_ANIM_TIME);
    if (!key_ok(own_a, joints)) {
        own_a = own_b;
        own_t = 0.0f;
    }
    if (!key_ok(own_b, joints) || !(own_t > 0.0f && own_t <= 1.0f)) {
        own_b = 0;
        own_t = 0.0f;
    }
    if (own_a == 0) {
        stop_swing("a key couldn't be read");
        clear_joints();
        return;
    }

    const bool moving_throw = s_playing;
    const float under_throw = 1.0f - w;  // what the upper body keeps of the rest while the throw plays

    // The crouch's key, for the everyday face and the Ready pose.
    gaddr crouch = 0;
    if (layers.face > 0.0f || layers.crouch > 0.0f) {
        const Sequence c = sequence_of(cls, kCrouchSeq);
        crouch = c.key(std::min(kCrouchKey, c.count - 1), joints);
    }

    // Every joint's own turn, and the turn it should have, in the game's form (the throw is put on the
    // upper body further down).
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
        want[static_cast<std::size_t>(j)] = q;
    }

    // The Sprint animation's share of each joint: all of him. The upper body gives way to the throw swing.
    const bool clip_shows = layers.sprint_clip > 0.0f && static_cast<int>(s_clip_change.size()) == n;
    const auto clip_share = [&](std::size_t j) {
        const float share = clip_shows ? layers.sprint_clip : 0.0f;
        return upper[j] ? share * under_throw : share;
    };
    // The everyday face: the face's joints turned toward the crouch's.
    const auto face_share = [&](std::size_t j) { return crouch != 0 && s_face[j] ? layers.face : 0.0f; };
    for (int j = 0; j < n; ++j) {
        const std::size_t u = static_cast<std::size_t>(j);
        if (const float share = face_share(u); share > 0.0f) {
            want[u] = throw_pose::nlerp(want[u], key_quat(crouch, j), share);
        }
    }

    std::vector<openrac_joint_offset> out;
    out.reserve(static_cast<std::size_t>(n));
    // A moving throw plays the vanilla throw on the whole upper body (spine, chest, neck, head,
    // arms) while the legs keep his walk or run. The clip's joint turns are each relative to the
    // joint below, and the clip's hips are not the run's, so its upper body's root is set to the
    // turn it has in the model in the clip itself: the upper body sits as in the standing throw,
    // whatever the run's hips are doing. Its place still rides with the hips (the steps' bob).
    const int root = moving_throw ? upper_root(upper) : -1;
    std::vector<bool> under_root(own.size(), false);
    std::vector<int> root_line;  // the upper body's root's parent down to the skeleton's root
    Quat clip_root_world{};      // the upper body's root's turn in the model in the throw clip
    if (root > 0) {
        for (int a = s_parent[static_cast<std::size_t>(root)], guard = 0; a >= 0 && guard <= n;
             a = s_parent[static_cast<std::size_t>(a)], ++guard) {
            under_root[static_cast<std::size_t>(a)] = true;
            root_line.push_back(a);
        }
        for (auto it = root_line.rbegin(); it != root_line.rend(); ++it) {
            const Quat clip = throw_pose::nlerp(key_quat(ka, *it), key_quat(kb, *it), f);
            clip_root_world = throw_pose::mul(clip_root_world, throw_pose::conj(clip));
        }
        const Quat clip = throw_pose::nlerp(key_quat(ka, root), key_quat(kb, root), f);
        clip_root_world = throw_pose::mul(clip_root_world, throw_pose::conj(clip));
    }
    std::vector<bool> corrected(own.size());
    for (int j = 0; j < n; ++j) {
        const std::size_t u = static_cast<std::size_t>(j);
        corrected[u] = moving_throw && (upper[u] || under_root[u]);
    }
    // What the game draws, where it is needed: under the throw, and both arms for the left hand's hold.
    std::vector<bool> read = corrected;
    if (holding) {
        for (const ArmJoints* arm : {&kRightArm, &kLeftArm}) {
            for (int j : {arm->shoulder, arm->upper, arm->elbow, arm->fore, arm->hand}) {
                read[static_cast<std::size_t>(j)] = true;
            }
        }
    }
    bool all_read = true;
    const auto drawn = moving_throw || holding ? rendered_joints(moby, common, own, own_a, own_b, own_t, read, &all_read)
                                               : std::vector<JointPose>{};
    ArmPose right_arm, left_arm;
    for (int j = 0; j < n; ++j) {
        const std::size_t u = static_cast<std::size_t>(j);
        const float share = face_share(u);
        // His own move, then the face's (the throw's places ride with his gait).
        const Vec3 rest = rest_trans(common, j);
        Vec3 own_tr = key_trans(own_a, j, rest);
        if (own_b != 0) {
            own_tr = throw_pose::lerp(own_tr, key_trans(own_b, j, rest), own_t);
        }
        Vec3 to = own_tr;
        if (share > 0.0f) {
            to = throw_pose::lerp(to, key_trans(crouch, j, rest), share);
        }
        // The Sprint animation over it: at its full share, it alone.
        if (const float blend = clip_share(u); blend > 0.0f) {
            const sprint_clip::Change& c = s_clip_change[u];
            want[u] = throw_pose::nlerp(want[u], throw_pose::mul(own[u], c.turn), blend);
            to = throw_pose::lerp(to, Vec3{own_tr.x + c.move.x, own_tr.y + c.move.y, own_tr.z + c.move.z}, blend);
        }
        // The Ready pose over those: all of him toward the crouch. A throw keeps it under itself.
        if (crouch != 0 && layers.crouch > 0.0f) {
            want[u] = throw_pose::nlerp(want[u], key_quat(crouch, j), layers.crouch);
            to = throw_pose::lerp(to, key_trans(crouch, j, rest), layers.crouch);
        }
        Quat own_q = own[u];
        if (moving_throw && corrected[u] && !drawn.empty()) {
            // Start from what shows without the throw (the port's own layers included), so the
            // throw fades in from it and, at its full share, none of the idle or run layers bleed
            // into the upper body. The hips' line below the upper body is read back from this.
            want[u] = throw_pose::mul(drawn[u].turn, throw_pose::delta(own_q, want[u]));
            to = Vec3{drawn[u].position.x + (to.x - own_tr.x), drawn[u].position.y + (to.y - own_tr.y),
                      drawn[u].position.z + (to.z - own_tr.z)};
            own_q = drawn[u].turn;
            own_tr = drawn[u].position;
        }
        // The moving throw on the upper body (its turns only: the places ride with his gait).
        const float throw_share = moving_throw && upper[u] ? w : 0.0f;
        if (throw_share > 0.0f) {
            Quat swing_q = throw_pose::nlerp(key_quat(ka, j), key_quat(kb, j), f);
            if (j == root) {
                // The upper body's root takes the clip's turn in the model over the hips as shown.
                Quat hips_world{};
                for (auto it = root_line.rbegin(); it != root_line.rend(); ++it) {
                    hips_world = throw_pose::mul(hips_world, throw_pose::conj(want[static_cast<std::size_t>(*it)]));
                }
                swing_q = throw_pose::keep_world(hips_world, clip_root_world);
            }
            want[u] = throw_pose::nlerp(want[u], swing_q, throw_share);
        }
        // His arms as they show so far, for the left hand's hold: the mod's change comes after what the game draws.
        if (holding) {
            const std::pair<const ArmJoints*, ArmPose*> arms[2] = {{&kRightArm, &right_arm}, {&kLeftArm, &left_arm}};
            for (const auto& [arm, pose] : arms) {
                if (const int at = arm_place(*arm, j); at >= 0) {
                    pose->game[at] = drawn[u];
                    pose->shown[at] = {hand_hold::unit(throw_pose::mul(drawn[u].turn, throw_pose::delta(own_q, want[u]))),
                                       Vec3{drawn[u].position.x + (to.x - own_tr.x), drawn[u].position.y + (to.y - own_tr.y),
                                            drawn[u].position.z + (to.z - own_tr.z)}};
                }
            }
        }
        // The turn and the move that take his own pose to the one it should have.
        const openrac_joint_offset o = offset(j, own_q, want[u], own_tr, to);
        const Vec3 t{to.x - own_tr.x, to.y - own_tr.y, to.z - own_tr.z};
        // A joint left as it is needs no entry.
        if (std::fabs(o.rotation[3]) > 0.9999995f && std::fabs(t.x) + std::fabs(t.y) + std::fabs(t.z) < 1e-4f) {
            continue;
        }
        out.push_back(o);
    }
    // Last, his left hand's hold: only on a pose that is what the game draws.
    if (holding && all_read) {
        hold_left_hand(right_arm, left_arm, hold_share, hold_tracks, out);
    } else if (holding && !s_hold_unread) {
        s_hold_unread = true;
        say("left hand: a hold animation couldn't be read, so his arm is left as it is");
    }
    if (out.size() > OPENRAC_JOINT_OFFSETS_MAX) {
        out.resize(OPENRAC_JOINT_OFFSETS_MAX);
    }
    if (!set_joints(out)) {
        stop_swing("OpenRAC refused the joints");
        s_sprint_on = false;
        s_clip = 0.0f;
        s_hold_on = false;
        s_hold = 0.0f;
        s_amounts.everyday_face = 0.0f;
        s_amounts.ready_pose = 0.0f;
        s_face_off = true;
        s_everyday = s_ready = 0.0f;
        return;
    }
    s_moby = moby;
    if (s_playing) {
        advance_swing(swing, i);
    }
}

// An upper-body clip starts at `key`: the one way every line begins (a throw, the grapple's fire).
void start_clip(const wrench_throw::Animation* anim, float key) {
    s_playing = true;
    s_play = throw_pose::Play{key, 0};
    s_anim = anim;
    s_catching = false;
    s_give_way = 1.0f;
}

// Each game tick.
// The upper-body clip's starts and stops for this tick (the throw swing, the grapple's fire).
//
// The throw swing: a new throw of the mod's (each its own animation line: the Stance throw's unless
// standing still, the Strafe throw's), other than the crouch throw (its own animation) or in first
// person. A standing Stance + Wrench is the game's own crouch throw (stance_throw.cpp), so it plays
// nothing here. A class whose clip has no catch plays nothing.
void swing_starts_and_stops(gaddr cls, int state, int mode, bool thrown) {
    const wrench_throw::Animation* asked = stance_throw::this_tick() == stance_throw::Pose::upper_body ? &stance_throw::kAnimation
                                           : strafe_throw::this_tick()                                ? &strafe_throw::kAnimation
                                                                                                      : nullptr;
    if (s_swing_on && thrown && !s_was_thrown && asked != nullptr && rd<std::int32_t>(game::hero_at(OMNI_HERO_ITEM_ID)) == G1_ITEM_WRENCH
        && state != G1_STATE_CROUCH_SWING && state != G1_STATE_LOOK && state != G1_STATE_LOOK_RELEASE_WAIT && swing_mode(mode)
        && find_parts(cls) && sequence_of(cls, asked->seq).count > kThrowCatch + 1) {
        start_clip(asked, kFirstKey);
        const int clip_keys = sequence_of(cls, s_anim->seq).count;
        say("throw seen: swing starts (" + std::string(s_anim->label)
            + ", " + std::to_string(clip_keys) + " keys, played to key "
            + std::to_string(clip_keys - 1) + ")");
    }
    s_was_thrown = thrown;
    // The grapple's fire (grapple_quiet.h): a new rope started, he in a move the swing plays over.
    const int ropes = grapple_quiet::ropes_started();
    if (s_grapple_on && ropes != s_ropes_seen && swing_mode(mode) && find_parts(cls)
        && sequence_of(cls, grapple_quiet::kFireAnimation.seq).count >= 2) {
        start_clip(&grapple_quiet::kFireAnimation, kFirstKey);
        const int clip_keys = sequence_of(cls, s_anim->seq).count;
        say("grapple fired: upper body plays (" + std::string(s_anim->label) + ", " + std::to_string(clip_keys) + " keys)");
    }
    s_ropes_seen = ropes;
    if (s_playing && (!swing_mode(mode) || state == G1_STATE_CROUCH_SWING)) {
        stop_swing("another move took over");
    }
    if (s_playing && (s_give_way < 1.0f || turns_whole_body(state))) {
        if (s_give_way == 1.0f) {
            char line[96];
            std::snprintf(line, sizeof line, "swing gives way: a jump that turns his whole body (state 0x%x)",
                          static_cast<unsigned>(state));
            say(line);
        }
        s_give_way -= 1.0f / static_cast<float>(kGiveWayTicks);
        if (s_give_way <= 0.0f) {
            stop_swing("a jump that turns his whole body took over");
        }
    }
    if (s_playing && s_anim->waits_for_catch) {
        if (rd<std::int32_t>(game::hero_at(OMNI_HERO_ITEM_ID)) != 8) {
            stop_swing("the wrench was put away");
        } else if (!s_catching && (!thrown || wrench_about_to_return())) {
            s_play.frame = static_cast<float>(kThrowCatch);
            s_catching = true;
        }
    }
}

// How much of each layer shows this tick, from the eased switches.
Layers layer_weights() {
    Layers l;
    l.sprint_clip = smooth(s_clip);
    l.face = smooth(s_everyday) * s_amounts.everyday_face;
    l.crouch = smooth(s_ready) * s_amounts.ready_pose;
    return l;
}

void tick() {
    const gaddr moby = rd<std::uint32_t>(game::hero_at(OMNI_HERO_MOBY));
    if (game::mod().loaded_level() < 0 || moby == 0 || rd<std::uint8_t>(game::hero_at(OMNI_HERO_VEHICLE_MODE)) != 0) {
        stop_swing("out of play");
        clear_joints();
        s_was_thrown = false;
        s_everyday = s_clip = s_hold = s_ready = 0.0f;
        s_grip_item = -1;
        return;
    }
    if (s_moby != 0 && moby != s_moby) {
        stop_swing("moby changed");
        clear_joints();
    }

    // Frame callbacks can still run when the hero update is frozen. Keep the last pose until
    // the wheel closes instead of blending the Sprint animation in or out on the frozen hero.
    if (s_amounts.sprint && (tags::has(tags::Tag::InQuickSelect)
        || game::in_scene())) {
        return;
    }

    const int state = rd<std::int32_t>(game::hero_at(OMNI_HERO_STATE));
    const int mode = rd<std::int32_t>(game::hero_at(OMNI_HERO_CONTROL_MODE));
    const bool thrown = rd<std::uint8_t>(game::hero_at(OMNI_HERO_ITEM_THROWN)) != 0;
    const gaddr cls = rd<std::uint32_t>(moby + OMNI_MOBY_CLASS);

    // A new level: what was worked out from his class is read afresh, since the new level's class can
    // sit at the same address.
    if (const int level = game::mod().loaded_level(); level != s_level) {
        s_level = level;
        s_class = 0;
    }

    swing_starts_and_stops(cls, state, mode, thrown);
    // The Sprint animation: while he sprints (the tag SprintMoves, game.cpp: the one rule for when Ready shows
    // anything) in the run. Anywhere else, Ready shows nothing.
    const bool sprinting = s_sprint_on && tags::has(tags::Tag::SprintMoves);
    sprint_clip::RunPlace run;
    if ((sprinting || s_clip > 0.0f) && ok(cls, OMNI_CLASS_SEQS)) {
        run = run_place(moby, cls, rd<std::uint8_t>(cls + OMNI_CLASS_JOINTS));
    }
    const float clip_before = s_clip;
    ease(s_clip, sprinting && run.count > 0);
    if (run.count > 0) {
        s_clip_at = run;
    }
    if (s_clip > 0.0f && (!find_parts(cls)
                          || !sprint_clip::sample(s_clip_at, rd<gaddr>(cls + OMNI_CLASS_COMMON), static_cast<int>(s_parent.size()), s_clip_change))) {
        s_clip = 0.0f;
    }
    if (s_clip > 0.0f && clip_before == 0.0f) {
        say(std::string("Ready sprint: the Sprint animation starts (") + sprint_clip::source() + "), at the run's key " + std::to_string(s_clip_at.key));
    } else if (s_clip == 0.0f && clip_before > 0.0f) {
        say("Ready sprint: the Sprint animation is over");
    }

    // The everyday face: standing, walking or running, outside scenes.
    const bool everyday = s_amounts.everyday_face > 0.0f && stance_mode(mode)
                          && !game::in_scene();
    const float everyday_before = s_everyday;
    ease(s_everyday, everyday);
    if (s_everyday > 0.0f && everyday_before == 0.0f && !find_parts(cls)) {
        s_amounts.everyday_face = 0.0f;
        s_face_off = true;
        s_everyday = 0.0f;
    }

    // The Ready pose: standing still with Ready held.
    const float ready_before = s_ready;
    ease(s_ready, ready_stands(mode, state));
    if (s_ready > 0.0f && ready_before == 0.0f) {
        if (find_parts(cls)) {
            say("Ready pose: on (standing still with Ready held)");
        } else {
            s_ready = 0.0f;
        }
    } else if (s_ready == 0.0f && ready_before > 0.0f) {
        say("Ready pose: off");
    }

    // The left hand's hold on a two-handed weapon.
    const bool hold = hold_wanted(cls, mode);
    const float hold_before = s_hold;
    ease(s_hold, hold);
    if (s_hold > 0.0f && hold_before == 0.0f) {
        say("left hand: kept on the weapon (item " + std::to_string(rd<std::int32_t>(game::hero_at(OMNI_HERO_ITEM_ID))) + ")");
    } else if (s_hold == 0.0f && hold_before > 0.0f) {
        say("left hand: let go");
    }

    if (!s_playing && s_everyday <= 0.0f && s_clip <= 0.0f && s_hold <= 0.0f && s_ready <= 0.0f) {
        clear_joints();
        return;
    }
    pose_tick(moby, layer_weights(), smooth(s_hold), hold);
}

}  // namespace

std::string trace_note() {
    char buf[260];
    std::snprintf(buf, sizeof buf, " | pose %s w %.2f key %.1f%s sprint %.2f ready %.2f hand %.2f off %.3f", s_last_path,
                  static_cast<double>(s_last_w), static_cast<double>(s_play.frame), s_catching ? " catch" : "",
                  static_cast<double>(s_clip), static_cast<double>(s_ready), static_cast<double>(s_hold), static_cast<double>(s_hold_gap));
    if (s_hold > 0.0f) {  // the hold's own numbers: the kept place's lag, the game's own hold, steadied or not
        const std::size_t at = std::strlen(buf);
        std::snprintf(buf + at, sizeof buf - at, " lag %.3f game %.2f %s", static_cast<double>(s_hold_lag),
                      static_cast<double>(s_hold_weight), s_hold_settled ? "steady" : "follow");
    }
    return buf;
}

namespace {
// The settings (load, first or again): what is on now.
void configure(bool swing, bool grapple, const Amounts& amounts, bool trace) {
    s_trace = trace;
    s_swing_on = swing;
    s_grapple_on = grapple;
    s_amounts = amounts;
    if (s_face_off) {
        s_amounts.everyday_face = 0.0f;  // turned off for a reason (OpenRAC refused the joints, no face found)
    }
    s_sprint_on = s_amounts.sprint && s_amounts.sprint_clip;
    s_hold_on = s_amounts.hand_hold;
    s_hold_steady = s_amounts.hand_steady;
    s_active = s_callback_taken
               && (swing || grapple || s_amounts.everyday_face > 0.0f || s_sprint_on || s_hold_on || s_amounts.ready_pose > 0.0f);
}
}  // namespace

void load(openrac::Mod& mod, bool swing, bool grapple, const Amounts& amounts, bool trace) {
    if (!connect::first()) {
        // A setting changed while playing (connect.h): the new amounts; what it learnt (the skeleton's parts) stays.
        configure(swing, grapple, amounts, trace);
        return;
    }
    s_callback_taken = false;
    s_active = false;
    s_face_off = false;

    // Joint turns came with mod interface 1.12: an older OpenRAC plays the game's throw as it is.
    if (mod.api().api_minor < 12) {
        if (swing || grapple || amounts.everyday_face > 0.0f || amounts.sprint || amounts.hand_hold || amounts.ready_pose > 0.0f) {
            mod.warn("This OpenRAC is too old for the throw swing, Sprint animation, left hand's hold and crouch face (mod "
                     "interface 1.12 or later): they are off");
        }
        return;
    }

    s_ropes_seen = grapple_quiet::ropes_started();
    s_was_thrown = false;
    s_playing = false;
    s_anim = &stance_throw::kAnimation;
    s_catching = false;
    s_everyday = s_clip = s_hold = s_ready = 0.0f;
    s_grip_item = -1;
    s_hold_unread = false;
    s_level = -1;
    s_moby = 0;
    s_warned_set = false;
    s_joints_on = false;
    s_class = 0;
    s_upper.clear();
    s_face.clear();

    sprint_clip::load(mod);

    // Taken whatever the settings (connect.h); with everything off it lets go of the joints and waits.
    mod.on_frame([] {
        if (!s_active) {
            stop_swing("off");
            clear_joints();
            s_was_thrown = false;
            s_everyday = s_clip = s_hold = s_ready = 0.0f;
            s_grip_item = -1;
            return;
        }
        tick();
    });
    s_callback_taken = true;
    configure(swing, grapple, amounts, trace);
}

}  // namespace omni_controls::rac1::throw_swing
