// SPDX-License-Identifier: GPL-3.0-or-later
//
// Ratchet's body poses (throw_swing.h): the throw swing, the Stance pose and the everyday
// crouch face. All three turn his joints with hero_set_joints, in one list.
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
// The Ready pose: while Ready is held on the ground (Crouch "Pack jump" or "Ready"),
// part of the game's crouch is blended onto him without stopping him. Each part has its own slider,
// how far toward the full crouch pose it goes (0% none, 100% all of it):
//   body       the line from the waist up to the neck (the spine and neck): the crouch's bend
//              from standing layered on his own spine movement, so the run's torso twist (which
//              carries the arms' swing) carries on;
//   head       how much the head follows his shoulders: 100% fixed to his chest (tilting,
//   follows    swaying and turning with it), 0% independent (its own animation's, steadied and
//   shoulders  looking ahead);
//   left arm,  the two arms (the two biggest branches off the body line; told apart by which side
//   right arm  of his model they're on in his standing idle): the crouch's change from standing is
//              layered on his own arm movement, so they still swing when he runs;
//   face       the face joints (on the head, not the ears): turned toward the crouch's face;
//   legs       the rest (hips, legs, tail): toward the crouch's, only while he stands still; when
//              he moves they ease back to his own walk and run;
//   ears       both ears together: the droop of his low-health idle, layered on their own
//              animation (so they still move: wind through his fur); and the perk (the same
//              change turned the other way, ears up: an approximation of the pricked ears the
//              game's heavy-weapon holding animation gives, which isn't loaded for other items).
// The ears keep their own animation. It eases in and out with Stance, and gives way to the throw swing
// on the upper body while the swing plays. A picture only: nothing about his movement changes.
//
// The sprint ("Ready sprint: Sprint animation"): while he runs with Ready held (the Ready sprint), the Sprint animation
// (sprint_clip.h) is laid over his run at the same point of the step: at its full share he shows that animation. It is a
// whole pose, so the Ready pose's parts give way to it while it shows; with the Ready pose off only its arms play. Out of
// the run (walking, strafing) and with the setting off, the sprint is worked out from what he plays, as it was until 1.2.622:
//
// The sprint's movement ("Ready sprint: arm swing" and "Ready sprint: chest twist" sliders, 0-200%):
// while he runs with Stance held (the Stance sprint), his arms' swing and his chest's twist are multiplied,
// each about the middle of the run cycle he is playing (the average of its keys), so the swing
// grows without changing where his arms rest. The chest twist is the turn about his up axis of the
// upper body's root (spine, shoulders, arms and head ride along with it). And each arm can take the
// ice skate's wide stance ("Ready sprint: skate left / right arm"), layered on the run's arms. Eased
// in and out.
//
// The everyday face ("Everyday crouch face" slider): the crouch's face, all the time while he
// stands, walks or runs (eased off in jumps, attacks, scenes...). With Stance held the face shows
// whichever of the two amounts is higher: they never add up.
//
// The key format (a 0x10-byte header, then a quaternion of four s16 per joint, then translation
// records), the class's parent words and rest translations are as OpenRAC's port reads them
// (port/scene/moby_pose.cpp).
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "rac1/throw_swing.h"

#include "openrac/mod.hpp"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/connect.h"
#include "rac1/grapple_quiet.h"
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
// sequence). The crouch pose used here is a key in the middle of that hold.
constexpr int kCrouchSeq = 0xD;
constexpr int kCrouchKey = 10;

// The ice-skate sequence supplies the animated pose for the sprint's arm layers.
constexpr int kSkateSeq = 0x37;

// His low-health idle (hero_idle_sequence gives sequence 0x54 when his health is 1): his ears
// droop. The ears' layer is its change from the standing idle, at the key in its middle.
constexpr int kLowHealthSeq = 0x54;

// His standing idle (sequence 0, hero_idle_sequence's usual answer), at its first key: the
// layers are the crouch's (and the low-health ears') change from this. (The crouch's own first key is already
// crouched.)
constexpr int kIdleSeq = 0;
constexpr int kIdleKey = 0;

// Ratchet's ear joints (each ear's chain): only the ears' droop layer touches them.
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

// Control modes the crouch stance and the everyday face show in: on the ground (standing, running
// and strafing, landing).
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

// The Stance pose and the everyday face.
bool s_stance_on = false;       // the stance is switched on
Amounts s_amounts;              // the sliders
bool s_callback_taken = false;         // its frame callback taken (connect.h)
bool s_active = false;          // any pose on now (the frame callback does its work)
bool s_face_off = false;        // the everyday face turned off for a reason (kept off when the sliders change)
float s_stance = 0.0f;          // how far into the stance, 0 to 1 (Stance held, eased)
float s_standing = 0.0f;        // how still he stands, 0 to 1 (eased): the legs' crouch
float s_skating = 0.0f;         // sprint skate layer weight before smoothing
float s_sprinting = 0.0f;       // how far into the sprint's movement, 0 to 1 (eased)
bool s_sprint_on = false;       // the Stance sprint is switched on
float s_clip = 0.0f;            // how much of the Sprint animation shows, 0 to 1 (eased)
sprint_clip::RunPlace s_clip_at;  // the place in the run it shows: his last one in it, while it eases out
std::vector<sprint_clip::Change> s_clip_change;  // the animation there, joint by joint

