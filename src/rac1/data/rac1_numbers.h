/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: the first game's own numbers that the mod reads, compares with or replaces.
 *
 * Units: speeds and accelerations are per second (rac1 scales them by the frame time, or its
 * square); "ticks" and "polls" are counted at 60 Hz and the game stretches them on PAL
 * (scale_ticks). Where to find each group in rac1-decomp is named in its heading; "level data"
 * means a table inside the level programs rather than in code.
 *
 * Names start G1_ ("game 1": the first Ratchet & Clank, which the mod runs on).
 */
#ifndef OMNI_RAC1_NUMBERS_H
#define OMNI_RAC1_NUMBERS_H

/* ======== The pad's sticks (Pad_ProcessReport, ELF 0x2182B0) ======== */

/* Each stick axis is read on its own from its report byte b: a = |b - G1_STICK_MIDDLE|; under
 * G1_STICK_DEAD it is 0, else (a - G1_STICK_DEAD) / G1_STICK_RANGE, at most 1, minus when b is under
 * the middle. So the game expects a square gate: a stick only 0.71 out on both axes (a circle's
 * diagonal) reads as 0.55 each. */
#define G1_STICK_MIDDLE 127
#define G1_STICK_DEAD 48
#define G1_STICK_RANGE 76

/* The Swingshot's rope reels in to this length after a grab (hero +0x9A4; the owner's swing logs, 1.2.413-1.2.432:
   7.00 on every swing point met). */
#define G1_SWING_ROPE_REELED 7.0f

/* ======== Running and stopping (hero_update_movement, hero_update_transitions) ======== */

#define G1_RUN_BRAKE 8.5f          /* the run's slow-down step */
#define G1_TURNAROUND_BRAKE 17.0f  /* ...doubled while turning round */
#define G1_IDLE_BRAKE 12.6f        /* braking to a stand: idle */
#define G1_STOP_BRAKE 12.0f        /* ...the skid (STOP) */
#define G1_CROUCH_BRAKE 6.48f      /* ...crouching */
#define G1_EXIT_STOP_SPEED 2.7f    /* letting go above this speed skids; below it, idle... */
#define G1_EXIT_IDLE_TICKS 25      /* ...after this many ticks */

/* ======== Jumps (HeroEnterMoveState, hero_move_state_velocity) ======== */

#define G1_AIR_STICK_SPEED 5.7f          /* how fast the stick moves him in the air */
#define G1_DOUBLE_JUMP_AIR_SPEED 3.5f    /* ...in the double jump */
/* The standing throw (hero state G1_STATE_STANDING_GLOVE_THROW, sequence 0x2C: the Bomb Glove's; item input L00 0x229100, 0x227F28): the
 * game ends it only at its animation's end (~23 ticks; the stick is ignored). Its bomb leaves the hand when the
 * hero's animation frame (OMNI_HERO_ANIM_FRAME) reaches G1_STAND_THROW_RELEASE (log 1.2.212: frame 18.0). */
#define G1_STAND_THROW_RELEASE 18.0f
#define G1_ITEM_FIRE_POLLS 7
/* The gloves' fire case (L00 0x22906C) also fires on fire *held* (no press) while the item has been out
   more than G1_GLOVE_HELD_FIRE_FROM and under G1_GLOVE_HELD_FIRE_UNTIL ticks (NTSC ticks, through 0x1FEED0):
   held through a glove coming out, it fires (or, empty, clicks) each of those ticks. */
#define G1_GLOVE_HELD_FIRE_FROM 8
#define G1_GLOVE_HELD_FIRE_UNTIL 17
/* The sound index an empty glove (and gun) clicks with, on the item in hand (L00 0x2291A0, 0x228F98). */
#define G1_GLOVE_EMPTY_SOUND 0   /* the game's "fire pressed" window for an item (pad_pressed_within, L00 0x229040) */
/* The menus' sounds: entries of the sound table of class G1_CLASS_MENU_SOUNDS, whose mobys the pause menu makes when
   it opens (L00 0x2776FC) and plays them on (L00 0x278A44 and on): their index in it, and the flags the menus play
   them with. */
