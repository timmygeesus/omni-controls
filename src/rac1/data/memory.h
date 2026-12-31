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
    OMNI_HERO_POS_Z = 0x88,
    OMNI_HERO_FACING = 0x98,
    OMNI_HERO_VELOCITY = 0xE0,
    OMNI_HERO_DISPLACEMENT = 0x100,
    OMNI_HERO_MOMENTUM = 0x150,
    OMNI_HERO_SPEED_XY = 0x160,
    OMNI_HERO_FLAT_SPEED = 0x164,
    OMNI_HERO_FORWARD_SPEED = 0x168,
    /* On the Swingshot's line, his lean along the rope in his own frame, radians (from the 1.2.413 probe against his
     * place under the swing point): +0x90 = minus his lean to his left, +0x94 = his lean forward; +0xA0 / +0xA4
     * their change a tick. The game carries them on as he swings, so a facing changed by the mod leaves them off. */
    OMNI_HERO_ROPE_LEAN_SIDE = 0x90,
    OMNI_HERO_ROPE_LEAN_FORWARD = 0x94,
    OMNI_HERO_ROPE_LEAN_SIDE_RATE = 0xA0,
    OMNI_HERO_ROPE_LEAN_FORWARD_RATE = 0xA4,
    OMNI_HERO_ROPE_LENGTH = 0x9A4,     /* on the Swingshot's line: the rope's length, reeled in to 7 (1.2.413 probe) */
    OMNI_HERO_STICK_DIR = 0x170,      /* the stick's direction in the world */
    OMNI_HERO_MOVE_YAW = 0x180,       /* the way the stick asks him to go */
    OMNI_HERO_YAW_RATE = 0x184,
    OMNI_HERO_YAW_ERROR = 0x188,      /* move yaw minus facing */
    OMNI_HERO_TARGET_SPEED = 0x190,
    OMNI_HERO_GROUND_SPEED = 0x194,
    OMNI_HERO_PLATFORM = 0x2FC,       /* the moby he stands on, 0 none (the Bomb Glove's throw adds his displacement on one, 0x2AE2F0) */
    OMNI_HERO_GLOVE_TARGET = 0xA50,   /* the enemy the Bomb Glove's unaimed throw picked, 0 none (L00 0x2C4218) */
    OMNI_HERO_BASIS = 0x640,          /* his axes: three rows of four floats, which guns fire along */
    OMNI_HERO_FORWARD = 0x670,        /* f32 x3: his forward, (1,0,0) through the rows, worked out with
                                         them (L00 0x20F078); the Pyrocitor's flame points along it */
    OMNI_HERO_PUSH = 0x930,
    OMNI_HERO_TURNAROUND = 0x3BE,

    /* State. */
    OMNI_HERO_STATE_TIMER = 0x198,
    OMNI_HERO_CARRIED = 0x2050,       /* u32 x 10: the enemies in the Suck Cannon (5 slots, 10 gold) */
    OMNI_HERO_CARRIED_COUNT = 0x2078, /* s32: how many enemies the Suck Cannon holds */
    OMNI_HERO_MOBY = 0x2080,
    OMNI_HERO_STATE = 0x2084,
    OMNI_HERO_STEP = 0x2088,
    OMNI_HERO_CONTROL_MODE = 0x208C,
    OMNI_HERO_PREV_STATE = 0x2090,
    OMNI_HERO_PREV_MODE = 0x2094,     /* the control mode before this state (the entry, L00 0x222CDC, shifts the history:
                                         +0x2090/+0x2094/+0x2098 the previous state, mode, timer; +0x209C/+0x20A0 the
                                         state and mode before that) */
    OMNI_HERO_VEHICLE_MODE = 0x20A4,
    OMNI_HERO_GRAVITY_MODE = 0x20B3,

    /* The ground under him. */
    OMNI_HERO_GROUND_NORMAL = 0x270,
    OMNI_HERO_GRAVITY_DIR = 0x290,    /* f32 x 3: the way he falls: down, or into the metal the Magneboots hold him to */
    OMNI_HERO_LAST_GROUND_Z = 0x2B8,
    OMNI_HERO_GROUND_DISTANCE = 0x2DC,
    OMNI_HERO_GROUND_PITCH = 0x2E4,   /* f32: the slope under him */
    OMNI_HERO_WATER_SURFACE_Z = 0x2F0, /* f32: the surface of the water he is in, or was last in or over */
    OMNI_HERO_UNK308 = 0x308,         /* magnetic ground (Magneboots) */
    OMNI_HERO_GRAB_RAIL = 0x5FC,      /* s32: a grind rail within reach to land on (no hyper-strike then) */
    OMNI_HERO_ON_ICE = 0x12E2,
    OMNI_HERO_ON_SLIP = 0x12EA,

    /* Jumps. */
    OMNI_HERO_LONG_JUMP_LOCKOUT = 0x1B8,
    OMNI_HERO_AIR_FRAMES = 0x30E,
    OMNI_HERO_TAKEOFF_Z = 0x408,      /* takeoff_pos.z */
    OMNI_HERO_RAIL_LAND = 0x418,
    OMNI_HERO_VELOCITY_KEYS_ON = 0x41C, /* s16: his rise follows the state's own curve, not a jump's height (the vanilla
                                         jump out of deep water, the packs' high jumps) */
    OMNI_HERO_PAST_APEX = 0x41E,
    OMNI_HERO_TAKEOFF_FRAME = 0x420,
    OMNI_HERO_LONG_JUMP_SPEED = 0x3F4, /* the speed the Thruster-Pack's long jump (state 0x10) drives him to */
    OMNI_HERO_AIR_STICK_SPEED = 0x424,
    OMNI_HERO_JUMP_HEIGHT = 0x430,    /* the height now */
    OMNI_HERO_APEX_FRAME = 0x440,
    OMNI_HERO_TARGET_FRAME = 0x444,
    OMNI_HERO_FRAMES_TO_LAND = 0x44C,
    OMNI_HERO_UNK450 = 0x450,
    OMNI_HERO_AIR_TARGET_SPEED = 0x454,
    OMNI_HERO_DRIFT_SPEED = 0x458,
    OMNI_HERO_JUMP_HEIGHT_START = 0x488,
    OMNI_HERO_JUMP_HEIGHT_HELD = 0x48C,
    OMNI_HERO_JUMP_RAMP = 0x498,      /* s16 */
    OMNI_HERO_GLIDE_MIN_FRAMES = 0x4A6, /* s16: a jump turns into the glide only after this many ticks */
    OMNI_HERO_CAN_DOUBLE_JUMP = 0x4AF, /* u8 */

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
    /* i16: the Bomb Glove may throw in the air (control mode 4) while it is set (L00 0x228FF4, its only reader);
     * entering a jump state clears it (0x224E68), some of them set it (0x225514, 0x225AB4); 0 in the double jump */
    OMNI_HERO_AIR_THROW_OK = 0x4AC,
    OMNI_HERO_ANIM_STEP = 0xAAC,      /* how far the frame moved this tick */
    OMNI_HERO_ANIM_LOOP_FRAME = 0xAB0,
    OMNI_HERO_ANIM_QUEUED_FRAME = 0xAB4,
    OMNI_HERO_ANIM_QUEUED = 0xAB8,

    /* The item in his hand. */
    OMNI_HERO_ITEM_MOBY = 0x1090,
    OMNI_HERO_ITEM_MASK = 0x10A0,     /* its button (Square for the wrench) */
    OMNI_HERO_ITEM_OUT_TICKS = 0x10B0, /* ticks since it came out (the gloves' fire case, L00 0x229048) */
    /* A playing sound's slot (disc sound_slots; L00 0x28EC48 searches them, 0x28EB98 asks one if still playing) */
    OMNI_SOUND_SLOT_SIZE = 0x70,
    OMNI_SOUND_SLOT_MOST = 30,         /* the most the search looks at (26 or 30) */
    OMNI_SOUND_SLOT_STATE = 0x74,      /* u8: 1 or 2 = playing */
    OMNI_SOUND_SLOT_SOUND = 0x7E,      /* s16: the moby's sound index */
    OMNI_SOUND_SLOT_MOBY = 0x88,       /* the moby that plays it */
    OMNI_HERO_ITEM_THROWN = 0x10AA,
    OMNI_HERO_ITEM_STATE = 0x10B4,
    OMNI_HERO_ITEM_ID = 0x10B8,
    OMNI_HERO_ITEM_ASKED = 0x20B8,    /* the item he is changing to; 0 once taken up */
    OMNI_HERO_ITEM_SELECTED = 0x20D4, /* the item he has, or will have, in hand */
    OMNI_HERO_ITEM_ANIM = 0x20A8,     /* the item's animation runs (firing) */
    OMNI_HERO_ITEM_ANIM_TICKS = 0x1BC, /* ticks it has run (0 when not; L00 0x221EB0) */
    OMNI_HERO_ITEM_FLAG = 0x20AA,     /* an item holds his turn */
    OMNI_HERO_FIRE_CAM = 0x20AA,      /* the same byte: firing holds the camera too */
    OMNI_HERO_HIDDEN = 0x20A5,        /* u8: 1, he and what he holds are not drawn (first person sets it, any state
                                         change clears it); the look state also reads it for his idle animation */
    OMNI_HERO_HAND_SLOTS = 0xD00,     /* two ptrs: the animation slots that hold the item, his right hand's then his left's (0: none) */
    OMNI_ANIM_SLOT_WEIGHT = 0x08,     /* f32 in such a slot: how much of it shows, 0 to 1 (the game eases it in and out) */
    OMNI_ANIM_SLOT_SEQ_CHANGED = 0x30, /* s16: it is crossing to another sequence */
    OMNI_ANIM_SLOT_BLENDING = 0x32,   /* u8: it is blending to or from the aiming pose */
    OMNI_ANIM_SLOT_SIZE = 0x40,
    OMNI_HERO_ITEM_HANDS = 0x20AB,    /* u8: how the item in his hand is held (the item table's word 6): G1_ITEM_HANDS_* */
    OMNI_HERO_ITEM_USE_LOCKED = 0x20AC,
    OMNI_HERO_ITEM_HIDDEN = 0x20AF,   /* u8: 1, the item in his hand is not drawn (its hold animations let go) */
    OMNI_HERO_ITEM_PITCH = 0x684,     /* f32: the pitch his items aim at (the Suck Cannon's pull, L00 0x2DB7E8) */
    OMNI_HERO_ITEM_YAW = 0x688,       /* f32: ...and the yaw */
    OMNI_HERO_ITEM_PITCH_FROM_GUN = 0x22C8, /* s16: 1: the gun moby's own pitch (OMNI_MOBY_PITCH) is used instead */
    OMNI_HERO_STEERED_SHOT = 0x1FE0,  /* u32: the shot he steers in its own view (the Visibomb missile, L00 0x2B6C24) */

    /* The pack on his back. */
    OMNI_HERO_PACK_STATE = 0x11A4,
    OMNI_HERO_PACK_ID = 0x11A8,
    OMNI_HERO_PACK_DISABLED = 0x22D8,

    /* The stick as he reads it. */
    OMNI_HERO_STICK_X = 0x1D20,
    OMNI_HERO_STICK_Y = 0x1D24,
    OMNI_HERO_STICK = 0x229C,         /* how far it's pushed, 0 to 1 */
};

