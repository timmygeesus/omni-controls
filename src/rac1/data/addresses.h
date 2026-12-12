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
    uint32_t cinematic_mode;  /* not 0 during a scene */

    /* The camera. */
    uint32_t camera_yaw;      /* the yaw the stick is read against */
    uint32_t follow_cam;      /* the follow camera in use */
    uint32_t blend_weight;    /* how much the camera turns to his heading */
    uint32_t pose_table;      /* the hero's joint pose springs */
    uint32_t cam_gain;        /* the stick's turn gain this tick */
    uint32_t cam_matrix;      /* the player camera's rows */
    uint32_t reticle_queue;   /* the crosshairs queued for drawing (3 of 0x30, count at +0xC0) */
    uint32_t cam_input;       /* the stick springs, and the pitch steps at +0x10.. */
    uint32_t cam_slide;       /* recentring: threshold, and its lateral spring at +4 */
    uint32_t game_camera;     /* gCameraLvl */
    uint32_t cam_invert_x;    /* the invert horizontal option */
    uint32_t cam_invert_y;    /* the invert vertical option */

    /* Game functions, by the port's names for them. */
    const char* orbit_clamp;     /* set_follow_camera_orbit_clamp_mode(int) */
    const char* start_slide;     /* follow_camera_start_slide() */
    const char* lateral_spring;  /* follow_camera_set_lateral_spring(float, float) */
    const char* play_sound;      /* Moby_PlaySound(int sound, int flags, u32 moby) */
    const char* moby_point;      /* moby_point_position(u32 moby, int point, vec4* out): a model's point */
    uint32_t item_available;     /* one byte per item, not 0 once unlocked (2 the Heli-Pack) */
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
        0x0015F6A8u, /* cinematic_mode */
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
        0x0015EEE0u, /* cam_invert_x */
        0x0015EEDCu, /* cam_invert_y */
        "func_L00_002E9A18", /* orbit_clamp */
        "func_L00_002E9AF8", /* start_slide */
        "func_L00_002E9A40", /* lateral_spring */
        "func_0022ED80", /* play_sound */
        "func_L00_00250800", /* moby_point */
        0x0013D5C8u, /* item_available */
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
        0x0015F5C4u, /* cinematic_mode */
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
        0x0015EDE0u, /* cam_invert_x */
        0x0015EDDCu, /* cam_invert_y */
        "FUN_L00_002e8568", /* orbit_clamp */
        "FUN_L00_002e8648", /* start_slide */
        "FUN_L00_002e8590", /* lateral_spring */
        "FUN_0022da68", /* play_sound */
        "FUN_L00_0024f7c8", /* moby_point */
        0x0013D4C0u, /* item_available (rac1-decomp: US boot 0x0013D4C0) */
    },
};

#endif /* OMNI_ADDRESSES_H */