#define G1_CLASS_MENU_SOUNDS 1138
#define G1_MENU_SOUND_SELECT 0
#define G1_MENU_SOUND_CURSOR 1           /* the cursor moving down a list */
#define G1_MENU_SOUND_DENIED 2
#define G1_MENU_SOUND_OPEN 3
#define G1_MENU_SOUND_PAGE 4
#define G1_MENU_SOUND_FLAGS 17
/* The game mode word (addresses.h game_mode, with a level loaded): the pause or main menu. */
#define G1_GAME_MODE_MENU 3
/* ...the game stopped with a message or a question over the level (mode_freeze_init, 0x1FBC80): the level is drawn as it
   was and nothing in it runs. Another mod may pause the game this way too. */
#define G1_GAME_MODE_MESSAGE 4
/* ...a vendor's menu: VendorOpenMenu sets it (L00 0x29BCD0), buying or leaving puts 0 back (0x29BF4C, 0x29C30C). */
#define G1_GAME_MODE_VENDOR 5
/* Where the follow camera stands on every level while nothing asks otherwise (follow_camera_init): behind him, over his
   feet, and the height over them it looks at. */
#define G1_CAMERA_REST_DISTANCE 4.64f
#define G1_CAMERA_REST_HEIGHT 2.0f
#define G1_CAMERA_REST_LOOK 1.5f
/* Full tilt of its stick, radians (follow_camera_turn_and_pitch; past the dead zone G1_CAMERA_PITCH_DEAD). */
#define G1_CAMERA_FULL_TILT 0.69813170f
/* The planets the mod names (the game's level numbers). */
#define G1_LEVEL_KERWAN 3
#define G1_LEVEL_ORXON 10
/* The level's cameras that steer the follow camera from a box and are never the running one (OMNI_CAMERA_KIND; rac1-decomp
   volume_camera_swing, volume_camera_aim). */
#define G1_CAMERA_SWING_VOLUME 17        /* turns it, or puts it at a distance and height */
#define G1_SWING_VOLUME_CUT 5            /* ...its type that puts it there at once and holds it (a landing's view) */
#define G1_CAMERA_AIM_VOLUME 23          /* holds it at a place, looking at him (a landing's view) */
#define G1_RUN_JUMP_WINDOW 9             /* X remembered this many ticks while running */
#define G1_IDLE_JUMP_WINDOW 7            /* ...while standing */
#define G1_RUN_JUMP_AIR_TICKS 4          /* X still jumps this long after running off an edge */
#define G1_JUMP_CROUCH_TICKS 7           /* Jump, then the crouch's button: the pack's long jump under this many ticks */
#define G1_JUMP_CROUCH_POLLS 2           /* ...the button pressed within this many polls */
#define G1_LAND_JUMP_AIR_TICKS 4         /* the jump out of a landing: off the ground under this many ticks */
#define G1_FLIP_DRIFT 4.2f               /* the high jump's sideways drift goal (state 0xB) */
#define G1_FLIP_DRIFT_STEP 8.0f          /* ...and how fast it gets there */
#define G1_FLIP_DRIFT_LANDING_TICKS 12   /* near landing the drift goal drops to 0 */

/* ======== The wrench (process_hero_equipped_item_input, hero_update_transitions) ======== */