/* ======== The first pad (g_controller_state) ======== */
enum {
    OMNI_PAD_ANALOG = 0x100,
    OMNI_PAD_MOVE_STICK = 0x108,      /* the movement (left) stick as the game read it: x, y (-1..1) */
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
    OMNI_PAD_HELD_UNMASKED = 0x1C0,
    OMNI_PAD_PRESSED_UNMASKED = 0x1C4, /* the presses the menus read (rac1-decomp structs/pad.h pressed_unmasked) */
    OMNI_PAD_MODE = 0x1CC,           /* 2 while the quick select masks gameplay input */
    OMNI_PAD_LATCHED = 0x348,
};

/* Button bits in those copies. */
enum {
    OMNI_PAD_L2 = 0x0001,
    OMNI_PAD_R2 = 0x0002,
    OMNI_PAD_L1 = 0x0004,
    OMNI_PAD_R1 = 0x0008,
    OMNI_PAD_TRIANGLE = 0x0010,
    OMNI_PAD_CIRCLE = 0x0020,
    OMNI_PAD_CROSS = 0x0040,
    OMNI_PAD_SQUARE = 0x0080,
    OMNI_PAD_SELECT = 0x0100,         /* the report's byte 0, as the game reads it: */
    OMNI_PAD_L3 = 0x0200,
    OMNI_PAD_R3 = 0x0400,
    OMNI_PAD_START = 0x0800,          /* then the d-pad: */
    OMNI_PAD_UP = 0x1000,
    OMNI_PAD_RIGHT = 0x2000,
    OMNI_PAD_DOWN = 0x4000,
    OMNI_PAD_LEFT = 0x8000,
    OMNI_PAD_MARK = OMNI_PAD_L3 | OMNI_PAD_R3,  /* held together: the test simulator's mark (it has no keyboard) */
    OMNI_PAD_FLICK = 0x10000,
};