// The middle of each animation sequence's movement, per joint (its keys averaged), for the class
// it was worked out for.
gaddr s_middle_class = 0;
std::vector<std::vector<Quat>> s_middle;  // [sequence][joint], empty until worked out
float s_everyday = 0.0f;        // how far into the everyday face, 0 to 1 (eased)

// His skeleton, for the class it was found for.
gaddr s_moby = 0;    // the hero's moby the joints were set on
gaddr s_class = 0;   // the class the parts were found for
int s_level = -1;    // the level it was found on
std::vector<int> s_upper;       // the upper body's joints (the throw swing's)
std::vector<int> s_parent;      // each joint's parent
int s_head = -1;                // the head: the ears' parent
std::vector<bool> s_on_head;    // the joints on the head (ears, face)

// Each joint's part for the stance. Arm joints are kArm until the sides are known (the first
// stance tick), then kLeftArm or kRightArm.
enum PartOf { kNone, kBody, kArm, kFace, kLeg, kLeftArm, kRightArm, kHead, kEar };
std::vector<PartOf> s_part;
std::vector<int> s_branch;   // each arm joint's arm: 0 or 1 (the two biggest branches), else -1
int s_chest = -1;            // the joint the arms branch from (the head follows it)
bool s_sides_known = false;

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

// Finds the upper body and the stance's parts for the hero's class, once per class.
bool find_parts(gaddr cls) {
    if (cls == s_class) {
        return !s_upper.empty();
    }
    s_class = cls;
    s_upper.clear();
    s_part.clear();
    const std::vector<int> parent = parents(cls);
    if (parent.empty()) {
        game::mod().warn("Ratchet's skeleton isn't the one expected: the throw swing and Ready pose are off");
        return false;
    }
    const int n = static_cast<int>(parent.size());
    s_upper = throw_pose::upper_body(parent, kEarJoint, kAnkleJoint);
    s_parent = parent;
    s_head = parent[static_cast<std::size_t>(kEarJoint)];
    s_on_head = s_head >= 0 ? throw_pose::below(parent, s_head)
                            : std::vector<bool>(static_cast<std::size_t>(n), false);
    if (s_upper.empty() || s_upper.size() > OPENRAC_JOINT_OFFSETS_MAX) {
        game::mod().warn("Couldn't find Ratchet's upper body: the throw swing and Ready pose are off");
        s_upper.clear();
        return false;
    }

    std::vector<bool> upper(static_cast<std::size_t>(n), false);
    for (int j : s_upper) {
        upper[static_cast<std::size_t>(j)] = true;
    }
    const int root = upper_root(upper);
    // The body line: from the head down to that root.
    std::vector<bool> body(static_cast<std::size_t>(n), false);
    for (int a = s_head, guard = 0; a >= 0 && guard <= n; a = parent[static_cast<std::size_t>(a)], ++guard) {
        body[static_cast<std::size_t>(a)] = true;
        if (a == root) {
            break;
        }
    }

    s_part.assign(static_cast<std::size_t>(n), kNone);
    int counts[kEar + 1] = {};  // one per part
    for (int j = 0; j < n; ++j) {
        const std::size_t u = static_cast<std::size_t>(j);
        bool ear = false;
        for (int a = j, guard = 0; a >= 0 && guard <= n; a = parent[static_cast<std::size_t>(a)], ++guard) {
            if (a >= kFirstEarJoint && a <= kLastEarJoint) {
                ear = true;
                break;
            }
        }
        if (ear) {
            s_part[u] = kEar;
        } else if (j == s_head) {
            s_part[u] = kHead;
        } else if (s_on_head[u]) {
            s_part[u] = kFace;
        } else if (body[u]) {
            s_part[u] = kBody;
        } else if (upper[u]) {
            s_part[u] = kArm;
        } else {
            s_part[u] = kLeg;
        }
        ++counts[s_part[u]];
    }
    // The arms: each arm joint's branch (its joint just off the body line). The two biggest
    // branches are the arms; any other small branch keeps its own animation.
    s_branch.assign(static_cast<std::size_t>(n), -1);
    s_sides_known = false;
    std::vector<int> branch_root(static_cast<std::size_t>(n), -1), size(static_cast<std::size_t>(n), 0);
    for (int j = 0; j < n; ++j) {
        if (s_part[static_cast<std::size_t>(j)] != kArm) {
            continue;
        }
        int a = j;
        for (int guard = 0; guard <= n; ++guard) {
            const int p = parent[static_cast<std::size_t>(a)];
            if (p < 0 || body[static_cast<std::size_t>(p)]) {
                break;
            }
            a = p;
        }
        branch_root[static_cast<std::size_t>(j)] = a;
        ++size[static_cast<std::size_t>(a)];
    }
    int first = -1, second = -1;
    s_chest = -1;
    for (int r = 0; r < n; ++r) {
        if (size[static_cast<std::size_t>(r)] == 0) {
            continue;
        }
        if (first < 0 || size[static_cast<std::size_t>(r)] > size[static_cast<std::size_t>(first)]) {
            second = first;
            first = r;
        } else if (second < 0 || size[static_cast<std::size_t>(r)] > size[static_cast<std::size_t>(second)]) {
            second = r;
        }
    }
    if (first >= 0) {
        s_chest = parent[static_cast<std::size_t>(first)];
    }
    for (int j = 0; j < n; ++j) {
        const int r = branch_root[static_cast<std::size_t>(j)];
        if (r >= 0 && r == first) {
            s_branch[static_cast<std::size_t>(j)] = 0;
        } else if (r >= 0 && r == second) {
            s_branch[static_cast<std::size_t>(j)] = 1;
        } else if (s_part[static_cast<std::size_t>(j)] == kArm) {
            s_part[static_cast<std::size_t>(j)] = kNone;
        }
    }

    char line[192];
    std::snprintf(line, sizeof line,
                  "skeleton: %d joints; upper body %zu from joint %d, head %d; body %d, arms %d + %d (from joints %d, %d), "
                  "face %d, legs %d",
                  n, s_upper.size(), root, s_head, counts[kBody], first >= 0 ? size[static_cast<std::size_t>(first)] : 0,
                  second >= 0 ? size[static_cast<std::size_t>(second)] : 0, first, second, counts[kFace], counts[kLeg]);
    game::mod().info(line);
    return true;
}