#define G1_WRENCH_WINDOW 7              /* Square remembered when standing or running (polls) */
#define G1_WRENCH_AIR_TICKS 10          /* in a jump, Square counts from this tick... */
#define G1_WRENCH_AIR_WINDOW 10         /* ...remembered this long */
#define G1_WRENCH_AIR_LATE_WINDOW 18    /* ...or this long in the high and double jumps */
#define G1_STRIKE_LOW_RISING 0.1f       /* the hyper-strike needs him this high over the ground on the way up... */
#define G1_STRIKE_LOW 0.57f             /* ...and this high past the top (lower, Square is a swing) */
#define G1_STRIKE_LOW_SKIM 0.25f        /* (chosen, 1.2.575) ...in the Thruster-Pack's long jump, which skims the ground */
#define G1_WRENCH_CHAIN_WINDOW 15       /* the longest window for chaining swings */
#define G1_THROW_AGAIN_TICKS 30         /* the throw can repeat after this */
/* The throw's blend in, in scale_ticks (state 0x15's entry, L00 0x2266B4): 10, 3 from another throw, 17 from the
 * look state. Entered only from the crouch (one caller, 0x22CD34). */
#define G1_THROW_BLEND 10
#define G1_THROW_BLEND_AGAIN 3
#define G1_THROW_BLEND_LOOK 17
#define G1_WRENCH_TURN_ACCEL 0.05f      /* the swing's lock-on turn spring */
#define G1_WRENCH_TURN_DAMP 0.2f
#define G1_WRENCH_TURN_LIMIT 15.009831f
#define G1_ITEM_READY 2                 /* hero +0x10B4 (OMNI_HERO_ITEM_STATE): the item in hand is out and ready */
#define G1_ITEM_HANDS_BOTH 2            /* hero +0x20AB (OMNI_HERO_ITEM_HANDS): held in both hands (0 loose, 1 one hand) */
#define G1_ITEM_WRENCH 8                /* the wrench's item id */
#define G1_ITEM_SUCK_CANNON 9           /* the Suck Cannon's item id */
#define G1_ITEM_BOMB_GLOVE 10           /* the Bomb Glove's item id */
#define G1_ITEM_MINE_GLOVE 17
#define G1_ITEM_GLOVE_OF_DOOM 20
#define G1_ITEM_DECOY_GLOVE 25
#define G1_ITEM_VISIBOMB 13
#define G1_ITEM_TAUNTER 14
#define G1_ITEM_PYROCITOR 16
#define G1_ITEM_WALLOPER 18
#define G1_ITEM_TESLA_CLAW 19
#define G1_ITEM_MORPH_O_RAY 21
#define G1_ITEM_HYDRODISPLACER 22
#define G1_ITEM_TRESPASSER 26
/* The packs on his back (hero +0x11A8). The game puts the Hydro-Pack there by itself in the water. */
#define G1_DOUBLE_JUMP_LIFT_TICKS 8     /* a double jump's lift pushes for its first 8 ticks (60 Hz) */
#define G1_JUMP_APEX_SPEED 0.001f       /* a jump is past its top once his upward speed is under this */
#define G1_ITEM_HELI_PACK 2
#define G1_ITEM_THRUSTER_PACK 3
#define G1_PACK_ON 2                    /* hero +0x11A4 (OMNI_HERO_PACK_STATE): the pack is on his back and usable */
#define G1_ITEM_NONE 0x26               /* the item id asked for to empty his hands */
#define G1_WRENCH_FLYING 10             /* the wrench's moby state while it flies */
#define G1_SOUND_GLOVE_THROW 0x1A       /* the gloves' throw sound, in their class's sound table */
#define G1_ITEM_HYDRO_PACK 4
#define G1_ITEM_DRONE_DEVICE 24
#define G1_ITEM_DEVASTATOR 11           /* the Devastator's item id */
#define G1_ITEM_BLASTER 15              /* the Blaster's item id */
#define G1_ITEM_RYNO 23                 /* the R.Y.N.O.'s item id (class 0x1C6 in the item table, L00 0x1ABF0 in the file, 76 bytes an item) */