/* The game's own controls: which button does what for the hero. The mod steers these (shows or hides
 * them to the game), so it names them by what they do. The mod's own actions and their buttons are
 * elsewhere (rac1/bindings.h). Pressure: the pad's analog slot for a button (+0x100 + 4 x slot) is
 * omni_pad_pressure_slot (move/pad.h). */
enum {
    G1_BUTTON_JUMP = OMNI_PAD_CROSS,
    G1_BUTTON_WRENCH = OMNI_PAD_SQUARE,       /* swing, slam, crouch throw */
    G1_BUTTON_FIRE = OMNI_PAD_CIRCLE,         /* the item in hand */
    G1_BUTTON_QUICK_SELECT = OMNI_PAD_TRIANGLE,
    G1_BUTTON_CROUCH = OMNI_PAD_R1,           /* the one the mod presses for him (the flip's crouch high jump) */
    G1_BUTTONS_CROUCH = OMNI_PAD_R1 | OMNI_PAD_R2,  /* the game crouches on either */
    G1_BUTTONS_LOOK = OMNI_PAD_L1 | OMNI_PAD_L2,    /* first-person look while held */
    G1_BUTTON_LOOK = OMNI_PAD_L1,             /* the look button keys press (the other is Strafe's) */
    /* The map: opens on a press of either (pad pressed +0x1A4 & 0x500: main program 0x205C8C and 0x1F110C,
     * level 00's copies 0x2479DC and 0x1F495C). Swap side (bindings.h) takes the second while it is on. */
    G1_BUTTONS_MAP = OMNI_PAD_SELECT | OMNI_PAD_R3,
};

