/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: where things sit in the game's memory, as offsets into its structures (from
 * rac1-decomp's include/structs: hero.h, pad.h, moby.h). The same on PAL and NTSC-U; the
 * structures' own addresses are per disc (addresses.h).
 */
#ifndef OMNI_MEMORY_H
#define OMNI_MEMORY_H

/* ======== The hero (g_hero) ======== */
enum {
    /* Where he is and how he moves. */
    OMNI_HERO_POS = 0x80,
    OMNI_HERO_FACING = 0x98,
    OMNI_HERO_VELOCITY = 0xE0,
    OMNI_HERO_DISPLACEMENT = 0x100,
    OMNI_HERO_MOMENTUM = 0x150,
    OMNI_HERO_SPEED_XY = 0x160,
    OMNI_HERO_FLAT_SPEED = 0x164,
    OMNI_HERO_FORWARD_SPEED = 0x168,
    OMNI_HERO_STICK_DIR = 0x170,      /* the stick's direction in the world */
    OMNI_HERO_MOVE_YAW = 0x180,       /* the way the stick asks him to go */
    OMNI_HERO_YAW_RATE = 0x184,
    OMNI_HERO_YAW_ERROR = 0x188,      /* move yaw minus facing */
    OMNI_HERO_TARGET_SPEED = 0x190,
    OMNI_HERO_GROUND_SPEED = 0x194,
    OMNI_HERO_PUSH = 0x930,
    OMNI_HERO_TURNAROUND = 0x3BE,

    /* State. */
    OMNI_HERO_STATE_TIMER = 0x198,
    OMNI_HERO_MOBY = 0x2080,
    OMNI_HERO_STATE = 0x2084,
    OMNI_HERO_STEP = 0x2088,
    OMNI_HERO_CONTROL_MODE = 0x208C,
    OMNI_HERO_PREV_STATE = 0x2090,
    OMNI_HERO_VEHICLE_MODE = 0x20A4,
    OMNI_HERO_GRAVITY_MODE = 0x20B3,

    /* The ground under him. */
    OMNI_HERO_GROUND_NORMAL = 0x270,
    OMNI_HERO_LAST_GROUND_Z = 0x2B8,
    OMNI_HERO_GROUND_DISTANCE = 0x2DC,
    OMNI_HERO_UNK308 = 0x308,         /* magnetic ground (Magneboots) */
    OMNI_HERO_ON_ICE = 0x12E2,
    OMNI_HERO_ON_SLIP = 0x12EA,

    /* Jumps. */
    OMNI_HERO_AIR_FRAMES = 0x30E,
    OMNI_HERO_RAIL_LAND = 0x418,
    OMNI_HERO_PAST_APEX = 0x41E,
    OMNI_HERO_TAKEOFF_FRAME = 0x420,
    OMNI_HERO_AIR_STICK_SPEED = 0x424,
    OMNI_HERO_APEX_FRAME = 0x440,
    OMNI_HERO_TARGET_FRAME = 0x444,
    OMNI_HERO_FRAMES_TO_LAND = 0x44C,
    OMNI_HERO_UNK450 = 0x450,
    OMNI_HERO_AIR_TARGET_SPEED = 0x454,
    OMNI_HERO_DRIFT_SPEED = 0x458,

    /* Attacks and lock-on. */
    OMNI_HERO_MELEE_TARGET = 0xA54,
    OMNI_HERO_HEADING_LOCKED = 0xA58,
    OMNI_HERO_ATTACK_YAW = 0xA5C,
    OMNI_HERO_ATTACK_RECORD = 0xA60,

    /* His animation. */
    OMNI_HERO_ANIM_SPEED = 0xA90,
    OMNI_HERO_ANIM_RATE = 0xA94,
    OMNI_HERO_ANIM_FLAGS = 0xA98,
    OMNI_HERO_ANIM_CHANGING = 0xA9C,
    OMNI_HERO_ANIM_BLEND_CURVE = 0xAA0,
    OMNI_HERO_ANIM_FRAME = 0xAA8,
    OMNI_HERO_ANIM_LOOP_FRAME = 0xAB0,
    OMNI_HERO_ANIM_QUEUED = 0xAB8,