/* The item demos (the disc's global lump ratchet_sequences, one file an item, WAD-packed): one
 * sequence record each for Ratchet's skeleton, pointers relative to the file. Files 3, 7, 8, 14
 * and 15 all start and end in the same pistol-holding pose; 3 is the Blaster's long spin (9 s, its
 * keys with their own rates), which the pause menu plays before 7, its holding loop (the owner's
 * look, 1.2.105). The item table holds no demo number, so each is named by the owner's eye in game
 * (the demo browser, demo_idle.cpp). Known so far (add each one the owner names, right or wrong
 * guess, here):
 *   3  Blaster: the long spin (1.2.106)
 *   7  Blaster: the holding loop after the spin (1.2.105)
 *   23 Morph-o-Ray (1.2.109, tried as the R.Y.N.O.'s) */
#define G1_DEMO_COUNT 28
#define G1_DEMO_BLASTER_SPIN 3
#define G1_DEMO_BLASTER_HOLD 7
#define G1_DEMO_MORPH_O_RAY 23
/* The R.Y.N.O.'s: not known yet (-1: its idle plays nothing until the owner finds it). */
#define G1_DEMO_RYNO -1

/* The crouch throw's animation (sequence 0x1A, state 0x15's): the wind-up and throw up to its
 * waiting loop, the loop while the wrench flies, and the catch from its catch key on. */
#define G1_THROW_SEQ 0x1A
#define G1_THROW_LOOP_FIRST 6
#define G1_THROW_LOOP_LAST 21
#define G1_THROW_CATCH_KEY 26

/* The wrench animation's key frames for each attack record (level data: attack_records,
 * PAL 0x0017BD28, NTSC-U 0x0017BC28; the same in every level). Records 0-2 are the combo's three
 * swings, 3 is the throw. FIRST: the Square window counts from here; OPEN: the next swing may
 * chain from here; JUMP: X cancels after here; EXIT: the swing is over after here. */
#define G1_REC0_FIRST 19
#define G1_REC0_OPEN 26
#define G1_REC0_JUMP 24
#define G1_REC0_EXIT 31
#define G1_REC1_FIRST 7
#define G1_REC1_OPEN 12
#define G1_REC1_JUMP 13
#define G1_REC1_EXIT 23
#define G1_REC2_FIRST 16
#define G1_REC2_OPEN 23
#define G1_REC2_JUMP 19
#define G1_REC2_EXIT 21
#define G1_REC3_FIRST 83
#define G1_REC3_OPEN 88
#define G1_REC3_JUMP 87
#define G1_REC3_EXIT 91

/* ======== The Active Camera (Vanilla) (follow_camera_turn_and_pitch, follow_camera_orbit) ======== */

/* The yaw a tick at full right stick for each camera speed option, in radians (1.0, 1.3 and 1.6
 * degrees; level data, follow_camera_yaw_rate_table). The game doesn't stretch these on PAL. */
#define G1_CAMERA_SPEED_SLOW 0.017453292f
#define G1_CAMERA_SPEED_MEDIUM 0.02268928f
#define G1_CAMERA_SPEED_FAST 0.027925268f
#define G1_CAMERA_PITCH_DEAD 0.3f          /* right stick y dead zone for pitching */
#define G1_CAMERA_PITCH_TRACKING 0.02f     /* pitch aim: step away from the middle... */
#define G1_CAMERA_PITCH_RETURN 0.01f       /* ...and back */
#define G1_CAMERA_PITCH_STEP 0.030543262f  /* the pitch's own step a tick (1.75 degrees) */
#define G1_CAMERA_SPRING_ACCEL 0.015f      /* the orbit's yaw and pitch spring */
#define G1_CAMERA_SPRING_DAMP 0.2f

/* ======== Ids ======== */

/* Vehicle mode (hero +0x20A4): Ratchet on foot is 0. */
enum {
    G1_VEHICLE_CLANK = 1,
    G1_VEHICLE_GIANT_CLANK = 2,
};