/* ======== Mobys, their classes and animation sequences ======== */
/* A moby's bounding sphere (OMNI_MOBY_BSPHERE) is kept 1024 times larger than the world (owner's log,
 * 1.2.167: place (284.81, 350.32, 26.02), sphere (291641.78, 358724.66, 27528.33, r 1358.52)). */
#define OMNI_MOBY_BSPHERE_SCALE 1024.0f
enum {
    OMNI_MOBY_BSPHERE = 0x00,         /* f32 x4: its bounding sphere, centre and radius, in 1024ths of a unit (OMNI_MOBY_BSPHERE_SCALE)
                                         (the first test of coll_sphere_mobys, L00 0x1F2D68) */
    OMNI_MOBY_POS = 0x10,
    OMNI_MOBY_ANGLES = 0x40,          /* f32 x3: its turn's angles (x, y = pitch, z) */
    OMNI_MOBY_PITCH = 0x44,           /* f32: its turn's pitch (the turn's angles start at +0x40) */
    OMNI_MOBY_ROWS = 0xC0,            /* f32 3 rows of 4: its turn as rows (forward, side, up), as drawn (the flight's tumble writes them) */
    OMNI_MOBY_STATE = 0x20,           /* u8; 0xFD and 0xFE: deleted */
    OMNI_MOBY_DRAWN = 0x31,           /* u8: drawn last frame, 0 not (the R.Y.N.O.'s aim pick wants it, L00 0x2CD888;
                                         the Swingshot's ranks one without it lower: G1_SWING_TARGET_RANK) */
    OMNI_MOBY_FLAGS = 0x34,           /* u16; the bits are in weapons.h (G1_MOBY_FLAG_*) */
    OMNI_MOBY_DATA = 0x78,            /* its own variables */
    OMNI_MOBY_OCLASS = 0xA6,          /* s16: what kind of object it is */
    OMNI_MOBY_UPDATE_NEXT = 0x28,     /* the next moby in the level's update list (0x1600A4 on L00) */
    OMNI_MOBY_SCALE = 0x2C,           /* f32: its size; its class's full size is OMNI_CLASS_SCALE */
    OMNI_MOBY_COLLISION = 0x94,       /* its collision data, 0 none: the line test 0x1EFFF0 skips it then (0x1F08A8) */
    OMNI_MOBY_QUERY_MARK = 0x9C,      /* u32: the number of the last collision query (OMNI_COLL_QUERY) that tested it; a
                                         query skips a moby already marked with its own number (0x1F08D8, 0x1F2DAC) */
};
/* The collision queries' shared block (the disc's coll_result, level data; the line test L00 0x1EFFF0 and the sphere
 * test coll_sphere_mobys 0x1F2BE8 both use it). */