// Tells the two arms apart, once: places every joint in his model from his standing idle (`idle`
// key), and calls left the arm whose joints sit further along the model's y (x his forward, z up,
// so y is his left). Logged, so a swapped pair can be seen.
void find_sides(gaddr idle, gaddr common) {
    const int n = static_cast<int>(s_parent.size());
    std::vector<Quat> world(static_cast<std::size_t>(n));
    std::vector<Vec3> at(static_cast<std::size_t>(n));
    float y[2] = {0.0f, 0.0f};
    int count[2] = {0, 0};
    for (int j = 0; j < n; ++j) {
        const int p = s_parent[static_cast<std::size_t>(j)];
        const Quat parent_world = p >= 0 ? world[static_cast<std::size_t>(p)] : Quat{};
        const Vec3 parent_at = p >= 0 ? at[static_cast<std::size_t>(p)] : Vec3{};
        // glTF form: a joint's turn in the model is its parent's times its own.
        world[static_cast<std::size_t>(j)] = throw_pose::mul(parent_world, throw_pose::conj(key_quat(idle, j)));
        const Vec3 moved = throw_pose::rotate(parent_world, key_trans(idle, j, rest_trans(common, j)));
        at[static_cast<std::size_t>(j)] = Vec3{parent_at.x + moved.x, parent_at.y + moved.y, parent_at.z + moved.z};
        const int b = s_branch[static_cast<std::size_t>(j)];
        if (b >= 0) {
            y[b] += at[static_cast<std::size_t>(j)].y;
            ++count[b];
        }
    }
    const float y0 = count[0] > 0 ? y[0] / static_cast<float>(count[0]) : 0.0f;
    const float y1 = count[1] > 0 ? y[1] / static_cast<float>(count[1]) : 0.0f;
    const int left = y0 >= y1 ? 0 : 1;
    for (int j = 0; j < n; ++j) {
        const int b = s_branch[static_cast<std::size_t>(j)];
        if (b >= 0) {
            s_part[static_cast<std::size_t>(j)] = b == left ? kLeftArm : kRightArm;
        }
    }
    s_sides_known = true;
    char line[128];
    std::snprintf(line, sizeof line, "arms: left is arm %d (side %.0f), right is arm %d (side %.0f)", left,
                  left == 0 ? y0 : y1, 1 - left, left == 0 ? y1 : y0);
    game::mod().info(line);
}

// ---- Setting the joints ----

bool s_warned_set = false;
bool s_joints_on = false;  // the last list sent wasn't empty

bool set_joints(const std::vector<openrac_joint_offset>& joints) {
    const bool done = put(kThrow, joints);
    if (!done && !joints.empty() && !s_warned_set) {
        s_warned_set = true;
        game::mod().warn("OpenRAC refused to turn Ratchet's joints: the throw swing and Ready pose can't show");
    }
    s_joints_on = done && !joints.empty();
    return done;
}