/* Clank's states, so the mod can stay out of his way. */
enum {
    G1_STATE_CLANK_IDLE = 0x43,
    G1_STATE_CLANK_RUN = 0x44,
    G1_STATE_CLANK_FALL = 0x45,
    G1_STATE_CLANK_JUMP = 0x49,
    G1_STATE_CLANK_LEDGE_JUMP = 0x4C,
    G1_STATE_CLANK_GLIDE = 0x4F,
    G1_STATE_CLANK_RUN_ALT = 0x50,
    G1_STATE_CLANK_PUNCH = 0x51,
};

/* Ratchet's states (hero +0x2084; rac1-decomp enums/hero_state.h). */
enum {
    G1_STATE_IDLE = 0x0,
    G1_STATE_LOOK = 0x1,
    G1_STATE_RUN = 0x2,
    G1_STATE_STOP = 0x3,
    G1_STATE_CROUCH = 0x4,
    G1_STATE_FALL = 0x6,
    G1_STATE_JUMP = 0x7,
    G1_STATE_PACK_GLIDE = 0x8,  /* the heli/thruster pack glide, X held in the air (rac1-decomp calls it LAND) */
    G1_STATE_RUN_JUMP = 0x9,
    G1_STATE_PACK_JUMP = 0xA,
    G1_STATE_HIGH_JUMP = 0xB,
    G1_STATE_UNUSED_JUMP = 0xC,            /* a jump nothing starts */
    G1_STATE_THRUSTER_HIGH_JUMP = 0xD,
    G1_STATE_DOUBLE_JUMP = 0xE,
    G1_STATE_HELI_HIGH_JUMP = 0xF,
    G1_STATE_PACK_LONG_JUMP = 0x10,
    G1_STATE_WALL_JUMP = 0x11,             /* kicking off a wall, each kick (the follow camera's check, L00 0x2E65B4) */
    G1_STATE_WATER_JUMP = 0x12,            /* out of the water, from its surface */
    G1_STATE_WRENCH_COMBO = 0x13,
    G1_STATE_WRENCH_SLAM = 0x14,
    G1_STATE_CROUCH_SWING = 0x15,          /* the wrench throw */
    G1_STATE_ITEM_BUTTON_RELEASE_WAIT = 0x17,
    G1_STATE_LEDGE_JUMP = 0x1C,            /* up off a ledge he hangs on */
    G1_STATE_LOOK_RELEASE_WAIT = 0x1E,
    G1_STATE_STANDING_GLOVE_THROW = 0x23,
    G1_STATE_GRAPPLE_FIRED = 0x24,         /* the Swingshot fired at a grapple point, before the pull (log 1.2.398: ~33 ticks) */
    G1_STATE_GRAPPLE_PULL = 0x25,          /* ...pulled to it (then 6, the fall) */
    G1_STATE_SWINGSHOT_LINE = 0x2C,        /* on the Swingshot's line (the owner's 1.2.396 log: 0xE -> 0x2C on catching it) */
    G1_STATE_ITEM_RELEASE_FALL = 0x2D,     /* also mid-swing on the Swingshot's line (0x2C <-> 0x2D; ends in 0, 8) */
    G1_STATE_SINK_JUMP = 0x3C,             /* the hurt jump up out of what he sinks in */
    G1_STATE_MAGNET_WALK = 0x3F,           /* Magneboots */
    G1_STATE_GIANT_CLANK_JUMP = 0x5E,
    G1_STATE_RESPAWN_JUMP = 0x69,          /* the jump out of the wait after a respawn */
    G1_STATE_MAGNET_WRENCH = 0x70,
    G1_STATE_MAGNET_HOP = 0x71,
    G1_STATE_RUN_WADING = 0x73,
    G1_STATE_FATAL_FALL = 0x77,            /* fallen off the level: two seconds of it, then the respawn */
    G1_STATE_OWN_STRAFE = 0x81,
};

/* The Swingshot item (class 208, SwingshotUpdate L00 0x2C74B8): its own state (moby +0x20) while it grapples.
 * The hook (class 209, item vars +0x14) is moved by it, 24/s (48/s with him over 2 above the ground). */
