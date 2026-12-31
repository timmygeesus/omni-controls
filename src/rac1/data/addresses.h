/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: the game's variables and functions the mod uses, for each disc it supports.
 * The code that reads each one knows how to reach it in the running game (as it is, through the
 * port's relocation of the program's data, or in level 0's copy). PAL names are rac1-decomp's;
 * NTSC-U ones come from its NTSC name lists.
 */
#ifndef OMNI_ADDRESSES_H
#define OMNI_ADDRESSES_H

#include <stdint.h>
#include <string.h>

typedef struct omni_disc {
    const char* version;      /* matches openrac_api.version */

    /* The player. */
    uint32_t hero;            /* g_hero */
    uint32_t pad;             /* g_controller_state, the first pad */

    /* Frame timing. */
    uint32_t frame_scale_sq;  /* g_frame_scale_sq */
    uint32_t frame_time;      /* g_frame_time */
    uint32_t frame_time_sq;   /* its square */
    uint32_t frame_scale;     /* frame_scale */

    /* Options and play. */
    uint32_t cam_option;      /* the camera speed option, 0-2 */
    uint32_t game_mode;  /* the game's mode word: not 0 during a scene (the menus' values: rac1_numbers.h) */

    uint32_t help_owner; /* level data: who shows the prompt or hint on screen, 0 for none (try_set_help_message) */
    uint32_t prompt_text; /* level data: the text in the panel at the bottom, prompts and what people say (up to 128 bytes) */

    /* The camera. */
    uint32_t camera_yaw;      /* the yaw the stick is read against */
    uint32_t follow_cam;      /* the Active Camera (Vanilla) in use */
    uint32_t blend_weight;    /* how much the camera turns to his heading */
    uint32_t pose_table;      /* the hero's joint pose springs */
    uint32_t cam_gain;        /* the stick's turn gain this tick */
    uint32_t cam_matrix;      /* the player camera's rows */
    uint32_t reticle_queue;   /* the crosshairs queued for drawing (3 of 0x30, count at +0xC0) */
    uint32_t cam_input;       /* the stick springs, and the pitch steps at +0x10.. */
    uint32_t cam_slide;       /* recentring: threshold, and its lateral spring at +4 */
    uint32_t game_camera;     /* gCameraLvl */
    uint32_t camera_defs;     /* level data, ptr: the level's camera table (camera_descriptors, OMNI_CAMERA_DEF_*) */
    uint32_t cam_invert_x;    /* the invert horizontal option */
    uint32_t cam_invert_y;    /* the invert vertical option */

    /* Game functions, by the port's names for them. */
    const char* orbit_clamp;     /* set_follow_camera_orbit_clamp_mode(int) */
    const char* start_slide;     /* follow_camera_start_slide() */
    const char* lateral_spring;  /* follow_camera_set_lateral_spring(float, float) */
    const char* play_sound;      /* Moby_PlaySound(int sound, int flags, u32 moby) */
    const char* moby_point;      /* moby_point_position(u32 moby, int point, vec4* out): a model's point */
    uint32_t item_available;     /* one byte per item, not 0 once unlocked (2 the Heli-Pack) */
    uint32_t active_mobies;      /* the level's live mobys, a pointer each, 0 at the end */
    uint32_t weapon_ammo;        /* s32 per item: its ammo */
    uint32_t weapon_gold;        /* one byte per item, not 0 for its gold version; 0: not known */
    uint32_t sound_slots;        /* the playing sounds (OMNI_SOUND_SLOT_*); 0: not known */
    uint32_t moby_updates;       /* level data: the first moby of the update list (rebuilt each frame); 0: not known */
    uint32_t cuboids;            /* level data: the level's boxes (0x80 each; place +0x30, rows +0x40); 0: not known */
    uint32_t class_slots;        /* level data: one byte per class id, its slot in class_headers (255: not loaded); 0: not known */
    uint32_t class_headers;      /* level data: a class header's address per slot; 0: not known */
    uint32_t coll_result;        /* level data: the collision queries' block (memory.h OMNI_COLL_*); 0: not known */
} omni_disc;

/* In the struct's order (C++17 has no named initializers). */
static const omni_disc k_omni_discs[] = {
    {
        "pal", /* version */
        0x0013F450u, /* hero */
        0x0013CA40u, /* pad */
        0x0015EE64u, /* frame_scale_sq */
        0x0015EE6Cu, /* frame_time */
        0x0015EE70u, /* frame_time_sq */
        0x0015EE60u, /* frame_scale */
        0x0015EEE4u, /* cam_option */
        0x0015F6A8u, /* game_mode */
        0x0015F674u, /* help_owner (cleared by L00 0x265558; the hero's transitions open the ring only at 0) */
        0x0017E630u, /* prompt_text (written by L00 0x2380A8, drawn by L00 0x237B90; the same pair in all 19 levels) */
        0x00166ED8u, /* camera_yaw */
        0x00166F00u, /* follow_cam */
        0x0015F040u, /* blend_weight */
        0x0017A780u, /* pose_table */
        0x0015F044u, /* cam_gain */
        0x001670D0u, /* cam_matrix */
        0x00169140u, /* reticle_queue */
        0x00161D7Cu, /* cam_input */
        0x00161E54u, /* cam_slide */
        0x00166D80u, /* game_camera */
        0x0015F050u, /* camera_defs (rac1-decomp camera_descriptors; the same place in every level's copy) */
        0x0015EEE0u, /* cam_invert_x */
        0x0015EEDCu, /* cam_invert_y */
        "func_L00_002E9A18", /* orbit_clamp */
        "func_L00_002E9AF8", /* start_slide */
        "func_L00_002E9A40", /* lateral_spring */
        "func_0022ED80", /* play_sound */
        "func_L00_00250800", /* moby_point */
        0x0013D5C8u, /* item_available */
        0x001ABD80u, /* active_mobies */
        0x0013D530u, /* weapon_ammo */
        0x0013E620u, /* weapon_gold (the Blaster's shot reads +15, L00 0x2CC4E4) */
        0x0013E650u, /* sound_slots (the sound start L00 0x28EEC0, its slot search 0x28EC48) */
        0x001600A4u, /* moby_updates (built by L00 0x2657B8, walked by the weapons' target searches) */
        0x001601ACu, /* cuboids (read by the box test L00 0x2609D8) */
        0x00197F40u, /* class_slots (read by the moby spawn L00 0x284328) */
        0x00197680u, /* class_headers (read by the moby set-up L00 0x24FA48) */
        0x00173F40u, /* coll_result (the line test L00 0x1EFFF0, the sphere test 0x1F2BE8) */
        },
    {
        "ntsc", /* version */
        0x0013F350u, /* hero */
        0x0013C940u, /* pad */
        0x0015ED64u, /* frame_scale_sq */
        0x0015ED6Cu, /* frame_time */
        0x0015ED70u, /* frame_time_sq */
        0x0015ED60u, /* frame_scale */
        0x0015EDE4u, /* cam_option */
        0x0015F5C4u, /* game_mode */
        0x0015F594u, /* help_owner (rac1-decomp: US levels 02, 05, 12, 18) */
        0x0017E530u, /* prompt_text (between US 0x17E478 and 0x17E660, both 0x100 under PAL's; not seen on the disc) */
        0x00166DD8u, /* camera_yaw */
        0x00166E00u, /* follow_cam */
        0x0015EF40u, /* blend_weight */
        0x0017A680u, /* pose_table */
        0x0015EF44u, /* cam_gain */
        0x00166FD0u, /* cam_matrix */
        0x00169040u, /* reticle_queue */
        0x00161CACu, /* cam_input */
        0x00161D84u, /* cam_slide */
        0x00166C80u, /* game_camera */
        0x0015EF50u, /* camera_defs (rac1-decomp: US level 00) */
        0x0015EDE0u, /* cam_invert_x */
        0x0015EDDCu, /* cam_invert_y */
        "FUN_L00_002e8568", /* orbit_clamp */
        "FUN_L00_002e8648", /* start_slide */
        "FUN_L00_002e8590", /* lateral_spring */
        "FUN_0022da68", /* play_sound */
        "FUN_L00_0024f7c8", /* moby_point */
        0x0013D4C0u, /* item_available (rac1-decomp: US boot 0x0013D4C0) */
        0x001ABA00u, /* active_mobies */
        0x0013D428u, /* weapon_ammo */
        0u,          /* weapon_gold: not found on this disc yet */
        0u,          /* sound_slots: not found on this disc yet */
        0u,          /* moby_updates: not found on this disc yet */
        0u,          /* cuboids: not found on this disc yet */
        0u,          /* class_slots: not found on this disc yet */
        0u,          /* class_headers: not found on this disc yet */
        0u,          /* coll_result: not found on this disc yet */
        },
};

/* The disc `version` names, or 0 if the mod doesn't know it (addresses are never guessed). */
static inline const omni_disc* omni_find_disc(const char* version) {
    for (unsigned i = 0; i < sizeof k_omni_discs / sizeof k_omni_discs[0]; ++i) {
        if (strcmp(k_omni_discs[i].version, version) == 0) {
            return &k_omni_discs[i];
        }
    }
    return 0;
}

#endif /* OMNI_ADDRESSES_H */