// Takes the mod's turns off his joints.
void clear_joints() {
    if (s_joints_on) {
        set_joints({});
    }
    s_joints_on = false;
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

// What the stance and the face ask of a tick, each 0 to 1 (already eased and times their sliders).
struct Stance {
    float stationary_crouch = 0.0f;
    float body = 0.0f;
    float left_arm = 0.0f;
    float right_arm = 0.0f;
    float face = 0.0f;
    float legs = 0.0f;
    float ears = 0.0f;
    float ears_perk = 0.0f;
    float skate_left = 0.0f;   // the skate's wide arms, each arm, while sprinting (already eased)
    float skate_right = 0.0f;
    float arm_swing = 1.0f;    // the sprint's multipliers (1 = his own movement), already eased
    float chest_twist = 1.0f;
    float head_follow = 0.0f;  // how much the head follows the shoulders, already eased
    float sprint_clip = 0.0f;  // the Sprint animation's share: its arms
    float sprint_clip_rest = 0.0f;  // and the rest of him (0 with the Ready pose off)

    bool any() const {
        return stationary_crouch > 0.0f || body > 0.0f || left_arm > 0.0f || right_arm > 0.0f
               || face > 0.0f || legs > 0.0f || ears > 0.0f
               || ears_perk > 0.0f || skate_left > 0.0f || skate_right > 0.0f
               || arm_swing != 1.0f || chest_twist != 1.0f || head_follow > 0.0f || sprint_clip > 0.0f;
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

// The middle of sequence `seq`'s movement (each joint's keys averaged), worked out once.
const std::vector<Quat>* sequence_middle(gaddr cls, int seq, int joints) {
    if (cls != s_middle_class) {
        s_middle_class = cls;
        s_middle.clear();
    }
    if (seq < 0 || seq > 0xFF) {
        return nullptr;
    }
    if (s_middle.size() <= static_cast<std::size_t>(seq)) {
        s_middle.resize(static_cast<std::size_t>(seq) + 1);
    }
    std::vector<Quat>& mid = s_middle[static_cast<std::size_t>(seq)];
    if (mid.empty()) {
        const Sequence s = sequence_of(cls, seq);
        if (s.record == 0 || s.count < 2) {
            return nullptr;
        }
        mid.resize(static_cast<std::size_t>(joints));
        for (int j = 0; j < joints; ++j) {
            std::vector<Quat> keys;
            for (int k = 0; k < s.count; ++k) {
                if (const gaddr key = s.key(k, joints); key != 0) {
                    keys.push_back(key_quat(key, j));
                }
            }
            mid[static_cast<std::size_t>(j)] = throw_pose::average(keys);
        }
    }
    return &mid;
}

// Keep the animation in host memory. Guest key addresses belong to the
// level that loaded the animation and can be reused after a planet change.
std::vector<int> s_skate_parents;
struct ArmKey {
    Quat rotation;
    Vec3 translation;
};
std::vector<std::vector<ArmKey>> s_skate_keys;
throw_pose::CycleSample s_skate_sample;
bool s_skate_waiting = false;

bool arm_joint(std::size_t joint) {
    return s_part[joint] == kLeftArm || s_part[joint] == kRightArm;
}

void capture_skate_arms(gaddr cls) {
    if (!s_skate_keys.empty() && s_skate_parents == s_parent && cls == s_class) {
        return;
    }
    const Sequence skate = sequence_of(cls, kSkateSeq);
    if (skate.count == 0 || !find_parts(cls)) {
        return;
    }
    const int joints = static_cast<int>(s_parent.size());
    const auto common = rd<gaddr>(cls + OMNI_CLASS_COMMON);
    // Branches are available as soon as the skeleton is read. They get their
    // left/right labels later, when the standing pose is available.
    if (skate.count < 2 || !ok(common, 0x10u * joints) ||
        std::find(s_branch.begin(), s_branch.end(), 0) == s_branch.end() ||
        std::find(s_branch.begin(), s_branch.end(), 1) == s_branch.end()) {
        return;
    }
    std::vector<std::vector<ArmKey>> keys;
    keys.reserve(skate.count);
    for (int k = 0; k < skate.count; ++k) {
        const auto key = skate.key(k, joints);
        if (key == 0) {
            return;
        }
        auto& frame = keys.emplace_back(joints);
        for (int j = 0; j < joints; ++j) {
            if (s_branch[j] >= 0) {
                frame[j] = {key_quat(key, j), key_trans(key, j, rest_trans(common, j))};
            }
        }
    }
    s_skate_parents = s_parent;
    s_skate_keys.swap(keys);
    s_skate_sample = {};
    say("Skate arms: captured " + std::to_string(skate.count) + " keys of sequence 0x37 on level "
        + std::to_string(game::mod().loaded_level()));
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

// One tick of his pose: his own, the throw on the upper body while it plays, the sprint's bigger
// movement, and the crouch's parts on top.
void pose_tick(gaddr moby, Stance stance) {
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
        end = last;  // the whole clip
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
    if (!s_playing && !stance.any()) {
        clear_joints();
        return;
    }

    const float fade_out = !s_catching ? 0.0f : kBlendOutKeys;  // not while it loops
    const float w = s_playing ? throw_pose::weight(s_play, end, kBlendInTicks, fade_out) * s_give_way : 0.0f;
    s_last_w = w;
    s_last_path = !s_playing ? "ready" : s_anim->path;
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
    const float stance_share = 1.0f - w;

    // The keys: the held crouch, the low-health idle (the ears), and the standing idle (for the
    // layers).
    gaddr crouch = 0, low_health = 0, idle = 0;
    if (stance.any()) {
        const Sequence c = sequence_of(cls, kCrouchSeq);
        crouch = c.key(std::min(kCrouchKey, c.count - 1), joints);
        idle = sequence_of(cls, kIdleSeq).key(kIdleKey, joints);
        const Sequence lh = sequence_of(cls, kLowHealthSeq);
        low_health = lh.key(lh.count / 2, joints);
        if (!s_sides_known && idle != 0) {
            find_sides(idle, common);
        }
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

    // The Sprint animation's share of each joint. The upper body gives way to the throw swing.
    const bool clip_shows = stance.sprint_clip > 0.0f && static_cast<int>(s_clip_change.size()) == n;
    const auto clip_share = [&](std::size_t j) {
        const float share = !clip_shows ? 0.0f : arm_joint(j) ? stance.sprint_clip : stance.sprint_clip_rest;
        return upper[j] ? share * stance_share : share;
    };
    // The sprint's movement: his arms' swing and his chest's twist multiplied about the middle of
    // the run cycle he is playing.
    if ((stance.arm_swing != 1.0f || stance.chest_twist != 1.0f) && !s_playing) {
        const int seq = rd<std::uint8_t>(moby + OMNI_MOBY_PREV_SEQ);
        if (const std::vector<Quat>* mid = sequence_middle(cls, seq, joints); mid && static_cast<int>(mid->size()) >= n) {
            // The arms: each joint's turn away from the middle, times arm_swing.
            if (stance.arm_swing != 1.0f) {
                for (int j = 0; j < n; ++j) {
                    const std::size_t u = static_cast<std::size_t>(j);
                    if (s_part[u] == kLeftArm || s_part[u] == kRightArm) {
                        const Quat m = (*mid)[u];
                        want[u] = throw_pose::mul(m, throw_pose::scale_turn(throw_pose::delta(m, want[u]), stance.arm_swing));
                    }
                }
            }
            // The chest: the upper body's root, its turn about his up axis (the model's z) away
            // from the middle's, times chest_twist, in the model.
            const int root = upper_root(upper);
            if (stance.chest_twist != 1.0f && root > 0) {
                Quat parent_world{};
                std::vector<int> line;
                for (int a = s_parent[static_cast<std::size_t>(root)], guard = 0; a >= 0 && guard <= n;
                     a = s_parent[static_cast<std::size_t>(a)], ++guard) {
                    line.push_back(a);
                }
                for (auto it = line.rbegin(); it != line.rend(); ++it) {
                    parent_world = throw_pose::mul(parent_world, throw_pose::conj(want[static_cast<std::size_t>(*it)]));
                }
                const std::size_t r = static_cast<std::size_t>(root);
                const Quat now_world = throw_pose::mul(parent_world, throw_pose::conj(want[r]));
                const Quat mid_world = throw_pose::mul(parent_world, throw_pose::conj((*mid)[r]));
                const Quat twist = throw_pose::twist_about(throw_pose::mul(now_world, throw_pose::conj(mid_world)),
                                                           Vec3{0.0f, 0.0f, 1.0f});
                const Quat extra = throw_pose::scale_turn(twist, stance.chest_twist - 1.0f);
                want[r] = throw_pose::keep_world(parent_world, throw_pose::mul(extra, now_world));
            }
        }
    }

    // The crouch's share for each joint: its part's, the body and arms giving way to the swing.
    // The body and the arms are layers (the crouch's change from standing added on, so his own
    // movement carries on under them); the face and legs blend toward the crouch's pose.
    auto crouch_share = [&](int j) {
        switch (s_part[static_cast<std::size_t>(j)]) {
            case kFace: return stance.face;
            case kLeg: return stance.legs;
            default: return 0.0f;
        }
    };
    const float body_share = stance.body * stance_share;
    auto arm_share = [&](int j) {
        switch (s_part[static_cast<std::size_t>(j)]) {
            case kLeftArm: return stance.left_arm * stance_share;
            case kRightArm: return stance.right_arm * stance_share;
            default: return 0.0f;
        }
    };
    if (crouch != 0) {
        for (int j = 0; j < n; ++j) {
            const std::size_t u = static_cast<std::size_t>(j);
            if (s_part[u] == kEar) {
                // The droop and the perk: the low-health change, one way or the other (they net out).
                const float droop = (stance.ears - stance.ears_perk);
                if (idle != 0 && low_health != 0 && droop != 0.0f) {
                    const Quat d = throw_pose::delta(key_quat(idle, j), key_quat(low_health, j));
                    want[u] = throw_pose::mul(want[u], throw_pose::scale_turn(d, droop));
                }
            } else if (s_part[u] == kBody) {
                if (idle != 0 && body_share > 0.0f) {
                    want[u] = throw_pose::layer(want[u], key_quat(idle, j), key_quat(crouch, j), body_share);
                }
            } else if (s_part[u] == kLeftArm || s_part[u] == kRightArm) {
                if (const float share = arm_share(j); idle != 0 && share > 0.0f) {
                    want[u] = throw_pose::layer(want[u], key_quat(idle, j), key_quat(crouch, j), share);
                }
            } else if (const float share = crouch_share(j); share > 0.0f) {
                want[u] = throw_pose::nlerp(want[u], key_quat(crouch, j), share);
            }
        }
    }

    const bool skate_blend = (stance.skate_left > 0.0f || stance.skate_right > 0.0f) && s_sides_known &&
                             !s_skate_keys.empty() && s_skate_parents == s_parent;
    if (skate_blend) {
        const int sequence = rd<std::uint8_t>(moby + OMNI_MOBY_SEQ);
        const int previous = rd<std::uint8_t>(moby + OMNI_MOBY_PREV_SEQ);
        if (sequence == OMNI_SEQ_RUN && previous == sequence) {
            const int count = sequence_of(cls, sequence).count;
            const int current = rd<std::uint8_t>(moby + OMNI_MOBY_FRAME);
            const int next = rd<std::uint8_t>(moby + OMNI_MOBY_NEXT);
            if (current < count) {
                const float between = next == (current + 1) % count ? own_t : 0.0f;
                s_skate_sample = throw_pose::match_cycle(current, between, count, static_cast<int>(s_skate_keys.size()));
            }
        }
    }
    const auto skate_share = [&](std::size_t j) {
        if (!skate_blend || !arm_joint(j)) {
            return 0.0f;
        }
        const float share = s_part[j] == kLeftArm ? stance.skate_left : stance.skate_right;
        return share * stance_share;
    };

    // The head following the shoulders: at `head_follow` 1 the head is fixed to his chest (the joint
    // the arms branch from) the way it sits on it in his standing idle, so it tilts, sways and turns
    // with the shoulders; at 0 it keeps its own animation's turn in the model (steadied, looking
    // ahead); in between, a blend of the two.
    if (stance.head_follow > 0.0f && idle != 0 && s_chest >= 0 && s_head > 0 && s_head < n
        && s_part[static_cast<std::size_t>(s_head)] == kHead) {
        std::vector<int> line;
        for (int a = s_head, guard = 0; a >= 0 && guard <= n; a = s_parent[static_cast<std::size_t>(a)], ++guard) {
            line.push_back(a);
        }
        // Down from the skeleton's root: the turns in the model, his own, now, and in the idle.
        Quat own_world{}, parent_now{}, now_chest{}, idle_world{}, idle_chest{};
        for (auto it = line.rbegin(); it != line.rend(); ++it) {
            const std::size_t a = static_cast<std::size_t>(*it);
            own_world = throw_pose::mul(own_world, throw_pose::conj(own[a]));
            idle_world = throw_pose::mul(idle_world, throw_pose::conj(key_quat(idle, *it)));
            if (*it != s_head) {
                parent_now = throw_pose::mul(parent_now, throw_pose::conj(want[a]));
            }
            if (*it == s_chest) {
                now_chest = parent_now;
                idle_chest = idle_world;
            }
        }
        // The head on the chest as in the idle, carried by the chest as it is now.
        const Quat on_chest = throw_pose::mul(throw_pose::conj(idle_chest), idle_world);
        const Quat attached = throw_pose::mul(now_chest, on_chest);
        const Quat target = throw_pose::nlerp(own_world, attached, stance.head_follow);
        want[static_cast<std::size_t>(s_head)] = throw_pose::keep_world(parent_now, target);
    }

    std::vector<openrac_joint_offset> out;
    out.reserve(static_cast<std::size_t>(n));
    // The whole standing crouch (Stance held, standing still). The throw keeps it under itself, so
    // stopping mid-throw eases his legs and hips into the ready crouch (on the stance's own easing)
    // while the upper body finishes the throw over them, and the upper body settles into the crouch as
    // the throw fades at its end.
    const float full_crouch = crouch != 0 ? stance.stationary_crouch : 0.0f;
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
    const auto drawn = moving_throw ? rendered_joints(moby, common, own, own_a, own_b, own_t, corrected)
                                    : std::vector<JointPose>{};
    for (int j = 0; j < n; ++j) {
        const std::size_t u = static_cast<std::size_t>(j);
        const float share = crouch != 0 ? crouch_share(j) : 0.0f;
        // His own move, then the crouch's (the throw's places ride with his gait).
        const Vec3 rest = rest_trans(common, j);
        Vec3 own_tr = key_trans(own_a, j, rest);
        if (own_b != 0) {
            own_tr = throw_pose::lerp(own_tr, key_trans(own_b, j, rest), own_t);
        }
        Vec3 to = own_tr;
        if (share > 0.0f) {
            to = throw_pose::lerp(to, key_trans(crouch, j, rest), share);
        }
        // The body's layer moves its joints by the crouch's change from standing, too.
        if (s_part[u] == kBody && crouch != 0 && idle != 0 && body_share > 0.0f) {
            const Vec3 c = key_trans(crouch, j, rest), s = key_trans(idle, j, rest);
            to = Vec3{to.x + (c.x - s.x) * body_share, to.y + (c.y - s.y) * body_share, to.z + (c.z - s.z) * body_share};
        }
        // Blend both channels so 100% gives the sampled skate animation on this arm.
        if (const float blend = skate_share(u); blend > 0.0f) {
            const ArmKey& a = s_skate_keys[s_skate_sample.key][u];
            const ArmKey& b = s_skate_keys[s_skate_sample.next][u];
            want[u] = throw_pose::nlerp(want[u], throw_pose::nlerp(a.rotation, b.rotation, s_skate_sample.blend), blend);
            to = throw_pose::lerp(to, throw_pose::lerp(a.translation, b.translation, s_skate_sample.blend), blend);
        }
        // The Sprint animation over everything worked out above: at its full share, it alone.
        if (const float blend = clip_share(u); blend > 0.0f) {
            const sprint_clip::Change& c = s_clip_change[u];
            want[u] = throw_pose::nlerp(want[u], throw_pose::mul(own[u], c.turn), blend);
            to = throw_pose::lerp(to, Vec3{own_tr.x + c.move.x, own_tr.y + c.move.y, own_tr.z + c.move.z}, blend);
        }
        if (full_crouch > 0.0f) {
            want[u] = throw_pose::nlerp(want[u], key_quat(crouch, j), full_crouch);
            to = throw_pose::lerp(to, key_trans(crouch, j, rest), full_crouch);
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
        // The turn and the move that take his own pose to the one it should have.
        const openrac_joint_offset o = offset(j, own_q, want[u], own_tr, to);
        const Vec3 t{to.x - own_tr.x, to.y - own_tr.y, to.z - own_tr.z};
        // A joint left as it is needs no entry.
        if (std::fabs(o.rotation[3]) > 0.9999995f && std::fabs(t.x) + std::fabs(t.y) + std::fabs(t.z) < 1e-4f) {
            continue;
        }
        out.push_back(o);
    }
    if (out.size() > OPENRAC_JOINT_OFFSETS_MAX) {
        out.resize(OPENRAC_JOINT_OFFSETS_MAX);
    }
    if (!set_joints(out)) {
        stop_swing("OpenRAC refused the joints");
        s_stance_on = false;
        s_stance = 0.0f;
        s_amounts.everyday_face = 0.0f;
        s_face_off = true;
        s_everyday = 0.0f;
        return;
    }
    s_moby = moby;
    if (s_playing) {
        advance_swing(swing, i);
    }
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
        s_playing = true;
        s_play = throw_pose::Play{kFirstKey, 0};
        s_anim = asked;
        s_catching = false;
        s_give_way = 1.0f;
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
        s_playing = true;
        s_play = throw_pose::Play{kFirstKey, 0};
        s_anim = &grapple_quiet::kFireAnimation;
        s_catching = false;
        s_give_way = 1.0f;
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

// How much of each pose layer shows this tick, from the eased switches: a crossfade from the whole crouch while
// standing to the existing per-part stance in motion.
Stance layer_weights() {
    const float on = smooth(s_stance);
    const float standing = smooth(s_standing);
    const float moving = on * (1.0f - standing);
    Stance st;
    st.sprint_clip = smooth(s_clip);
    st.sprint_clip_rest = s_stance_on ? st.sprint_clip : 0.0f;
    st.stationary_crouch = on * standing * s_amounts.stationary_crouch;
    st.body = moving * s_amounts.body;
    st.left_arm = moving * s_amounts.left_arm;
    st.right_arm = moving * s_amounts.right_arm;
    st.legs = moving * s_amounts.legs * standing;
    st.ears = moving * s_amounts.ears;
    st.ears_perk = moving * s_amounts.ears_perk;
    const float sprint = smooth(s_sprinting);
    st.arm_swing = 1.0f + (s_amounts.arm_swing - 1.0f) * sprint;
    st.chest_twist = 1.0f + (s_amounts.chest_twist - 1.0f) * sprint;
    st.head_follow = s_amounts.head_follow * std::max(moving, sprint);
    st.skate_left = s_amounts.skate_left * smooth(s_skating);
    st.skate_right = s_amounts.skate_right * smooth(s_skating);
    st.face = std::max(moving * s_amounts.face, smooth(s_everyday) * s_amounts.everyday_face);
    return st;
}

void tick() {
    const gaddr moby = rd<std::uint32_t>(game::hero_at(OMNI_HERO_MOBY));
    if (game::mod().loaded_level() < 0 || moby == 0 || rd<std::uint8_t>(game::hero_at(OMNI_HERO_VEHICLE_MODE)) != 0) {
        stop_swing("out of play");
        clear_joints();
        s_was_thrown = false;
        s_stance = s_standing = s_everyday = s_sprinting = s_skating = s_clip = 0.0f;
        return;
    }
    if (s_moby != 0 && moby != s_moby) {
        stop_swing("moby changed");
        clear_joints();
    }

    // Frame callbacks can still run when the hero update is frozen. Keep the last pose until
    // the wheel closes instead of blending the Stance layers in or out on the frozen hero.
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
        s_middle_class = 0;
    }

    const bool skate_enabled = s_amounts.sprint && (s_amounts.skate_left > 0.0f || s_amounts.skate_right > 0.0f);
    const bool sprint_moves = tags::has(tags::Tag::SprintMoves);
    const bool skating = skate_enabled && sprint_moves;
    if (skate_enabled && ok(cls, OMNI_CLASS_SEQS + sizeof(gaddr) * (kSkateSeq + 1))) {
        capture_skate_arms(cls);
        if (skating && !s_skate_waiting && s_skate_keys.empty()) {
            say("Skate arms: waiting for sequence 0x37. Visit an ice level to capture it for this session.");
            s_skate_waiting = true;
        }
    }

    swing_starts_and_stops(cls, state, mode, thrown);
    // The Stance pose: Stance held on the ground (not on Magneboots ground, where Stance still
    // crouches). The legs' share only while he stands still. the tag StanceMoves: not while
    // backpedalling in the strafe.
    const bool stance = s_stance_on && tags::has(tags::Tag::StanceMoves) && stance_mode(mode) && state != G1_STATE_LOOK
                        && state != G1_STATE_CROUCH_SWING && state != G1_STATE_LOOK_RELEASE_WAIT
                        && rd<std::int16_t>(game::hero_at(OMNI_HERO_UNK308)) != 1;
    const float before = s_stance;
    ease(s_stance, stance);
    ease(s_standing, mode == 0x0);
    // The sprint's movement: while he sprints (game.cpp's test, the speed's own).
    const bool sprint_moving = s_sprint_on && sprint_moves;
    const float sprint_before = s_sprinting;
    ease(s_sprinting, sprint_moving);
    // The Sprint animation: while he sprints in the run.
    sprint_clip::RunPlace run;
    if (s_amounts.sprint_clip && (sprint_moving || s_clip > 0.0f) && ok(cls, OMNI_CLASS_SEQS)) {
        run = run_place(moby, cls, rd<std::uint8_t>(cls + OMNI_CLASS_JOINTS));
    }
    const float clip_before = s_clip;
    ease(s_clip, sprint_moving && s_amounts.sprint_clip && run.count > 0);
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
    ease(s_skating, skating);
    if (s_skating > 0.0f && !find_parts(cls)) {
        s_skating = 0.0f;
    }
    if (s_sprinting > 0.0f && sprint_before == 0.0f && !find_parts(cls)) {
        s_sprint_on = false;
        s_sprinting = 0.0f;
    }
    if (s_stance > 0.0f && before == 0.0f) {
        if (!find_parts(cls)) {
            s_stance_on = false;
            s_stance = 0.0f;
        } else {
            say("Ready pose: on");
        }
    } else if (s_stance == 0.0f && before > 0.0f) {
        say("Ready pose: off");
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

    if (!s_playing && s_stance <= 0.0f && s_everyday <= 0.0f && s_sprinting <= 0.0f && s_skating <= 0.0f && s_clip <= 0.0f) {
        clear_joints();
        return;
    }
    const Stance st = layer_weights();
    pose_tick(moby, st);
}

}  // namespace

std::string trace_note() {
    char buf[160];
    std::snprintf(buf, sizeof buf, " | pose %s w %.2f key %.1f%s stance %.2f still %.2f", s_last_path,
                  static_cast<double>(s_last_w), static_cast<double>(s_play.frame), s_catching ? " catch" : "",
                  static_cast<double>(s_stance), static_cast<double>(s_standing));
    return buf;
}

namespace {
// The settings (load, first or again): what is on now.
void configure(bool swing, bool stance, bool grapple, const Amounts& amounts, bool trace) {
    s_trace = trace;
    s_swing_on = swing;
    s_grapple_on = grapple;
    s_stance_on = stance;
    s_amounts = amounts;
    if (s_face_off) {
        s_amounts.everyday_face = 0.0f;  // turned off for a reason (OpenRAC refused the joints, no face found)
    }
    s_sprint_on = s_amounts.sprint && (s_amounts.sprint_clip || s_amounts.arm_swing != 1.0f || s_amounts.chest_twist != 1.0f
                                       || s_amounts.skate_left > 0.0f || s_amounts.skate_right > 0.0f);
    s_active = s_callback_taken && (swing || stance || grapple || s_amounts.everyday_face > 0.0f || s_sprint_on);
}
}  // namespace

void load(openrac::Mod& mod, bool swing, bool stance, bool grapple, const Amounts& amounts, bool trace) {
    if (!connect::first()) {
        // A setting changed while playing (connect.h): the new amounts; what it learnt (the skeleton's parts, the
        // skate arms' layer) stays.
        configure(swing, stance, grapple, amounts, trace);
        return;
    }
    s_callback_taken = false;
    s_active = false;
    s_face_off = false;

    // Joint turns came with mod interface 1.12: an older OpenRAC plays the game's throw as it is.
    if (mod.api().api_minor < 12) {
        if (swing || stance || grapple || amounts.everyday_face > 0.0f || amounts.sprint) {
            mod.warn("This OpenRAC is too old for the throw swing, Ready pose and crouch face (mod "
                     "interface 1.12 or later): they are off");
        }
        return;
    }

    s_ropes_seen = grapple_quiet::ropes_started();
    s_was_thrown = false;
    s_playing = false;
    s_anim = &stance_throw::kAnimation;
    s_catching = false;
    s_stance = s_standing = s_everyday = s_sprinting = s_skating = s_clip = 0.0f;
    s_middle_class = 0;
    s_middle.clear();
    s_skate_keys.clear();
    s_skate_parents.clear();
    s_skate_waiting = false;
    s_level = -1;
    s_moby = 0;
    s_warned_set = false;
    s_joints_on = false;
    s_class = 0;
    s_upper.clear();
    s_part.clear();
    s_branch.clear();
    s_sides_known = false;

    sprint_clip::load(mod);

    // Taken whatever the settings (connect.h); with everything off it lets go of the joints and waits.
    mod.on_frame([] {
        if (!s_active) {
            stop_swing("off");
            clear_joints();
            s_was_thrown = false;
            s_stance = s_standing = s_everyday = s_sprinting = s_skating = s_clip = 0.0f;
            return;
        }
        tick();
    });
    s_callback_taken = true;
    configure(swing, stance, grapple, amounts, trace);
}

}  // namespace omni_controls::rac1::throw_swing