#define G1_CLASS_SWINGSHOT 208
#define G1_GRAPPLE_FIRE_SEQ 0x2F  /* his animation entering 0x24 (HeroStartAnim(0x2F, 2, 5 ticks), L00 0x22428C) */
#define G1_GRAPPLE_FIRE_LOOP_FIRST 10  /* ...its loop keys while in 0x24 (L00 0x232E60(10, 14) at the entry): the arm up */
#define G1_GRAPPLE_FIRE_LOOP_LAST 14
#define G1_ITEM_SWINGSHOT 12  /* its item id (hero +0x10B8; 0x24's transition tests it) */
enum {
    G1_ROPE_FLYING = 2,      /* the hook flies to the grapple target (hero in 0x24) */
    G1_ROPE_ARRIVED = 3,     /* ...it reached it */
    G1_ROPE_TIGHTENING = 4,  /* ...the rope tightens (~5 ticks); then, the button held, he is put in 0x25 */
    G1_ROPE_PULLING = 5,     /* ...while he is pulled */
};

/* A level face's surface type: the low five bits of a line hit's `surface` (the game's CollType). */
#define G1_SURFACE_TYPE 0x1F
#define G1_SURFACE_WATER 0
/* The eye counts as under water below the surface plus this (L00 0x1ED220). */
#define G1_UNDERWATER_MARGIN 0.04f

/* What Rilgar's big fish does (class 35's state, moby +0x20; L05 0x2D28D0): one kind swims round its path, the other waits
 * unseen, counting down while he swims on the surface, and eats him at 0. */
enum {
    G1_FISH_SWIMS = 1,
    G1_FISH_WAITS = 2,
    G1_FISH_ATTACKS = 3,
};

/* What pulls him down (hero +0x20B3; the way it pulls: OMNI_HERO_GRAVITY_DIR). */
enum {
    G1_GRAVITY_WORLD = 0,
    G1_GRAVITY_METAL = 1,   /* the Magneboots' metal: into the surface he stands on */
    G1_GRAVITY_POINT = 2,   /* toward a point */
};

/* Control modes (hero +0x208C) that count as on foot. */
enum {
    G1_MODE_IDLE = 0x0,
    G1_MODE_RUN = 0x1,
    G1_MODE_FALL = 0x2,
    G1_MODE_LEDGE = 0x3,  /* hanging on and shimmying along a ledge, state 0x18 (the owner's 1.2.398 log; not on foot) */
    G1_MODE_JUMP = 0x4,
    G1_MODE_LAND = 0x5,
    G1_MODE_ATTACK = 0x6,
    G1_MODE_HURT = 0x7, /* every hit's state (0x16, 0x46, 0x56, 0x5D, 0x75, 0x76) sets it on entry (L00 0x223550) */
    G1_MODE_ITEM_RELEASE_WAIT = 0x8,
    G1_MODE_NO_CONTROL = 0x9,   /* something else moves him, or he stands still */
    G1_MODE_PUSHBACK = 0xA,
    G1_MODE_UNKNOWN_B = 0xB,    /* what it is for is not known */
    G1_MODE_CROUCH = 0xC,
    G1_MODE_GRAPPLE = 0xD, /* the Swingshot pulling him to a grapple point (not on foot) */
    G1_MODE_SWING = 0xE,   /* the Swingshot swinging him on a swing point (not on foot) */
    G1_MODE_GRIND = 0xF,
    G1_MODE_SWIM_UNDER = 0x11,  /* swimming under water, state 0x33 (the owner's 1.2.398 log; not on foot) */
    G1_MODE_SWIM = 0x12,        /* swimming on the surface, state 0x37 (the same) */
    G1_MODE_DEATH = 0x14,       /* dying, state 0x3D (the same) */
};

#endif /* OMNI_RAC1_NUMBERS_H */
