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
    uint32_t cinematic_mode;  /* not 0 during a scene */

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

    /* The menus (main program data, through the port's relocation). */
    uint32_t menu_system;        /* menu_system: +4 the page shown (memory.h OMNI_MENU_PAGE) */
    uint32_t grid_icon_size;     /* menu_grid_icon_width, _height: f32 x2, an item grid icon's size in its panel's units */
    uint32_t boot_mode;          /* the boot program's game mode (no level loaded): 3 = the main menu (G1_GAME_MODE_MENU);
                                    with a level, cinematic_mode is the game mode word */
    const char* menu_list_update;  /* update_menu_entry_actions: a menu text list's update (its widget +0) */
    const char* menu_grid_update;  /* update_menu_grid_selection: an item grid's update (its widget +0) */
    const char* menu_toggle_update;  /* update_menu_option_list: a list of things on or off (the cheats, options)'s
                                        update (its widget +0); 0: not known */
    const char* menu_setting_update; /* update_menu_choice_list: a list of settings with up to four values (the pause
                                        menu's options)'s update (its widget +0); 0: not known */
    const char* menu_save_draw;  /* draw_save_slot_list: the memory card's five saves (a widget's +4); 0: not known */
    uint32_t memcard_slot;       /* memcard_selected_slot: s32, the save the save lists show chosen; 0: not known */
    uint32_t pal_mode;           /* pal_mode: s32, not 0 while the game runs at 50 Hz (the save list's spacing); 0: not
                                    known (taken as 60 Hz) */
    uint32_t frame_counter;      /* game_frame_counter: u32, one more each frame (level data with a level, as
                                    cinematic_mode; raw without); the item grid's highlight pulses by it; 0: not known */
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
        0x001ABD80u, /* active_mobies */
        0x0013D530u, /* weapon_ammo */
        0x0013E620u, /* weapon_gold (the Blaster's shot reads +15, L00 0x2CC4E4) */
        0x0013E650u, /* sound_slots (the sound start L00 0x28EEC0, its slot search 0x28EC48) */
        0x001600A4u, /* moby_updates (built by L00 0x2657B8, walked by the weapons' target searches) */
        0x001601ACu, /* cuboids (read by the box test L00 0x2609D8) */
        0x00197F40u, /* class_slots (read by the moby spawn L00 0x284328) */
        0x00197680u, /* class_headers (read by the moby set-up L00 0x24FA48) */
        0x00173F40u, /* coll_result (the line test L00 0x1EFFF0, the sphere test 0x1F2BE8) */
        0x001D5F70u, /* menu_system (read by the menu update 0x21A1A0) */
        0x00160390u, /* grid_icon_size (read by draw_menu_item_grid) */
        0x0015F6E8u, /* boot_mode (OpenRAC's; read by its menu mouse) */
        "func_0021BB90", /* menu_list_update */
        "func_0021C840", /* menu_grid_update */
        "func_00221E60", /* menu_toggle_update */
        "func_002222F8", /* menu_setting_update */
        "func_00224C30", /* menu_save_draw */
        0x0015EF34u, /* memcard_slot (read by the load list's update 0x2243E8) */
        0x0015EE80u, /* pal_mode (read by draw_save_slot_list) */
        0x0015F538u, /* frame_counter (read by draw_menu_item_grid 0x21EBD8) */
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
        0x001ABA00u, /* active_mobies */
        0x0013D428u, /* weapon_ammo */
        0u,          /* weapon_gold: not found on this disc yet */
        0u,          /* sound_slots: not found on this disc yet */
        0u,          /* moby_updates: not found on this disc yet */
        0u,          /* cuboids: not found on this disc yet */
        0u,          /* class_slots: not found on this disc yet */
        0u,          /* class_headers: not found on this disc yet */
        0u,          /* coll_result: not found on this disc yet */
        0x001D5BF0u, /* menu_system (OpenRAC's NTSC-U address for it; not yet tried on this disc) */
        0x00160290u, /* grid_icon_size (the same) */
        0x0015F604u, /* boot_mode (the same) */
        "FUN_0021abf8", /* menu_list_update (the same) */
        "FUN_0021b858", /* menu_grid_update (the same) */
        0,           /* menu_toggle_update: not found on this disc yet */
        0,           /* menu_setting_update: not found on this disc yet */
        0,           /* menu_save_draw: not found on this disc yet */
        0u,          /* memcard_slot: not found on this disc yet */
        0u,          /* pal_mode: not found on this disc yet */
        0u,          /* frame_counter: not found on this disc yet */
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
