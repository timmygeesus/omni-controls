/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: the wrench with Up Your Arsenal's timing, as pure decisions.
 *
 * The idea: every tick of a swing, work out what UYA (Going Commando's code) would do and what the
 * first game is about to do. Where they differ, nudge the first game into UYA's choice - show it a
 * different animation frame, or tell it a new animation is still blending in so it waits - and hide
 * whichever presses would otherwise make the nudge do something extra.
 *
 * Also here: how long Square is remembered outside a swing, the lock-on turn's spring, and the
 * hyper-strike's forward drive. Sources: rac1-decomp's hero transitions and item input, rac2-decomp's
 * equivalents, and both games' attack records (level data).
 */
#ifndef OMNI_MOVE_WRENCH_H
#define OMNI_MOVE_WRENCH_H

#include <math.h>

#include "rac1/data/rac1_numbers.h"
#include "rac1/data/rac2_numbers.h"
#include "rac1/move/run.h"

/* ======== The swings' key frames ======== */

/* One attack record: the Square/X windows count from `first`; Square chains from `open`; X jumps
 * out after `jump`; the swing ends after `exit`. */
typedef struct omni_swing_frames {
    int first;
    int open;
    int jump;
    int exit;
} omni_swing_frames;

/* Records 0-2 are the combo's three swings, 3 the throw; others aren't steered. */
#define OMNI_SWING_RECORDS 4

static inline omni_swing_frames omni_rac1_swing_frames(int record) {
    static const omni_swing_frames table[OMNI_SWING_RECORDS] = {
        {G1_REC0_FIRST, G1_REC0_OPEN, G1_REC0_JUMP, G1_REC0_EXIT},
        {G1_REC1_FIRST, G1_REC1_OPEN, G1_REC1_JUMP, G1_REC1_EXIT},
        {G1_REC2_FIRST, G1_REC2_OPEN, G1_REC2_JUMP, G1_REC2_EXIT},
        {G1_REC3_FIRST, G1_REC3_OPEN, G1_REC3_JUMP, G1_REC3_EXIT},
    };
    const omni_swing_frames none = {0, 0, 0, 0};
    return (record >= 0 && record < OMNI_SWING_RECORDS) ? table[record] : none;
}

static inline omni_swing_frames omni_rac2_swing_frames(int record) {
    static const omni_swing_frames table[OMNI_SWING_RECORDS] = {
        {G2_REC0_FIRST, G2_REC0_OPEN, G2_REC0_JUMP, G2_REC0_EXIT},
        {G2_REC1_FIRST, G2_REC1_OPEN, G2_REC1_JUMP, G2_REC1_EXIT},
        {G2_REC2_FIRST, G2_REC2_OPEN, G2_REC2_JUMP, G2_REC2_EXIT},
        {G2_REC3_FIRST, G2_REC3_OPEN, G2_REC3_JUMP, G2_REC3_EXIT},
    };
    const omni_swing_frames none = {0, 0, 0, 0};
    return (record >= 0 && record < OMNI_SWING_RECORDS) ? table[record] : none;
}

/* ======== One tick of a swing ======== */

/* What a swing's tick looks at. Press ages count polls back (1 = this poll), 0 = not in the pad's
 * history. */
typedef struct omni_swing_view {
    int state;          /* combo (0x13) or throw (0x15) */
    int record;         /* which attack record */
    float frame;        /* the animation frame */
    int blending;       /* a new animation is still blending in */
    int anim_done;      /* the animation finished this tick */
    float stick;
    int timer;          /* ticks in this state */
    int square_age;
    int cross_age;
    int crouch_held;        /* either of the game's crouch buttons */
    int magnet_ground;  /* on magnetic ground: no jumping out of the throw */
    int slip;           /* on slippery ground: no Square */
    int wrench_out;     /* the wrench is thrown and not back yet */
    int open_early;     /* frames sooner the next combo swing may chain (the "Responsive wrench" feel) */
} omni_swing_view;

/* What happens to the swing this tick. */
enum {
    OMNI_SWING_STAY,
    OMNI_SWING_CHAIN,  /* Square: the next swing (or the throw again with crouch held) */
    OMNI_SWING_JUMP,   /* X: jump out */
    OMNI_SWING_RUN,    /* run out */
    OMNI_SWING_STAND,
};

/* The wrench is the item in his hand, out and ready (item id, item state, its moby made): the game
 * only reads Square for the wrench then. Callers add their own conditions on top. */
static inline int omni_wrench_in_hand(int item_id, int item_state, unsigned item_moby) {
    return item_id == G1_ITEM_WRENCH && item_state == G1_ITEM_READY && item_moby != 0;
}

/* Whether a press `age` polls old falls inside a window `n` polls long. */
static inline int omni_press_within(int age, int n) {
    return age > 0 && age <= n;
}

/* A swing's window in polls: two per whole frame past `first`. */
static inline int omni_swing_window(float frame, int first) {
    const int whole = (int)frame;
    return (whole - first) * 2;
}

static inline int omni_clamp_window(int n, int most) {
    if (n < 1) {
        return 1;
    }
    return n > most ? most : n;
}

/* The first game's choice. */
static inline int omni_rac1_swing_outcome(const omni_swing_view* v, const omni_tick* t) {
    const omni_swing_frames f = omni_rac1_swing_frames(v->record);
    const int chain = omni_g1_ticks(G1_WRENCH_CHAIN_WINDOW, t);
    const int throwing = v->state == G1_STATE_CROUCH_SWING;
    const int past_open = !v->blending && v->frame >= (float)f.open;

    /* Throw again: Stance held, late enough into the throw. */
    if (throwing && past_open && v->timer > omni_g1_ticks(G1_THROW_AGAIN_TICKS, t) && v->crouch_held
        && omni_press_within(v->square_age, chain)) {
        return OMNI_SWING_CHAIN;
    }
    /* The next swing. */
    if (past_open && !v->slip
        && omni_press_within(v->square_age, omni_clamp_window(omni_swing_window(v->frame, f.first), chain))) {
        return OMNI_SWING_CHAIN;
    }
    /* Jump out (not from a throw on magnetic ground). */
    if ((float)f.jump < v->frame && !v->blending && !(throwing && v->magnet_ground != 0)
        && omni_press_within(v->cross_age, omni_swing_window(v->frame, f.first))) {
        return OMNI_SWING_JUMP;
    }
    if (!v->blending && (float)f.exit < v->frame) {
        return OMNI_SWING_STAND;
    }
    return OMNI_SWING_STAY;
}

/* UYA's choice. */
static inline int omni_rac2_swing_outcome(const omni_swing_view* v, const omni_tick* t) {
    omni_swing_frames f = omni_rac2_swing_frames(v->record);
    const int chain = omni_g2_ticks(G2_CHAIN_WINDOW, t);
    const int throwing = v->state == G1_STATE_CROUCH_SWING;

    /* UYA's own swing frames aren't known; the combo can chain a little sooner, by feel, but never
     * before the swing's first frame. */
    if (v->state == G1_STATE_WRENCH_COMBO && v->open_early > 0) {
        f.open = f.open - v->open_early;
        if (f.open < f.first) {
            f.open = f.first;
        }
    }

    if (!v->wrench_out && !v->slip && !v->blending && v->frame >= (float)f.open) {
        if (throwing && v->timer >= omni_g2_ticks(G2_THROW_AGAIN_TICKS, t) && v->crouch_held
            && omni_press_within(v->square_age, chain)) {
            return OMNI_SWING_CHAIN;
        }
        if (omni_press_within(v->square_age, omni_clamp_window(omni_swing_window(v->frame, f.first), chain))) {
            return OMNI_SWING_CHAIN;
        }
    }

    if ((float)f.jump < v->frame && !v->blending && !(throwing && v->magnet_ground != 0)) {
        const int window = throwing ? omni_g2_ticks(G2_THROW_JUMP_WINDOW, t) : omni_swing_window(v->frame, f.first);
        if (omni_press_within(v->cross_age, window)) {
            return OMNI_SWING_JUMP;
        }
    }

    if (v->blending) {
        return OMNI_SWING_STAY;
    }
    /* Late in the swing a strong stick runs out. */
    if (v->frame > G2_THROW_RUN_FRAME && v->stick > G2_THROW_RUN_STICK) {
        return OMNI_SWING_RUN;
    }
    if ((float)f.exit < v->frame) {
        if (v->stick > G2_RUN_OUT_STICK) {
            return OMNI_SWING_RUN;
        }
        if (v->anim_done || (float)(f.exit + G2_EXIT_IDLE_FRAMES) < v->frame) {
            return OMNI_SWING_STAND;
        }
    }
    return OMNI_SWING_STAY;
}

/* ======== Nudging the first game ======== */

enum {
    OMNI_NUDGE_NONE,
    OMNI_NUDGE_FRAME,  /* show it `frame` as the animation frame */
    OMNI_NUDGE_HOLD,   /* tell it a new animation is blending in, so it leaves the swing alone */
};

/* The plan for one tick: both games' choices, the nudge, and how many polls of Square and X to
 * hide from the game while it decides (so the nudged frame doesn't trigger anything else). */
typedef struct omni_swing_plan {
    int rac2_does;
    int rac1_does;
    int nudge;
    float frame;
    int hide_square;
    int hide_cross;
} omni_swing_plan;

static inline omni_swing_plan omni_swing_plan_for(const omni_swing_view* v, const omni_tick* t) {
    omni_swing_plan p = {OMNI_SWING_STAY, OMNI_SWING_STAY, OMNI_NUDGE_NONE, 0.0f, 0, 0};
    const int combo_or_throw = v->state == G1_STATE_WRENCH_COMBO || v->state == G1_STATE_CROUCH_SWING;
    if (!combo_or_throw || v->record < 0 || v->record >= OMNI_SWING_RECORDS) {
        return p;
    }

    p.rac2_does = omni_rac2_swing_outcome(v, t);
    p.rac1_does = omni_rac1_swing_outcome(v, t);

    /* Already agreed - or the first game stands now and starts the run next tick anyway. */
    if (p.rac2_does == p.rac1_does || (p.rac2_does == OMNI_SWING_RUN && p.rac1_does == OMNI_SWING_STAND)) {
        return p;
    }

    const omni_swing_frames f = omni_rac1_swing_frames(v->record);
    omni_swing_view what_if = *v;

    switch (p.rac2_does) {
        case OMNI_SWING_CHAIN:
            /* Chain sooner: show the frame where the first game's own chain opens, if that's later
             * and its window still takes this Square. */
            what_if.frame = (float)f.open;
            if (what_if.frame > v->frame && omni_rac1_swing_outcome(&what_if, t) == OMNI_SWING_CHAIN) {
                p.nudge = OMNI_NUDGE_FRAME;
                p.frame = what_if.frame;
            }
            return p;

        case OMNI_SWING_JUMP: {
            /* Jump sooner: the first frame past the jump frame whose window reaches back to this X,
             * with Square hidden so the frame doesn't chain instead. */
            int frame = f.jump + 1;
            const int reaches = f.first + (v->cross_age + 1) / 2;
            if (frame < reaches) {
                frame = reaches;
            }
            what_if.frame = (float)frame;
            what_if.square_age = 0;
            if (omni_rac1_swing_outcome(&what_if, t) == OMNI_SWING_JUMP) {
                p.nudge = OMNI_NUDGE_FRAME;
                p.frame = what_if.frame;
                p.hide_square = omni_g1_ticks(G1_WRENCH_CHAIN_WINDOW, t);
            }
            return p;
        }

        case OMNI_SWING_RUN:
        case OMNI_SWING_STAND:
            /* Leave sooner: half a frame past the exit (unless already past it), presses hidden. */
            what_if.frame = v->frame > (float)f.exit ? v->frame : (float)f.exit + 0.5f;
            what_if.square_age = 0;
            what_if.cross_age = 0;
            if (omni_rac1_swing_outcome(&what_if, t) == OMNI_SWING_STAND) {
                p.nudge = OMNI_NUDGE_FRAME;
                p.frame = what_if.frame;
                p.hide_square = omni_g1_ticks(G1_WRENCH_CHAIN_WINDOW, t);
                p.hide_cross = 30; /* the whole press history */
            }
            return p;

        default:
            /* UYA stays in the swing where the first game would leave: make it wait. */
            what_if.blending = 1;
            if (omni_rac1_swing_outcome(&what_if, t) == OMNI_SWING_STAY) {
                p.nudge = OMNI_NUDGE_HOLD;
            }
            return p;
    }
}

/* ======== Square outside a swing (first swing, hyper-strike) ======== */

typedef struct omni_square_view {
    int state;
    int control_mode;
    int timer;
    int rail_land;        /* landing on a rail counts as being on foot */
    int high_jump_late;   /* 3 when the high jump takes Square two frames later */
    float frame;
    int slip;
} omni_square_view;

/* How many polls each game remembers Square for, right now (0 = it doesn't take Square). */
typedef struct omni_square_windows {
    int rac1;
    int rac2;
} omni_square_windows;

/* The airborne states where the first game takes Square: jumps, landing and falls, the double jump
 * late on, and the high jump late on. */
static inline int omni_air_takes_square(const omni_square_view* v) {
    switch (v->state) {
        case G1_STATE_DOUBLE_JUMP:
            return v->frame > 32.0f;
        case G1_STATE_HIGH_JUMP:
            return v->high_jump_late != 3 ? v->frame > 18.0f : v->frame > 20.0f;
        case G1_STATE_JUMP:
        case G1_STATE_RUN_JUMP:
        case G1_STATE_PACK_GLIDE:
        case G1_STATE_FALL:
        case G1_STATE_ITEM_RELEASE_FALL:
        case G1_STATE_WALL_JUMP:
            return 1;
        default:
            return 0;
    }
}

static inline omni_square_windows omni_square_windows_for(const omni_square_view* v, const omni_tick* t) {
    omni_square_windows w = {0, 0};
    const int on_foot = v->control_mode < 2 || (v->control_mode == G1_MODE_JUMP && v->rail_land != 0);
    if (on_foot) {
        if (!v->slip) {
            w.rac1 = omni_g1_ticks(G1_WRENCH_WINDOW, t);
            w.rac2 = omni_g2_ticks(G2_WRENCH_WINDOW, t);
        }
        return w;
    }
    if (omni_air_takes_square(v) && v->timer > omni_g1_ticks(G1_WRENCH_AIR_TICKS, t)) {
        const int late = v->state == G1_STATE_HIGH_JUMP || v->state == G1_STATE_DOUBLE_JUMP;
        if (late) {
            w.rac1 = omni_g1_ticks(G1_WRENCH_AIR_LATE_WINDOW, t);
            w.rac2 = omni_g2_ticks(G2_WRENCH_AIR_LATE_WINDOW, t);
        } else {
            w.rac1 = omni_g1_ticks(G1_WRENCH_AIR_WINDOW, t);
            w.rac2 = omni_g2_ticks(G2_WRENCH_AIR_WINDOW, t);
        }
    }
    return w;
}

/* ======== The combo carries on (Responsive wrench) ======== */

/* Whether a swing asked for is UYA's next swing after a short break: the state before this one was a swing and this
 * one (not a swing: from a swing the game decides itself, as UYA) has lasted under UYA's 27 frames. */
static inline int omni_uya_combo_carries_on(int asked, int state, int prev_state, int timer, const omni_tick* t) {
    return asked == G1_STATE_WRENCH_COMBO && state != G1_STATE_WRENCH_COMBO && prev_state == G1_STATE_WRENCH_COMBO
           && timer < omni_g2_ticks(G2_COMBO_RETURN_TICKS, t);
}

/* ======== The throw's start (Responsive movement: UYA's crouch) ======== */

/* Whether a swing the first game asks for is UYA's throw instead: Square on the ground with the crouch button held,
 * standing or running (not looking or crouched: the crouch throws on its own), or the combo's next swing; the wrench in
 * hand. The first game throws only from the crouch, so he crouched first. */
static inline int omni_uya_throw_instead(int asked, int state, int mode, int crouch_held, int air_frames, int item_id,
                                         int wrench_out) {
    if (asked != G1_STATE_WRENCH_COMBO || !crouch_held || item_id != G1_ITEM_WRENCH || wrench_out) {
        return 0;
    }
    if (mode == G1_MODE_IDLE || mode == G1_MODE_RUN) {
        return state != G1_STATE_LOOK && state != G1_STATE_CROUCH;
    }
    return state == G1_STATE_WRENCH_COMBO && mode == G1_MODE_ATTACK && air_frames == 0;
}

/* The throw's blend in as UYA's, in 60ths of a second, from the first game's (`game_ticks`, its ticks); 0: not one of
 * its three. Only the first differs (10 against 5); all are timed the same on every disc. */
static inline int omni_uya_throw_blend(int game_ticks, const omni_tick* t) {
    if (game_ticks == omni_g1_ticks(G1_THROW_BLEND, t)) {
        return G2_THROW_BLEND;
    }
    if (game_ticks == omni_g1_ticks(G1_THROW_BLEND_AGAIN, t)) {
        return G2_THROW_BLEND_AGAIN;
    }
    if (game_ticks == omni_g1_ticks(G1_THROW_BLEND_LOOK, t)) {
        return G2_THROW_BLEND_LOOK;
    }
    return 0;
}

/* A Square UYA would still remember but the first game has forgotten: the mod re-presses it. */
static inline int omni_square_buffered(omni_square_windows w, int age) {
    return omni_press_within(age, w.rac2) && !omni_press_within(age, w.rac1);
}

/* ======== The lock-on turn and the hyper-strike ======== */

/* If the game's turn call is the first game's wrench lock-on spring (all three values within 1%),
 * swap in UYA's (the throw has its own accel) and return 1; any other turn returns 0. */
static inline int omni_wrench_lockon_turn(int state, omni_spring in, const omni_tick* t, omni_spring* out) {
    const float rac1_limit = G1_WRENCH_TURN_LIMIT * t->ft;
    const float rac1_damp = G1_WRENCH_TURN_DAMP * t->fs2;
    const float rac1_accel = G1_WRENCH_TURN_ACCEL * t->fs2;
    const int differs = fabsf(in.limit - rac1_limit) > rac1_limit * 0.01f
                        || fabsf(in.damp - rac1_damp) > rac1_damp * 0.01f
                        || fabsf(in.accel - rac1_accel) > rac1_accel * 0.01f;
    if (differs) {
        return 0;
    }
    const float uya_accel = state == G1_STATE_CROUCH_SWING ? G2_THROW_TURN_ACCEL : G2_WRENCH_TURN_ACCEL;
    out->accel = in.accel * (g2_spring(uya_accel, t) / rac1_accel);
    out->damp = in.damp * (g2_spring(G2_WRENCH_TURN_DAMP, t) / rac1_damp);
    out->limit = in.limit * (g2_turn_limit(G2_WRENCH_TURN_LIMIT, t) / rac1_limit);
    return 1;
}

/* The hyper-strike drives forward while high above the ground, toward a target or early on. */
static inline int omni_slam_drives(float ground_distance, int has_target, int timer, const omni_tick* t) {
    if (!(ground_distance > G2_SLAM_DRIVE_HEIGHT)) {
        return 0;
    }
    return has_target || timer < omni_g2_ticks(G2_SLAM_DRIVE_TICKS, t);
}

static inline float omni_slam_drive_speed(const omni_tick* t) {
    return g2_speed(G2_SLAM_DRIVE, t);
}

/* ======== The hyper-strike out of the packs' long jumps (Responsive wrench) ======== */

/* In a jump both games let Square break it off with the hyper-strike, but not in the packs' long jumps. Here they do
 * too, by the first game's rule for its jumps: after its first ticks, the press remembered a while, off the ground, no
 * grind rail to land on. One line a long jump: how high over the ground he must still be once past the top (0.57 in the
 * game's jumps; the Thruster-Pack's skims the ground, 0.4 to 0.9 high, so it needs less: the strike itself rises).
 * The packs' high jumps are lines of the same rule (1.2.664), marked `high`: they have their own switch. */
typedef struct omni_long_jump {
    int state;
    float low;
    int high; /* a high jump (its switch: high_jump_hyper_strike), not a long jump (long_jump_hyper_strike) */
} omni_long_jump;

#define OMNI_LONG_JUMPS 4

static inline const omni_long_jump* omni_long_jump_for(int state) {
    static const omni_long_jump table[OMNI_LONG_JUMPS] = {
        {G1_STATE_PACK_JUMP, G1_STRIKE_LOW, 0},            /* the Heli-Pack's long jump */
        {G1_STATE_PACK_LONG_JUMP, G1_STRIKE_LOW_SKIM, 0},  /* the Thruster-Pack's long jump */
        {G1_STATE_HELI_HIGH_JUMP, G1_STRIKE_LOW, 1},       /* the Heli-Pack's high jump */
        {G1_STATE_THRUSTER_HIGH_JUMP, G1_STRIKE_LOW, 1},   /* the Thruster-Pack's high jump */
    };
    for (int i = 0; i < OMNI_LONG_JUMPS; ++i) {
        if (table[i].state == state) {
            return &table[i];
        }
    }
    return 0;
}

typedef struct omni_strike_view {
    int state;
    int timer;       /* ticks into the jump */
    int square_age;  /* polls back (1 = this poll), 0 = not in the pad's history */
    int wrench;      /* in his hand, ready, not thrown */
    int locked;      /* the game takes no item use now */
    int landed;      /* landing already */
    int rail;        /* a grind rail within reach */
    int past_apex;
    float ground;    /* his height over the ground */
} omni_strike_view;

static inline int omni_long_jump_strikes(const omni_strike_view* v, const omni_tick* t) {
    const omni_long_jump* jump = omni_long_jump_for(v->state);

    if (!jump || !v->wrench || v->locked || v->landed || v->rail) {
        return 0;
    }
    return v->timer > omni_g1_ticks(G1_WRENCH_AIR_TICKS, t)
           && omni_press_within(v->square_age, omni_g2_ticks(G2_WRENCH_AIR_WINDOW, t))
           && v->ground > (v->past_apex ? jump->low : G1_STRIKE_LOW_RISING);
}

#endif /* OMNI_MOVE_WRENCH_H */