    /* The item in his hand. */
    OMNI_HERO_ITEM_MOBY = 0x1090,
    OMNI_HERO_ITEM_THROWN = 0x10AA,
    OMNI_HERO_ITEM_STATE = 0x10B4,
    OMNI_HERO_ITEM_ID = 0x10B8,
    OMNI_HERO_ITEM_ANIM = 0x20A8,     /* the item's animation runs (firing) */
    OMNI_HERO_ITEM_FLAG = 0x20AA,     /* an item holds his turn */
    OMNI_HERO_FIRE_CAM = 0x20AA,      /* the same byte: firing holds the camera too */

    /* The stick as he reads it. */
    OMNI_HERO_STICK_X = 0x1D20,
    OMNI_HERO_STICK_Y = 0x1D24,
    OMNI_HERO_STICK = 0x229C,         /* how far it's pushed, 0 to 1 */
};

/* ======== The first pad (g_controller_state) ======== */
enum {
    OMNI_PAD_ANALOG = 0x100,
    OMNI_PAD_PRESS_LOCK = 0x18C,
    OMNI_PAD_HIST_IDX = 0x18E,        /* the press history: next slot... */
    OMNI_PAD_HIST_COUNT = 0x190,      /* ...entries in it... */
    OMNI_PAD_HIST_BTN = 0x1E0,        /* ...its buttons... */
    OMNI_PAD_HIST_ANG = 0x258,        /* ...and stick angles */
    OMNI_PAD_HIST_LEN = 30,
    OMNI_PAD_HELD = 0x1A0,            /* the game's copies of the buttons */
    OMNI_PAD_PRESSED = 0x1A4,
    OMNI_PAD_RELEASED = 0x1A8,
    OMNI_PAD_PREV_HELD = 0x1AC,
    OMNI_PAD_RAW_HELD = 0x1B0,        /* ...and before the game masks them */
    OMNI_PAD_RAW_PRESSED = 0x1B4,
    OMNI_PAD_RAW_RELEASED = 0x1B8,
    OMNI_PAD_PREV_RAW_HELD = 0x1BC,
    OMNI_PAD_LATCHED = 0x348,
};

/* Button bits in those copies. */
enum {
    OMNI_PAD_L2 = 0x0001,
    OMNI_PAD_R2 = 0x0002,
    OMNI_PAD_L1 = 0x0004,
    OMNI_PAD_R1 = 0x0008,
    OMNI_PAD_CIRCLE = 0x0020,
    OMNI_PAD_CROSS = 0x0040,
    OMNI_PAD_SQUARE = 0x0080,
    OMNI_PAD_MARK = 0x0600,           /* bits the game never sets: the mod's own marks */
    OMNI_PAD_FLICK = 0x10000,
};

/* ======== Mobys, their classes and animation sequences ======== */
enum {
    OMNI_MOBY_CLASS = 0x24,
    OMNI_MOBY_FRAME = 0x50,
    OMNI_MOBY_NEXT = 0x51,
    OMNI_MOBY_SEQ = 0x52,
    OMNI_MOBY_PREV_SEQ = 0x53,
    OMNI_MOBY_ANIM_TIME = 0x54,
    OMNI_MOBY_FRAME_DATA = 0x68,
    OMNI_MOBY_NEXT_DATA = 0x6C,
    OMNI_CLASS_SEQS = 0x48,
    OMNI_SEQ_FRAME_COUNT = 0x10,
    OMNI_SEQ_TRIGGER_COUNT = 0x12,
    OMNI_SEQ_FRAMES = 0x1C,
    OMNI_SEQ_WALK = 3,                /* Ratchet's walk and run sequences */
    OMNI_SEQ_RUN = 4,
};

/* ======== The follow camera and the body's pose springs ======== */
enum {
    OMNI_CAMERA_VARS = 0x70,
    OMNI_CAMERA_TURN_FLAGS = 0x1B8,   /* in the variables: 1 stops the stick turning, 2 pitching */
    OMNI_CAMERA_ORBIT = 0x130,
    OMNI_CAMERA_KIND = 0x86,

    OMNI_POSE_RECORD = 0xB0,          /* each pose record's size */
    OMNI_POSE_TARGET_YAW = 0x68,
    OMNI_POSE_ROT_YAW = 0x48,
    OMNI_POSE_ROT_VEL_YAW = 0x58,
    OMNI_POSE_ACCEL = 0xA4,
    OMNI_POSE_DAMP = 0xA8,
    OMNI_POSE_HIPS = 0,               /* record 0 */
    OMNI_POSE_BODY = 1,               /* record 1 */
};

#endif /* OMNI_MEMORY_H */
