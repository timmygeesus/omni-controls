// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the Stance throw (stance_throw.h).
#include "rac1/stance_throw.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "rac1/data/memory.h"
#include "rac1/game_access.h"
#include "rac1/lock_cam.h"

namespace omni_controls::rac1::stance_throw {

namespace {

using game::hero_at;
using game::peek;
using game::poke;
using openrac::gaddr;

constexpr float kReleaseFrame = 33.0f;   // the crouch throw lets go of the wrench here
constexpr float kStill = 0.17f;          // under this stick push he stands still
constexpr int kThrowSeq = G1_THROW_SEQ;              // the crouch throw's animation
constexpr int kThrowLoopKey = G1_THROW_LOOP_FIRST;   // its waiting loop (while the wrench flies) starts here
constexpr int kThrowCatchKey = G1_THROW_CATCH_KEY;   // its catch starts here

bool s_on = false;
float s_catch_speed = kCatchSpeed;
bool s_trace = false;
int s_now = 0;

int s_thrown_tick = -1;         // the tick it last threw
Pose s_pose = Pose::none;       // ...and how
bool s_game_throw = false;      // the game's crouch throw plays a standing throw
bool s_anim_new = false;        // its animation has just been asked for: start it at the release

// The release skip around his movement.
bool s_step_hidden = false;
float s_step = 0.0f;

// Sound cues of the crouch throw hidden for one animation advance (the word and where it was).
struct HiddenCue {
    gaddr at;
    std::uint32_t word;
};
std::vector<HiddenCue> s_cues_hidden;
bool s_speed_changed = false;  // the animation speed was changed for this advance
float s_speed = 1.0f;          // ...and what it was
float s_speed_factor = 1.0f;   // ...and the factor it was changed by

void say(const std::string& text) {
    if (s_trace) {
        game::mod().info(text);
    }
}

bool still(float frame_time) {
    return peek<float>(hero_at(OMNI_HERO_STICK)) < kStill && peek<float>(hero_at(OMNI_HERO_FLAT_SPEED)) < 0.5f * frame_time;
}

}  // namespace

void set(bool on, float catch_speed, bool trace) {
    s_on = on;
    s_catch_speed = catch_speed;
    s_trace = trace;
}

void load(bool on, float catch_speed, bool trace) {
    s_on = on;
    s_catch_speed = catch_speed;
    s_trace = trace;
    s_now = 0;
    s_thrown_tick = -1;
    s_pose = Pose::none;
    s_game_throw = false;
    s_anim_new = false;
    s_step_hidden = false;
    s_step = 0.0f;
    s_cues_hidden.clear();
    s_speed_changed = false;
}

bool on() {
    return s_on;
}

void new_tick(int now) {
    s_now = now;
}

bool asked(const wrench_throw::Presses& p) {
    return s_on && p.stance_held && p.stance_down <= p.square_down + wrench_throw::kButtonLate;
}

bool owns_square(bool stance_held) {
    return s_on && stance_held;
}

bool rethrow(int st, float frame_time) {
    return s_on && st == G1_STATE_CROUCH_SWING && still(frame_time);
}

void thrown(bool rethrow, float frame_time) {
    s_thrown_tick = s_now;
    s_pose = standing_for_swing(frame_time) || rethrow ? Pose::standing : Pose::upper_body;
}

void aim() {
    lock_cam::throw_aim_facing();
}

// The tick after a standing throw threw the wrench: the game is shown him crouching (state 4, its
// timer at 0) with Square just pressed. Its crouch then asks for its own crouch throw (state 0x15:
// Square within 15 polls with the wrench as his item), which plays the throw animation from where he
// stands, loops it while the wrench flies, catches it, and lets him run off when the stick is pushed,
// all as in the original game. The crouch throw's own release is skipped (before_movement): the
// wrench is already out. A throw made while the last crouch throw was still ending (the wrench back
// in hand) is handed over the same way: the game starts its crouch throw afresh.
bool hand_over(int st, int mode, bool magnet) {
    const bool due = s_on && s_thrown_tick == s_now - 1 && s_pose == Pose::standing;
    if (due && !magnet && ((st == G1_STATE_IDLE && mode == G1_MODE_IDLE) || st == G1_STATE_CROUCH_SWING)
        && peek<int32_t>(hero_at(OMNI_HERO_ITEM_ID)) == G1_ITEM_WRENCH && wrench_throw::flying()) {
        wrench_throw::show(G1_STATE_CROUCH, G1_MODE_CROUCH, 0);  // (timer 0: not long enough crouched to stand up)
        wrench_throw::press_newest(G1_BUTTON_WRENCH);
        s_game_throw = true;
        s_anim_new = true;
        say(std::string(kName) + ": the game's crouch throw plays it");
        return true;
    }
    if (due) {
        char line[96];
        std::snprintf(line, sizeof line, "%s: the game's crouch throw couldn't start (state 0x%x, mode 0x%x)", kName,
                      static_cast<unsigned>(st), static_cast<unsigned>(mode));
        say(line);
    }
    return false;
}

// The stick pushed: the game is shown him standing for this tick, so its own start from standing runs
// him off at once (the crouch throw would first take two ticks to end, then stand him up for one).
void gives_way(int st, bool magnet) {
    if (s_game_throw && st == G1_STATE_CROUCH_SWING && !magnet && peek<float>(hero_at(OMNI_HERO_STICK)) >= kStill) {
        wrench_throw::show(G1_STATE_IDLE, G1_MODE_IDLE, -1);
        say(std::string(kName) + ": stick pushed, the crouch throw hands over to his run");
    }
}

// The wrench is already out, so the crouch throw's own launch, at animation frame 33, must not throw
// it again. The crouch throw's movement launches it on the tick the frame passes 33 (frame > 33 and
// frame - 33 <= this tick's frame step, hero +0xAAC). On that tick alone the step is shown as none to
// the movement code, and put back after.
void before_movement(int st) {
    s_step_hidden = false;
    s_step = 0.0f;
    if (!s_game_throw) {
        return;
    }
    if (st != G1_STATE_CROUCH_SWING) {
        s_game_throw = st == G1_STATE_CROUCH || st == G1_STATE_IDLE;  // (until the game enters it)
        s_game_throw = s_game_throw && s_now - s_thrown_tick <= 2;
    } else {
        const float frame = peek<float>(hero_at(OMNI_HERO_ANIM_FRAME));
        s_step = peek<float>(hero_at(OMNI_HERO_ANIM_STEP));
        if (frame > kReleaseFrame && frame - kReleaseFrame <= s_step) {
            poke<float>(hero_at(OMNI_HERO_ANIM_STEP), -1.0f);
            s_step_hidden = true;
            say(std::string(kName) + ": the crouch throw's own release skipped (the wrench is out)");
        }
    }
}

void after_movement() {
    if (s_step_hidden && peek<float>(hero_at(OMNI_HERO_ANIM_STEP)) == -1.0f) {
        poke<float>(hero_at(OMNI_HERO_ANIM_STEP), s_step);
    }
    s_step_hidden = false;
}

// The game's crouch throw for a standing throw: its animation's own throw sound (a sound cue of
// sequence 0x1A before the catch) would sound a second time, the wrench having gone with its own
// sound. Each animation advance of that throw, the cues before the catch are moved out of reach (a
// cue sounds when the animation passes its place, the word's high 16 bits, in 16ths of a key) and
// put back after. The catch's cues stay.
//
// Its start, too: the game starts the crouch throw at its first key with a 10-tick blend, a wind-up
// of about 15 ticks before the arm swings through. The wrench has gone at once, so it blends in over
// 3 ticks, as the game does when one crouch throw follows another, and plays its whole wind-up and
// throw, up to the waiting loop, kWindupSpeed times as fast (the speed changed around this advance
// only). Nothing of it is skipped.
void anim_before(bool any, const omni_tick& tick) {
    s_cues_hidden.clear();
    s_speed_changed = false;
    const bool fresh = s_anim_new;
    s_anim_new = false;
    if (!any || !s_game_throw || peek<int32_t>(hero_at(OMNI_HERO_STATE)) != G1_STATE_CROUCH_SWING) {
        return;
    }
    const gaddr moby = peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY));
    const int now_seq = moby != 0 ? peek<std::uint8_t>(moby + OMNI_MOBY_SEQ) : -1;
    const bool blending_in = now_seq == 0xFF && peek<std::uint8_t>(moby + OMNI_MOBY_PREV_SEQ) == kThrowSeq;
    if (now_seq != kThrowSeq && !blending_in) {
        return;
    }
    const gaddr cls = peek<std::uint32_t>(moby + OMNI_MOBY_CLASS);
    const gaddr seq = cls != 0 ? peek<std::uint32_t>(cls + OMNI_CLASS_SEQS + 4 * kThrowSeq) : 0;
    if (seq == 0) {
        return;
    }
    const int keys = peek<std::uint8_t>(seq + OMNI_SEQ_FRAME_COUNT);
    const int cues = peek<std::uint8_t>(seq + OMNI_SEQ_TRIGGER_COUNT);
    const gaddr list = seq + OMNI_SEQ_FRAMES + 4 * static_cast<std::uint32_t>(keys);
    int release = -1;  // the throw sound's place, in 16ths of a key
    for (int i = 0; i < cues; ++i) {
        const gaddr at = list + 4 * static_cast<std::uint32_t>(i);
        const std::uint32_t word = peek<std::uint32_t>(at);
        const int place = static_cast<int32_t>(word) >> 16;
        if (place < kThrowCatchKey * 16) {
            release = release < 0 ? place : std::min(release, place);
            s_cues_hidden.push_back({at, word});
            poke<std::uint32_t>(at, (word & 0xFFFFu) | 0x7FFF0000u);
        }
    }
    if (now_seq == kThrowSeq) {
        // The wind-up and throw, up to the waiting loop (fast, see above), and the catch ("Stance
        // wrench throw: catch speed"), each by its own factor; the waiting loop at the clip's own speed.
        const float at = static_cast<float>(peek<std::uint8_t>(moby + OMNI_MOBY_FRAME)) + peek<float>(moby + OMNI_MOBY_ANIM_TIME);
        const float factor = at < static_cast<float>(kThrowLoopKey)     ? kWindupSpeed
                             : at >= static_cast<float>(kThrowCatchKey) ? s_catch_speed
                                                                        : 1.0f;
        if (factor != 1.0f) {
            s_speed = peek<float>(hero_at(OMNI_HERO_ANIM_SPEED));
            s_speed_factor = factor;
            s_speed_changed = true;
            poke<float>(hero_at(OMNI_HERO_ANIM_SPEED), s_speed * factor);
        }
    }
    if (fresh && blending_in && peek<float>(moby + OMNI_MOBY_ANIM_TIME) == 0.0f) {
        const int start = peek<std::uint8_t>(moby + OMNI_MOBY_NEXT);
        const float rate = std::fmin(1.0f, std::fmax(peek<float>(hero_at(OMNI_HERO_ANIM_RATE)), std::fmax(tick.fs, 0.5f) / 3.0f));
        poke<float>(hero_at(OMNI_HERO_ANIM_RATE), rate);
        char line[96];
        std::snprintf(line, sizeof line, "%s: the crouch throw starts at key %d (release %d/16), blend %.2f", kName,
                      start, release, static_cast<double>(rate));
        say(line);
    }
}

void anim_after() {
    if (s_speed_changed && peek<float>(hero_at(OMNI_HERO_ANIM_SPEED)) == s_speed * s_speed_factor) {
        poke<float>(hero_at(OMNI_HERO_ANIM_SPEED), s_speed);
    }
    s_speed_changed = false;
    for (const HiddenCue& c : s_cues_hidden) {
        poke<std::uint32_t>(c.at, c.word);
    }
    s_cues_hidden.clear();
}

bool standing_for_swing(float frame_time) {
    return peek<int32_t>(hero_at(OMNI_HERO_CONTROL_MODE)) == G1_MODE_IDLE && still(frame_time);
}

Pose this_tick() {
    return s_thrown_tick == s_now ? s_pose : Pose::none;
}

}  // namespace omni_controls::rac1::stance_throw