enum {
    OMNI_COLL_QUERY = 0x10,           /* s32: each query adds 1 first and marks the mobys it tests with the new number */
    OMNI_COLL_HIT_MOBY = 0x18,        /* u32: the line test's hit moby, 0 the level */
    OMNI_COLL_HIT_POINT = 0x20,       /* f32 x3: where the line test hit */
};
enum {
    OMNI_MOBY_CLASS = 0x24,
    OMNI_MOBY_FRAME = 0x50,
    OMNI_MOBY_NEXT = 0x51,
    OMNI_MOBY_SEQ = 0x52,
    OMNI_MOBY_PREV_SEQ = 0x53,
    OMNI_MOBY_ANIM_TIME = 0x54,
    OMNI_MOBY_FRAME_DATA = 0x68,
    OMNI_MOBY_NEXT_DATA = 0x6C,
    /* MobyStartSequence (L00 0x2588B8) and the advance (0x2514B8), read 1.2.288: the pose is a blend from
     * (sequence +0x52, key +0x50, data +0x68) to (sequence +0x53, key +0x51, data +0x6C) by +0x54, which
     * moves on by +0x5C a tick; a new sequence goes into +0x53, and +0x52 is 0xFF while blending from a
     * snapshot of the old pose (one of 16 slots; +0x50 is then the slot). At the blend's end +0x52 = +0x53.
     * So OMNI_MOBY_SEQ is the sequence blended from, OMNI_MOBY_PREV_SEQ the newest one. */
    OMNI_MOBY_ANIM_RATE = 0x5C,       /* f32: +0x54's step a tick (1 / blend ticks while blending) */
    OMNI_MOBY_POSE_LAYERS = 0x60,     /* ptr: the port's pose layers, a list (skeleton.h rendered_joints) */
    OMNI_MOBY_JOINT_MODIFIERS = 0x64, /* ptr: the port's joint modifiers, a list */
    OMNI_MOBY_SEQ_CUES = 0x7E,        /* u8: the sequence blended from's OMNI_SEQ_TRIGGER_COUNT (0 for a snapshot) */
    OMNI_CLASS_JOINTS = 0x08,         /* u8 */
    OMNI_CLASS_SOUND_COUNT = 0x0D,    /* u8: its sound table's entries (Moby_PlaySound 0x22ED80 refuses more) */
    OMNI_CLASS_SOUNDS = 0x28,         /* its sound table, 0x20 an entry */
    OMNI_CLASS_SCALE = 0x24,          /* f32: its mobys' full size */
    OMNI_CLASS_COMMON = 0x18,         /* rest translations and parent words, 0x10 a joint */
    OMNI_CLASS_KIND = 0x46,           /* s16: its category (G1_CLASS_KIND_* in weapons.h) */
    OMNI_CLASS_SEQS = 0x48,
    OMNI_SEQ_FRAME_COUNT = 0x10,
    OMNI_SEQ_TRIGGER_COUNT = 0x12,
    OMNI_SEQ_RATE = 0x18,             /* f32: replaces every key's rate when not 0 */
    OMNI_SEQ_FRAMES = 0x1C,
    OMNI_SEQ_WALK = 3,                /* Ratchet's walk and run sequences */
    OMNI_SEQ_RUN = 4,
    OMNI_SEQ_BLENDING = 0xFF,         /* moby +0x52 while a new sequence (+0x53) blends in from the pose before */
    OMNI_SEQ_STANDING_GLOVE_THROW = 0x2C,
};

/* A sucked-up enemy's flight record (CarriedMobyUpdate L00 0x2DDEA0; the shared launch 0x2DD0E0).
 * Each enemy class keeps it in its own place (its class's getter, L00 0x2DCD40): the mod finds it
 * when the Suck Cannon fires (suck_cannon.cpp). The modes are G1_FLIGHT_* in weapons.h. */
enum {
    OMNI_FLIGHT_VELOCITY = 0x10,      /* three floats, units a tick */
    OMNI_FLIGHT_MODE = 0x68,          /* s16 */
    OMNI_FLIGHT_SLOT = 0x6A,          /* s16: its slot in hero OMNI_HERO_CARRIED while pulled or held (L00 0x2DB5A8); -1 none: the game drops it from the slots */
    OMNI_FLIGHT_TARGET = 0x74,        /* u32: the moby it homes on, 0 none */
    OMNI_FLIGHT_RADIUS = 0x80,        /* f32: its sphere for hits */
    OMNI_TARGET_AIM_HEIGHT = 0x10,    /* in a moby's target record (first word of its variables, moby flag 0x20): f32, where weapons aim on it, over its place */
    OMNI_FLIGHT_LIFE = 0x94,          /* s32: ticks left (300, x5/6 on PAL) */
};

/* A Bomb Glove bomb's variables (moby +0x78; HeroBombUpdate L00 0x2AEDD0; weapons.h G1_BOMB_*). */
enum {
    OMNI_BOMB_VELOCITY = 0x00,        /* three floats, units a tick: added to its place each tick (0x2AF2B8) */
    OMNI_BOMB_MARKER = 0x10,          /* f32 x3: where the game's landing marker is (its prediction 0x2AE6B0; drawn at 0x2ADE90) */
    OMNI_BOMB_MARKER_NORMAL = 0x20,   /* f32 x3: the ground's normal under the marker (its tilt, 0x2ADF14) */
    OMNI_BOMB_LEAD_TARGET = 0x60,     /* u32: the moby its predicted path meets; the throw leads it (0x2AE328) */
    OMNI_BOMB_LEAD_TICKS = 0x64,      /* s32: ticks the path has met it; 0 = no lead */
    OMNI_BOMB_LANDED = 0x68,          /* s16: 0 in the air before it first touches the ground, then counts up */
    OMNI_GLOVE_BOMB = 0x50,           /* in the Bomb Glove's variables: the bomb it holds (Moby192Update 0x2C3AD8) */
};

/* ======== The Active Camera (Vanilla) and the body's pose springs ======== */
enum {
    OMNI_CAMERA_VARS = 0x70,
    /* An orbit camera (kind 6, the Visibomb missile's; update_orbit_camera_pose L00): its five values now, each easing to
       its goal in its variables: the yaw, pitch and distance round its place, then the view's own pitch and yaw. */
    OMNI_ORBIT_YAW = 0x50,
    OMNI_ORBIT_VIEW_PITCH = 0x5C,
    /* ...in its variables */
    OMNI_ORBIT_SPEED = 0x00,          /* f32 x5: how fast each value moves */
    OMNI_ORBIT_GOAL = 0x14,           /* f32 x5 */
    OMNI_ORBIT_TURN = 0xC0,           /* f32 x3: the angles of what it sits on; the goal yaw counts from the third */
    OMNI_CAMERA_TURN_FLAGS = 0x1B8,   /* in the variables: 1 stops the stick turning, 2 pitching */
    OMNI_CAMERA_ORBIT = 0x130,
    OMNI_CAMERA_KIND = 0x86,          /* s16: which camera the game runs: 0 its follow camera; others its own (the
                                         owner's 1.2.398 log: 5 fixed angles / elevator, 7 the Swingshot, 8 hoverboard) */
    /* In gCameraLvl (addresses.h game_camera): its pitch and yaw (camera_yaw is this yaw). */
    OMNI_GAME_CAMERA_EYE = 0x140,   /* f32 x3: the game camera's place (gCameraLvl) */
    OMNI_GAME_CAMERA_UNDERWATER = 0x394, /* s32: its place is under water: the blue picture and fog (L00 0x1F8E98,
                                         0x1F74F8), muffled sounds (0x28DEE8); worked out at the end of the camera's
                                         update (0x1ED170) */
    OMNI_GAME_CAMERA_SHAKE = 0x160,   /* its two shakes (apply_camera_shake, OMNI_SHAKE_*): the first moves the picture
                                         along its up row, the second along its forward row */
    OMNI_GAME_CAMERA_ACTIVE = 0x180,  /* ptr: the camera the game runs (its record: rows +0x00, place +0x30), copied here
                                         at the end of the camera's update (Camera_UpdateFrame L00 0x1ED428) */
    OMNI_GAME_CAMERA_BLEND = 0x270,   /* s16: the game easing from its last camera into that one; 0 none */
    OMNI_GAME_CAMERA_ROWS = 0x350,    /* the view's rows: forward, left, up (gCamera.matrix) */
    OMNI_GAME_CAMERA_FRAMES = 0x398,  /* s32: ticks since the game last switched cameras (SwitchCamera zeroes it; a
                                         reset behind him doesn't) */
    OMNI_CAMERA_HARD_CUT = 0x8E,      /* s16, in a camera's record: 1 when it became the camera with no blend or
                                         hand-off (a cut, a reset behind him) */
    OMNI_GAME_CAMERA_PITCH = 0x154,
    OMNI_GAME_CAMERA_YAW = 0x158,
    /* A camera's record (the follow camera's moby; the one OMNI_GAME_CAMERA_ACTIVE points at): its view's rows,
       forward +0x00, left, up, then its place. A view's rows elsewhere (gCamera.matrix) are laid out the same. */
    OMNI_VIEW_LEFT = 0x10,            /* f32 x3: a view's second row */
    OMNI_VIEW_UP = 0x20,              /* f32 x3: its third */
    OMNI_CAMERA_EYE = 0x30,           /* f32 x3: the record's place */
    OMNI_CAMERA_LOOK = 0x40,          /* f32 x3: the way it looks, written with the rows */
    /* The follow camera's variables (OMNI_CAMERA_VARS; KNOWLEDGE.md section 6): its place is the pivot, plus up x
       the height, plus the offset; the offset springs to the orbit. */
    OMNI_CAMERA_RECENTRE_TIMERS = 0x12,   /* s16 x3: its recentre timers */
    OMNI_CAMERA_RECENTRE_TIMERS_END = 0x16, /* the last of the three */
    OMNI_CAMERA_PIVOT = 0xA0,         /* f32 x3: the trailing pivot, springing toward its target */
    OMNI_CAMERA_OFFSET = 0x140,       /* f32 x3: from the raised pivot to the camera's place */
    OMNI_CAMERA_TURN_SPEED = 0x150,   /* f32: the offset's turn spring's speed... */
    OMNI_CAMERA_TILT_SPEED = 0x154,   /* ...its tilt spring's... */
    OMNI_CAMERA_LENGTH_SPEED = 0x158, /* ...and its length spring's */
    OMNI_CAMERA_DISTANCE = 0x15C,     /* f32: the orbit's distance (the game changes it only by follow_camera_set_distance) */
    OMNI_CAMERA_HEIGHT = 0x160,       /* f32: how far over the pivot it looks from */
    OMNI_CAMERA_DISTANCE_DEFAULT = 0x188, /* f32: the distance's default */
    OMNI_CAMERA_DISTANCE_LESS = 0x200,    /* f32: taken off the distance for the offset's goal length (follow_camera_orbit) */
    /* ...and what the level (its volume cameras, kinds 17, 18, 22, 23), its scripts and his state ask of it this tick:
       written before the follow camera's update, cleared at its end (follow_camera_approach). */
    OMNI_CAMERA_LOOK_GOAL = 0xF4,     /* f32: the height it looks at over him... */
    OMNI_CAMERA_LOOK_ASKED = 0x11A,   /* ...s16: asked this tick */
    OMNI_CAMERA_DISTANCE_ASKED = 0x16C, /* s16, and its goal */
    OMNI_CAMERA_HEIGHT_ASKED = 0x16E, /* s16, and its goal */
    OMNI_CAMERA_DISTANCE_GOAL = 0x170,  /* f32 */
    OMNI_CAMERA_HEIGHT_GOAL = 0x17C,  /* f32 */
    OMNI_CAMERA_AUTO_SPEED = 0x1BC,   /* f32: radians a tick at a full push, for the turn below */
    OMNI_CAMERA_AUTO_YAW = 0x1C4,     /* f32, -1..1: a turn made for the player while the stick is left alone; 0 none */
    OMNI_CAMERA_CARRY_YAW = 0x1C8,    /* f32, radians: how far what he stands on turned him this tick (his +0x14C) */
    OMNI_CAMERA_AUTO_PITCH = 0x1CC,   /* f32, radians: the tilt it goes to while the stick is left alone; 0 none */
    OMNI_CAMERA_VOLUME = 0x220,       /* ptr: the level's volume camera that has the follow camera now; 0 none */
    /* A camera's record: which line of the level's camera table (addresses.h camera_defs) made it. A line: */
    OMNI_CAMERA_DEF = 0x84,           /* s16 */
    OMNI_CAMERA_DEF_SIZE = 0x20,
    OMNI_CAMERA_DEF_PARAMS = 0x1C,    /* ptr: its own numbers, by its kind... */
    OMNI_SWING_VOLUME_TURN = 0x00,    /* ...a swing volume's (kind 17), f32: how fast it turns the camera its way; 0: it doesn't */
    OMNI_SWING_VOLUME_TYPE = 0x2C,    /* ...and s16: what it does (rac1_numbers.h) */
    /* A shake (OMNI_GAME_CAMERA_SHAKE, two of 0x10): its amplitude first. */
    OMNI_SHAKE_OFFSET = 0x04,         /* f32: how far it moved the picture this tick */
    OMNI_SHAKE_LENGTH = 0x0C,         /* s32: its whole length; 0 while there is none */
    OMNI_SHAKE_SIZE = 0x10,
    /* The follow camera's input tunables (addresses.h cam_input): the stiffness first. */
    OMNI_CAM_INPUT_DAMPING = 0x04,
    OMNI_CAM_INPUT_PITCH_TRACK = 0x10,
    OMNI_CAM_INPUT_PITCH_RETURN = 0x14,
    OMNI_CAM_INPUT_PITCH_ANGLE = 0x18,
    OMNI_CAM_SLIDE_SPRING = 0x04,     /* ...and its slide's (cam_slide): the threshold first */
    /* The Swingshot's variables. */
    OMNI_SWINGSHOT_HOOK = 0x14,       /* ptr: its hook's moby */
    /* An effect quad as FX_DrawWorldQuad is handed it (docs-archive/EFFECT-QUADS.md), and its matrix. */
    OMNI_QUAD_COLOURS = 0x40,         /* u32 x4: its corners' colour words */
    OMNI_QUAD_ALPHA = 0x88,           /* u32 x2: its ALPHA register, low word then high */
    OMNI_QUAD_SIZE = 0x90,
    OMNI_MATRIX_PLACE = 0x30,         /* f32 x3: a 4x4 matrix's fourth row */
    OMNI_MATRIX_SIZE = 0x40,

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
