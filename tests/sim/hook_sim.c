/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * Omni Controls: the hook recorder.
 *
 * Loads the built mod into a stand-in game and plays seeded random ticks through every hook it
 * takes, for a set of setting combinations on both discs. Everything observable is printed: each
 * call the mod passes on to the game (with its arguments and a fingerprint of game memory as the
 * game would see it during the call), each game function the mod calls, the log, and every word
 * of game memory the tick changed. tests/sim/baseline.txt is the output of a build that was
 * play-tested; any later change in behaviour shows as a difference.
 *
 *     omni_hook_sim <path to the library>  >  output.txt
 *
 * The output depends only on the seed and the mod, so it is identical on every machine.
 */
#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
static void* open_library(const char* path) { return (void*)LoadLibraryA(path); }
static void* find_symbol(void* lib, const char* name) { return (void*)GetProcAddress((HMODULE)lib, name); }
static void clear_env(const char* name) { SetEnvironmentVariableA(name, NULL); }
static void set_env(const char* name) { SetEnvironmentVariableA(name, "1"); }

/* A crash says where: the library and the place in it of the failing code and of each caller, on stderr.
 * tests/sim/crash_where.py turns the mod's places into function names. */
static void crash_place(DWORD64 pc) {
    HMODULE module = NULL;
    char path[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           (LPCSTR)pc, &module)
        && module) {
        GetModuleFileNameA(module, path, sizeof path);
        const char* name = strrchr(path, '\\');
        fprintf(stderr, "  %s +0x%llx\n", name ? name + 1 : path, (unsigned long long)(pc - (DWORD64)module));
    } else {
        fprintf(stderr, "  (no library) 0x%llx\n", (unsigned long long)pc);
    }
}
static LONG CALLBACK crash_report(EXCEPTION_POINTERS* e) {
    const DWORD code = e->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION
        && code != EXCEPTION_STACK_OVERFLOW && code != EXCEPTION_INT_DIVIDE_BY_ZERO) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    fflush(stdout);
    fprintf(stderr, "omni_hook_sim crashed (code %08lx)", code);
    if (code == EXCEPTION_ACCESS_VIOLATION) {
        fprintf(stderr, ", address 0x%llx", (unsigned long long)e->ExceptionRecord->ExceptionInformation[1]);
    }
    fprintf(stderr, ". Where, innermost first:\n");
    CONTEXT c = *e->ContextRecord;
    if (!c.Rip) { /* a call through an empty function pointer: a host call this stand-in doesn't provide */
        fprintf(stderr, "  (a call through an empty function pointer)\n");
        c.Rip = *(DWORD64*)c.Rsp;
        c.Rsp += 8;
    }
    for (int i = 0; i < 24 && c.Rip; ++i) {
        crash_place(c.Rip);
        DWORD64 base = 0;
        PRUNTIME_FUNCTION fn = RtlLookupFunctionEntry(c.Rip, &base, NULL);
        if (!fn) {
            c.Rip = *(DWORD64*)c.Rsp;
            c.Rsp += 8;
            continue;
        }
        void* data = NULL;
        DWORD64 frame = 0;
        RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, fn, &c, &data, &frame, NULL);
    }
    fflush(stderr);
    ExitProcess(3);
}
static void report_crashes(void) { AddVectoredExceptionHandler(1, crash_report); }
#else
static void report_crashes(void) {}
#include <dlfcn.h>
static void* open_library(const char* path) { return dlopen(path, RTLD_NOW | RTLD_LOCAL); }
static void* find_symbol(void* lib, const char* name) { return dlsym(lib, name); }
static void clear_env(const char* name) { unsetenv(name); }
static void set_env(const char* name) { setenv(name, "1", 1); }
#endif

#include "openrac/games/rac1.h"
#include "openrac/openrac_mod.h"
#include "rac1/data/addresses.h"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"

/* ======== Memory ======== */

/* The whole 32 MB the mod treats as valid, so any pointer it follows lands here. */
#define RAM_SIZE 0x02000000u
static uint8_t* ram;

/* Regions the recorder compares before and after each tick: the game's globals (the hero, the pad
 * and every address in addresses.h fall inside) and the stand-in objects below. */
#define GLOBALS_LO 0x00130000u
#define GLOBALS_HI 0x00180000u
#define OBJECTS_LO 0x01F00000u
#define OBJECTS_HI 0x01F40000u
static uint8_t* shadow_globals;
static uint8_t* shadow_objects;

/* Stand-in objects. */
#define HERO_MOBY 0x01F00000u
#define HERO_CLASS 0x01F01000u
#define SEQ_TABLE 0x01F02000u   /* sequence records, 0x100 apart */
#define KEY_DATA 0x01F10000u    /* one float rate per key, 0x10 apart */
#define FOLLOW_CAM 0x01F20000u
#define CAM_VARS 0x01F21000u
#define ITEM_MOBY 0x01F30000u
#define TARGET_MOBY 0x01F31000u

static void wr32(uint32_t at, uint32_t v) { memcpy(ram + at, &v, 4); }
static void wrf(uint32_t at, float v) { memcpy(ram + at, &v, 4); }
static float rdf(uint32_t at) {
    float v;
    memcpy(&v, ram + at, 4);
    return v;
}
static uint16_t rd16(uint32_t at) {
    uint16_t v;
    memcpy(&v, ram + at, 2);
    return v;
}
static void wr16(uint32_t at, uint16_t v) { memcpy(ram + at, &v, 2); }
static void wr8(uint32_t at, uint8_t v) { ram[at] = v; }
static uint32_t rd32(uint32_t at) {
    uint32_t v;
    memcpy(&v, ram + at, 4);
    return v;
}

/* FNV-1a over the compared regions, a word at a time: the "what the game sees" fingerprint. */
static uint32_t hash_words(uint32_t h, uint32_t lo, uint32_t hi) {
    for (uint32_t a = lo; a < hi; a += 4) {
        uint32_t w;
        memcpy(&w, ram + a, 4);
        h = (h ^ w) * 16777619u;
    }
    return h;
}
static uint32_t fingerprint(void) {
    return hash_words(hash_words(2166136261u, GLOBALS_LO, GLOBALS_HI), OBJECTS_LO, OBJECTS_HI);
}

/* ======== Seeded randomness ======== */

static uint64_t rng_state;
static uint32_t rnd(void) {
    rng_state = rng_state * 6364136223846793005ull + 1442695040888963407ull;
    return (uint32_t)(rng_state >> 33);
}
static int chance(int percent) { return (int)(rnd() % 100) < percent; }
static int pick_int(int lo, int hi) { return lo + (int)(rnd() % (uint32_t)(hi - lo + 1)); }
static float pick_float(float lo, float hi) { return lo + (hi - lo) * (float)(rnd() % 100000) / 100000.0f; }

/* ======== Output ======== */

static int tick_no;
static void out(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    printf("t%d ", tick_no);
    vprintf(fmt, ap);
    printf("\n");
    va_end(ap);
}

/* ======== The disc and the settings ======== */

static const omni_disc* disc;
#define HERO(off) (disc->hero + (uint32_t)(off))
#define PAD(off) (disc->pad + (uint32_t)(off))

/* One combination of launcher settings, as "key=value" pairs; anything unlisted is the manifest's
 * default. */
typedef struct {
    const char* name;
    const char* values;
} combo;

static const combo combos[] = {
    {"vanilla", "uya_movement=0,keep_momentum=0,firing_fixes=0,uya_wrench=0,uya_jump_height=off,uya_strafe=0,flips=0,uya_lock_strafe=0,"
                "lock_camera=0,r2_shoot=0,quick_throw=0,r1_button=crouch,trace=0" ",strafing=off,camera_mode=original"},
    {"vanilla_plus", "uya_movement=1,keep_momentum=1,firing_fixes=1,uya_wrench=1,uya_strafe=0,flips=0,"
                     "uya_lock_strafe=0,lock_camera=0,r2_shoot=0,quick_throw=0,r1_button=crouch,trace=0" ",strafing=off,camera_mode=classic"},
    {"vanilla_plus_strafe", "uya_movement=1,keep_momentum=1,firing_fixes=1,uya_wrench=1,uya_strafe=1,flips=1,"
                            "uya_lock_strafe=0,lock_camera=0,r2_shoot=0,quick_throw=0,r1_button=crouch,"
                            "trace=0" ",strafing=hold,camera_mode=classic"},
    {"modern", "uya_movement=1,keep_momentum=1,firing_fixes=1,uya_wrench=1,uya_strafe=1,flips=0,uya_lock_strafe=1,"
               "lock_camera=1,r2_shoot=1,quick_throw=1,r1_button=combo,trace=0" ",strafing=hold,camera_mode=shooter_strafing"},
    {"modern_flips_packjump_hidden", "uya_strafe=1,flips=1,r1_button=pack_jump,target_reticles=hidden,trace=0" ",strafing=hold,camera_mode=shooter_strafing"},
    {"modern_reticles_off_jumps", "target_reticles=off,uya_jump_height=always,trace=0" ",strafing=hold,camera_mode=shooter_strafing"},
    {"strafe_only", "uya_movement=0,keep_momentum=0,firing_fixes=0,uya_wrench=0,uya_jump_height=off,uya_strafe=1,flips=1,"
                    "uya_lock_strafe=0,lock_camera=1,r2_shoot=0,quick_throw=0,r1_button=crouch,trace=0" ",strafing=hold,camera_mode=original"},
    {"modern_trace", "trace=1,trace_frames=1" ",strafing=hold,camera_mode=shooter_strafing"},
    {"combo_button_without_l2_throw", "quick_throw=0,r1_button=combo,trace=0" ",strafing=hold,camera_mode=shooter_strafing"},
    {"debug_views", "aim_laser=1,info_panel=1,trace=0" ",strafing=hold,camera_mode=shooter_strafing"},
    {"ghost_wrench", "wrench_ghost=1,trace=1,trace_frames=0" ",strafing=hold,camera_mode=shooter_strafing"},
    {"r1_sprint_uya_run", "r1_sprint=1,r1_sprint_speed=25,r1_sprint_arm_swing=100,r1_sprint_chest_twist=100,r1_sprint_skate_left_arm=0,r1_sprint_skate_right_arm=0,r1_ready_stance=1,trace=1,trace_frames=1" ",strafing=hold,camera_mode=shooter_strafing"},
    {"r1_sprint_game_run", "uya_movement=0,uya_strafe=0,uya_lock_strafe=0,r1_button=pack_jump,r1_sprint=1,r1_sprint_speed=100,r1_sprint_arm_swing=100,r1_sprint_chest_twist=100,r1_sprint_skate_left_arm=0,r1_sprint_skate_right_arm=0,trace=1,trace_frames=1" ",strafing=off,camera_mode=classic"},
    {"r1_everyday_face", "everyday_face=40,r1_ready_stance=1,r1_crouch_face=20,trace=1" ",strafing=hold,camera_mode=shooter_strafing"},
    {"r1_crouch_arms", "r1_ready_stance=1,r1_crouch_left_arm=100,r1_crouch_right_arm=0,r1_crouch_body=0,r1_crouch_face=0,r1_crouch_legs=0,trace=1" ",strafing=hold,camera_mode=shooter_strafing"},
    /* (r1_glide_arms, removed with the glide pose in 1.2.7) */
    {"r1_ears", "r1_ready_stance=1,r1_crouch_ears=100,trace=1" ",strafing=hold,camera_mode=shooter_strafing"},
    {"r1_sprint_moves", "r1_sprint=1,r1_sprint_speed=10,r1_sprint_arm_swing=150,r1_sprint_chest_twist=120,trace=1" ",strafing=hold,camera_mode=shooter_strafing"},
    {"r1_sprint_skate", "r1_sprint=1,r1_sprint_speed=10,r1_sprint_arm_swing=100,r1_sprint_chest_twist=100,r1_sprint_skate_left_arm=80,r1_sprint_skate_right_arm=40,trace=1" ",strafing=hold,camera_mode=shooter_strafing"},
    /* The mod's own camera on all the time (the scenarios above leave it to Strafe, which is never held here). */
    {"camera_modern", "camera_mode=modern,strafing=hold,trace=1"},
    {"camera_passive", "camera_mode=passive,strafing=hold,trace=1"},
    {"camera_modern_quiet", "camera_mode=modern,strafing=hold,trace=0"},
    /* Played by script, not at random (quick_landing_tick). */
    {"camera_quick_landing", "camera_mode=modern,strafing=hold,trace=1,trace_frames=1"},
    /* The same, stopped twice with the level on the screen (game_stopped). */
    {"camera_game_stopped", "camera_mode=modern,strafing=hold,trace=1,trace_frames=1"},
    /* Landings: a view the level holds the follow camera at, and a shake (landing_view_tick). */
    {"camera_landing_view", "camera_mode=modern,strafing=hold,trace=1,trace_frames=1"},
    /* What a level asks of the follow camera, on Kerwan (level_hints_tick). */
    {"camera_level_hints", "camera_mode=modern,strafing=hold,trace=1,trace_frames=1"},
    /* A low ceiling, a turning platform, warps, a fatal fall (small_things_tick). */
    {"camera_small_things", "camera_mode=modern,strafing=hold,trace=1,trace_frames=1"},
    /* Every way the picture changes hands between the game's cameras and the mod's (handovers_tick), the mod's camera on
     * all the time, and only while Strafe is held. */
    {"camera_handovers", "camera_mode=modern,strafing=hold,camera_side=left_right,trace=1,trace_frames=1"},
    {"camera_handovers_strafe", "camera_mode=original,strafing=hold,trace=1,trace_frames=1"},
    /* On the Magneboots' metal: walking, then a crouch and a wrench throw there (handovers_tick). */
    {"camera_magnet_wall", "camera_mode=modern,strafing=hold,trace=1,trace_frames=1"},
    /* Up a wall of it, over the ceiling and off (walls_tick): the camera tilting with him. */
    {"camera_on_walls", "camera_mode=modern,strafing=hold,trace=1,trace_frames=1"},
};
static const combo* current;
/* 0: none of them; 1 the first, 2 the second, 3 the Magneboots' metal, 4 a wall and a ceiling of it. */
static int handovers(void) {
    return strcmp(current->name, "camera_handovers") == 0 ? 1 : strcmp(current->name, "camera_handovers_strafe") == 0 ? 2
           : strcmp(current->name, "camera_magnet_wall") == 0 ? 3
           : strcmp(current->name, "camera_on_walls") == 0 ? 4 : 0;
}
static openrac_camera picture;  /* the picture on the screen (in those two)... */
static openrac_camera mods_set; /* ...the view the mod holds over the game's... */
static int mods_holds;          /* ...while it does */

/* The manifest's defaults (openrac-mod.json), apart from the testing toggles r1_ready_stance and
 * r1_sprint (off here, so the older recordings stay as they were; the last combinations turn them on). */
static const char* const defaults =
    "uya_movement=1,keep_momentum=1,firing_fixes=1,uya_wrench=1,uya_jump_height=off,uya_strafe=1,flips=0,"
    "uya_lock_strafe=1,lock_camera=1,target_reticles=shown,r2_shoot=1,quick_throw=1,r1_button=combo,"
    "trace=1,trace_frames=0"
    ",strafing=hold,camera_mode=shooter_strafing,aim_camera=1";

/* Finds `key` in a "k=v,k=v" list; copies its value into buf. */
static int lookup(const char* list, const char* key, char* buf, size_t size) {
    const size_t klen = strlen(key);
    const char* p = list;
    while (p && *p) {
        if (strncmp(p, key, klen) == 0 && p[klen] == '=') {
            const char* v = p + klen + 1;
            const char* end = strchr(v, ',');
            const size_t n = end ? (size_t)(end - v) : strlen(v);
            snprintf(buf, size, "%.*s", (int)n, v);
            return 1;
        }
        p = strchr(p, ',');
        if (p) {
            ++p;
        }
    }
    return 0;
}

static char setting_buf[64];
static const char* setting_text(const char* key) {
    if (lookup(current->values, key, setting_buf, sizeof setting_buf) || lookup(defaults, key, setting_buf, sizeof setting_buf)) {
        return setting_buf;
    }
    return "";
}

/* ======== The host ======== */

static void host_log(openrac_mod* m, int level, const char* text) {
    (void)m;
    out("log %d %s", level, text);
}
static char fail_reason[512];
static void host_fail(openrac_mod* m, const char* reason) {
    (void)m;
    snprintf(fail_reason, sizeof fail_reason, "%s", reason);
}
static int host_bool(openrac_mod* m, const char* key) {
    (void)m;
    return strcmp(setting_text(key), "1") == 0;
}
static int64_t host_int(openrac_mod* m, const char* key) {
    (void)m;
    return atoi(setting_text(key));
}
static double host_float(openrac_mod* m, const char* key) {
    (void)m;
    return atof(setting_text(key));
}
static const char* host_string(openrac_mod* m, const char* key) {
    (void)m;
    return setting_text(key);
}
static openrac_gaddr same_address(openrac_gaddr a) { return a; }
static openrac_gaddr same_level_address(int level, openrac_gaddr a) {
    (void)level;
    return a;
}
static int level_loaded = 0;
static int host_loaded_level(void) { return level_loaded; }

static openrac_pad_fn pad_fn;
static void* pad_user;
static openrac_pad_fn pad_fns[8]; /* every one the mod gave (pad_fn: the last), for camera_landing_view */
static void* pad_users[8];
static int pad_fn_count;
static int host_on_pad(openrac_mod* m, openrac_pad_fn fn, void* user) {
    (void)m;
    pad_fn = fn;
    pad_user = user;
    if (pad_fn_count < 8) {
        pad_fns[pad_fn_count] = fn;
        pad_users[pad_fn_count++] = user;
    }
    return 0;
}

#define MAX_FRAME_FNS 8
static openrac_frame_fn frame_fns[MAX_FRAME_FNS];
static void* frame_users[MAX_FRAME_FNS];
static int frame_fn_count;
static int host_on_frame(openrac_mod* m, openrac_frame_fn fn, void* user) {
    (void)m;
    if (frame_fn_count < MAX_FRAME_FNS) {
        frame_fns[frame_fn_count] = fn;
        frame_users[frame_fn_count] = user;
        frame_fn_count++;
    }
    return 0;
}

/* On-screen drawing: a simple projection; each frame's drawing is summarised in the output. */
static openrac_overlay_fn overlay_fn;
static void* overlay_user;
static int host_on_overlay(openrac_mod* m, openrac_overlay_fn fn, void* user) {
    (void)m;
    overlay_fn = fn;
    overlay_user = user;
    return OPENRAC_HOOK_OK;
}
static int draw_rects, draw_texts;
static char draw_last_text[160];
static int overlay_project(void* c, const float w[3], float* sx, float* sy) {
    (void)c;
    if (w[1] < -5.0f) {
        return 0; /* "behind the camera" */
    }
    *sx = 256.0f + w[0] * 4.0f;
    *sy = 224.0f - w[2] * 4.0f;
    return *sx >= 0.0f && *sx < 512.0f && *sy >= 0.0f && *sy < 448.0f;
}
static void overlay_rect(void* c, float x, float y, float w, float h, uint32_t rgba) {
    (void)c, (void)x, (void)y, (void)w, (void)h, (void)rgba;
    draw_rects++;
}
static void overlay_text(void* c, float x, float y, float h, uint32_t rgba, const char* s) {
    (void)c, (void)x, (void)y, (void)h, (void)rgba;
    draw_texts++;
    snprintf(draw_last_text, sizeof draw_last_text, "%s", s);
}
static float overlay_text_width(void* c, float h, const char* s) {
    (void)c;
    return h * 0.5f * (float)strlen(s);
}
static void draw_overlay(void) {
    if (!overlay_fn) {
        return;
    }
    openrac_overlay o;
    memset(&o, 0, sizeof o);
    o.size = sizeof o;
    o.project = overlay_project;
    o.rect = overlay_rect;
    o.text = overlay_text;
    o.text_width = overlay_text_width;
    o.aspect = 16.0f / 9.0f;
    draw_rects = draw_texts = 0;
    draw_last_text[0] = 0;
    overlay_fn(overlay_user, &o);
    if (draw_rects || draw_texts) {
        out("overlay rects %d texts %d last \"%s\"", draw_rects, draw_texts, draw_last_text);
    }
}

static int host_camera_set(openrac_mod* m, const openrac_camera* c) {
    (void)m;
    mods_holds = c != NULL;
    if (c) {
        mods_set = *c;
    }
    if (!c) {
        out("camera_set release");
    } else {
        /* OpenRAC refuses rows that aren't unit vectors at right angles: said here, a proper turn (not mirrored) too. */
        float worst = 0.0f;
        for (int i = 0; i < 3; ++i) {
            const int j = (i + 1) % 3, k = (i + 2) % 3;
            worst = fmaxf(worst, fabsf(c->forward[j] * c->left[k] - c->forward[k] * c->left[j] - c->up[i]));
            worst = fmaxf(worst, fabsf(c->left[j] * c->up[k] - c->left[k] * c->up[j] - c->forward[i]));
        }
        if (!(worst < 2e-6f)) {
            out("camera_set: its rows are %g off", worst);
        }
        out("camera_set eye %a %a %a fwd %a %a %a", c->eye[0], c->eye[1], c->eye[2], c->forward[0], c->forward[1],
            c->forward[2]);
    }
    return OPENRAC_HOOK_OK;
}
static int host_camera_view(openrac_camera* v) {
    if (handovers()) {
        *v = picture;
        return OPENRAC_HOOK_OK;
    }
    memset(v, 0, sizeof *v);
    v->eye[1] = -6.0f;
    v->eye[2] = 2.5f;
    v->forward[1] = 1.0f;
    return OPENRAC_HOOK_OK;
}
static float flat_wall = 1000.0f; /* ...and, in camera_on_walls, a wall across his way (x) */
static float flat_ceiling, flat_floor; /* camera_small_things: the level is these two heights; else a line hits at random */
static int host_collision_line(const float from[3], const float to[3], uint32_t flags, int32_t ignore,
                               openrac_line_hit* hit) {
    out("line %a %a %a -> %a %a %a flags %u ignore %d", from[0], from[1], from[2], to[0], to[1], to[2], flags, ignore);
    memset(hit, 0, sizeof *hit);
    if (strcmp(current->name, "camera_small_things") == 0 || handovers()) {
        const float z = to[2] > from[2] ? flat_ceiling : flat_floor;
        hit->moby = -1;
        hit->surface = 1;
        hit->hit = (from[2] < z) != (to[2] < z);
        for (int i = 0; i < 3 && hit->hit; ++i) {
            hit->point[i] = i == 2 ? z : from[i] + (to[i] - from[i]) * (z - from[2]) / (to[2] - from[2]);
        }
        if (handovers() == 4 && (from[0] < flat_wall) != (to[0] < flat_wall)) {
            const float share = (flat_wall - from[0]) / (to[0] - from[0]);
            if (!hit->hit || share * fabsf(to[2] - from[2]) < fabsf(z - from[2])) {
                hit->hit = 1;
                for (int i = 0; i < 3; ++i) {
                    hit->point[i] = from[i] + (to[i] - from[i]) * share;
                }
            }
        }
        return 0;
    }
    hit->hit = (int)(rnd() % 2);
    hit->moby = -1;
    return 0;
}
static int host_play_status(openrac_play_status* s) {
    (void)s;
    return 0;
}
/* Host calls the mod makes that this stand-in has nothing behind: each answers "none here", as a port without
 * that part would (no keys or mouse moved, no objects listed, no folder, no skeleton, a PlayStation pad). The mod
 * is told the newest interface, so it calls them without asking; a call left empty here is a crash. */
static const openrac_input* host_input(void) {
    static openrac_input in;
    in.size = sizeof in;
    in.tick = (uint32_t)tick_no;
    return &in;
}
static int host_moby_list(openrac_moby* list, int max) {
    (void)list;
    (void)max;
    return 0;
}
static int host_moby_drive(openrac_mod* m, int slot, int on) {
    (void)m;
    (void)slot;
    (void)on;
    return OPENRAC_HOOK_UNKNOWN;
}
static int host_on_moby_hit(openrac_mod* m, openrac_hit_fn fn, void* user) {
    (void)m;
    (void)fn;
    (void)user;
    return OPENRAC_HOOK_OK; /* (taken; nothing is ever hit here) */
}
static int host_moby_hit(openrac_mod* m, const openrac_hit* hit) {
    (void)m;
    (void)hit;
    return OPENRAC_HOOK_UNKNOWN;
}
static int host_moby_hide(openrac_mod* m, int slot, int hidden) {
    (void)m;
    (void)slot;
    (void)hidden;
    return OPENRAC_HOOK_UNKNOWN;
}
static const char* host_data_dir(openrac_mod* m) {
    (void)m;
    return NULL;
}
static int host_on_mods_loaded(openrac_mod* m, openrac_frame_fn fn, void* user) {
    (void)m;
    (void)fn;
    (void)user;
    return OPENRAC_OK; /* (no other mod here: nothing to look for) */
}
static int host_service_find(openrac_mod* m, const char* name, uint32_t min_version, openrac_service* out) {
    (void)m;
    (void)name;
    (void)min_version;
    (void)out;
    return OPENRAC_E_UNKNOWN;
}
static int host_service_provide(openrac_mod* m, const char* name, uint32_t version, const void* table, uint32_t size) {
    (void)m;
    (void)name;
    (void)version;
    (void)table;
    (void)size;
    return OPENRAC_OK; /* (offered; no other mod here to find it) */
}
static int host_hero_set_joints(openrac_mod* m, const openrac_joint_offset* joints, int count) {
    (void)m;
    (void)joints;
    (void)count;
    return OPENRAC_HOOK_UNKNOWN;
}
static int host_on_overlay_phases(openrac_mod* m, openrac_overlay_fn fn, void* user, uint32_t phases) {
    (void)m;
    (void)fn;
    (void)user;
    (void)phases;
    return OPENRAC_HOOK_UNKNOWN; /* (the mod then asks on_overlay, above) */
}
static int host_button_label(openrac_mod* m, uint32_t button, char* text, uint32_t size) {
    (void)m;
    (void)button;
    if (text && size) {
        text[0] = 0;
    }
    return OPENRAC_BUTTONS_PLAYSTATION;
}
static int host_game_data_dir(openrac_mod* m, const char* game, char* text, uint32_t size) {
    (void)m;
    (void)game;
    (void)text;
    (void)size;
    return OPENRAC_HOOK_UNKNOWN;
}
static int host_moby_joint_position(int slot, int joint, float pos[3]) {
    (void)slot;
    (void)joint;
    (void)pos;
    return OPENRAC_HOOK_UNKNOWN;
}
static int host_overlay_image_create(openrac_mod* m, const openrac_overlay_image* image) {
    (void)m;
    (void)image;
    return OPENRAC_HOOK_UNKNOWN;
}

static int host_moby_slot_of(openrac_gaddr moby) {
    if (moby == HERO_MOBY) {
        return 3;
    }
    return moby == ITEM_MOBY && current && strcmp(current->name, "ghost_wrench") == 0 ? 5 : -1;
}

/* The per-object update gate, and a stand-in for the thrown wrench's own update (state 10 out,
 * 11 back; a wall hit halves the speed and turns it back; it lifts off the floor unless the
 * hero's byte +0x20B3 is set). */
static openrac_moby_update_fn moby_gate;
static void* moby_gate_user;
static int host_on_moby_update(openrac_mod* m, openrac_moby_update_fn fn, void* user) {
    (void)m;
    moby_gate = fn;
    moby_gate_user = user;
    return OPENRAC_HOOK_OK;
}
#define WRENCH_DATA 0x01F32000u
static void fake_wrench_update(void) {
    uint8_t st = ram[ITEM_MOBY + 0x20];
    float speed;
    memcpy(&speed, ram + WRENCH_DATA + 0x60, 4);
    if (st == 0) {
        if (chance(12)) { /* a throw */
            ram[ITEM_MOBY + 0x20] = 10;
            wrf(WRENCH_DATA + 0x60, 0.5f);
            wr16(WRENCH_DATA + 0x76, chance(30) ? 1 : 0);
            out("wrench thrown");
        }
        return;
    }
    memcpy(&speed, ram + WRENCH_DATA + 0x60, 4);
    float x;
    memcpy(&x, ram + ITEM_MOBY + 0x10, 4);
    const int no_lift = ram[disc->hero + 0x20B3] != 0;
    int16_t collided;
    memcpy(&collided, ram + WRENCH_DATA + 0x76, 2);
    if (st == 10) {
        x += speed;
        speed = speed > 0.04f ? speed - 0.04f : 0.0f;
        if (speed == 0.0f) {
            st = 11;
        }
        if (chance(25) || collided) { /* hit a wall */
            speed *= 0.5f;
            st = 11;
        }
    } else {
        x -= 0.3f;
        if (chance(20)) {
            st = 0;
        }
    }
    wrf(ITEM_MOBY + 0x10, x);
    wr16(WRENCH_DATA + 0x76, 0);
    ram[ITEM_MOBY + 0x20] = st;
    wrf(WRENCH_DATA + 0x60, speed);
    memcpy(&speed, ram + WRENCH_DATA + 0x60, 4);
    out("wrench state %d speed %a no_lift %d lift byte now %d", ram[ITEM_MOBY + 0x20], speed, no_lift,
        ram[disc->hero + 0x20B3]);
}

/* ======== Game functions the mod calls ======== */

static void game_orbit_clamp(int32_t mode) { out("game orbit_clamp %d", mode); }
static void game_start_slide(void) { out("game start_slide"); }
static void game_lateral_spring(float a, float b) { out("game lateral_spring %a %a", a, b); }
static int32_t game_play_sound(int32_t id, int32_t flags, uint32_t moby) {
    out("game play_sound %d %d %08x", id, flags, moby);
    return 0;
}
/* The game's moby_point_position: here the muzzle is 0.4 in front of the moby's place. */
static void game_moby_point(uint32_t moby, int32_t point, uint32_t dst) {
    for (int i = 0; i < 3; ++i) {
        float v;
        memcpy(&v, ram + moby + 0x10 + 4 * i, 4);
        wrf(dst + 4u * (uint32_t)i, v + (i == 0 ? 0.4f : 0.0f));
    }
    out("game moby_point %08x %d", moby, point);
}

/* Room on the game's stack for calls that write into memory. */
#define SIM_STACK_TOP 0x01F80000u
static uint32_t sim_stack = SIM_STACK_TOP;
static openrac_gaddr host_stack_push(uint32_t size, openrac_gaddr* saved) {
    *saved = sim_stack;
    sim_stack = (sim_stack - size) & ~15u;
    return sim_stack;
}
static void host_stack_pop(openrac_gaddr saved) { sim_stack = saved; }

static void* host_function(const char* name) {
    if (strcmp(name, disc->moby_point) == 0) return (void*)game_moby_point;
    if (strcmp(name, disc->orbit_clamp) == 0) return (void*)game_orbit_clamp;
    if (strcmp(name, disc->start_slide) == 0) return (void*)game_start_slide;
    if (strcmp(name, disc->lateral_spring) == 0) return (void*)game_lateral_spring;
    if (strcmp(name, disc->play_sound) == 0) return (void*)game_play_sound;
    out("unknown function %s", name);
    return NULL;
}

/* ======== Hook points ======== */

/* The game's own code behind each hook point records its call. Hooks chain: a second mod hook on
 * the same point gets the first as its "original". */
enum {
    H_PAD,
    H_MOTION,
    H_TURN,
    H_PLANAR,
    H_CAMERA,
    H_ADVANCE,
    H_APPROACH,
    H_HERO_UPDATE,
    H_ENTER,
    H_MOVEMENT,
    H_ITEMS,
    H_STEER,
    H_LEVEL,
    H_BLASTER,
    H_RYNO,
    H_GOLD_DEV,
    H_COUNT
};

typedef struct {
    const char* id;
    const char* alias;
    const char* signature;
    void* game;  /* the game's own code */
    void* top;   /* what the game calls: the last hook taken, or its own code */
} hook_point;

static hook_point points[H_COUNT];

#define TOP(i) (points[i].top)
static void call_motion(void) { ((void (*)(void))TOP(H_MOTION))(); }
static void call_turn(int32_t m, float a, float d, float l) {
    ((void (*)(int32_t, float, float, float))TOP(H_TURN))(m, a, d, l);
}
static void call_planar(float a) { ((void (*)(float))TOP(H_PLANAR))(a); }
static void call_approach(float up, float down) { ((void (*)(float, float))TOP(H_APPROACH))(up, down); }
static int32_t call_enter(int32_t st, int32_t force) { return ((int32_t(*)(int32_t, int32_t))TOP(H_ENTER))(st, force); }
static void call_items(void) { ((void (*)(void))TOP(H_ITEMS))(); }
static void call_movement(void) { ((void (*)(void))TOP(H_MOVEMENT))(); }
static void call_steer(float s) { ((void (*)(float))TOP(H_STEER))(s); }

/* The tick's numbers, for the stand-in game's own calls. */
static float tick_ft, tick_fs2;

static int pick_state(void);
static int flip_left; /* ticks left of a flip the mod started (lay_out_tick) */

static void game_pad(uint32_t pad, uint32_t report, int32_t size) {
    out("orig pad %08x %08x %d mem %08x", pad, report, size, fingerprint());
}
static void game_turn(int32_t mode, float a, float d, float l) {
    out("orig turn %d %a %a %a mem %08x", mode, a, d, l, fingerprint());
    wrf(HERO(OMNI_HERO_YAW_RATE), pick_float(-0.5f, 0.5f));
    wrf(HERO(OMNI_HERO_YAW_ERROR), pick_float(-3.0f, 3.0f));
}
static void game_planar(float a) { out("orig planar %a mem %08x", a, fingerprint()); }
static void game_approach(float up, float down) {
    out("orig approach %a %a mem %08x", up, down, fingerprint());
    if (chance(20)) {
        wrf(HERO(OMNI_HERO_TARGET_SPEED), pick_float(0.0f, 0.3f));
    }
}
/* The state machine's motion input: it turns him, eases his speed and sets his velocity. */
static void game_motion(void) {
    out("orig motion mem %08x", fingerprint());
    const int turns = pick_int(0, 2);
    for (int i = 0; i < turns; ++i) {
        switch (pick_int(0, 2)) {
            case 0: /* the first game's wrench lock-on numbers */
                call_turn(0, G1_WRENCH_TURN_ACCEL * tick_fs2, G1_WRENCH_TURN_DAMP * tick_fs2,
                          G1_WRENCH_TURN_LIMIT * tick_ft);
                break;
            case 1: /* the slowed firing turn */
                call_turn(1, 0.003f * tick_fs2, 0.04f * tick_fs2, 4.3633232f * tick_ft);
                break;
            default:
                call_turn(pick_int(0, 2), pick_float(0.0f, 0.05f), pick_float(0.0f, 0.3f), pick_float(0.0f, 0.3f));
        }
    }
    if (chance(70)) {
        const float brake = (chance(50) ? G1_RUN_BRAKE : G1_TURNAROUND_BRAKE) * tick_fs2 / 3600.0f;
        call_approach(pick_float(0.0f, 0.01f), chance(60) ? brake : pick_float(0.0f, 0.01f));
    }
    if (chance(70)) {
        call_planar(chance(40) ? 99999.0f : pick_float(-4.0f, 4.0f));
    }
}
static void follow_camera_step(void); /* (below) */
static void game_camera(uint32_t cam) {
    out("orig camera %08x mem %08x", cam, fingerprint());
    if (handovers()) {
        follow_camera_step();
        return;
    }
    wrf(disc->blend_weight, pick_float(0.0f, 1.0f));
    wr16(CAM_VARS + 0x12, (uint16_t)pick_int(0, 9));
}
static void game_advance(void) { out("orig advance mem %08x", fingerprint()); }
static int32_t game_enter(int32_t st, int32_t force) {
    out("orig enter %d %d mem %08x", st, force, fingerprint());
    wr32(HERO(OMNI_HERO_PREV_STATE), rd32(HERO(OMNI_HERO_STATE)));
    wr32(HERO(OMNI_HERO_STATE), (uint32_t)st);
    return 1;
}
static void game_movement(void) {
    out("orig movement mem %08x", fingerprint());
    if (chance(50)) {
        call_steer(pick_float(0.0f, 0.2f));
    }
}
static void game_items(void) { out("orig items mem %08x", fingerprint()); }
static void game_steer(float s) { out("orig steer %a mem %08x", s, fingerprint()); }
/* The hero's whole update: motion input, a possible state change, items, movement. */
static void game_hero_update(void) {
    out("orig hero_update mem %08x", fingerprint());
    call_motion();
    if (chance(25)) {
        out("enter -> %d", call_enter(pick_state(), 0));
    }
    call_items();
    call_movement();
}
static void game_level(void) { out("orig level mem %08x", fingerprint()); }
static uint32_t game_blaster(int32_t a, uint32_t b, uint32_t c, uint32_t d) {
    out("orig blaster %d %u %u %u", a, b, c, d);
    return TARGET_MOBY;
}
static uint32_t game_ryno(uint32_t a, uint32_t b, uint32_t c, float x, float y, float z) {
    out("orig ryno %u %u %u %a %a %a", a, b, c, x, y, z);
    return TARGET_MOBY;
}
static void game_gold_dev(uint32_t a, uint32_t b, uint32_t c) { out("orig gold_dev %u %u %u", a, b, c); }

static void define_points(void) {
/* Mods ask by the SDK's dotted id (rac1.hpp) or by the C name. */
#define POINT(i, name, dotted, fn) \
    points[i] = (hook_point){dotted, OPENRAC_RAC1_HOOK_##name, OPENRAC_RAC1_SIG_##name, (void*)(fn), (void*)(fn)}
    POINT(H_PAD, Pad_ProcessReport, "rac1.pad.process_report", game_pad);
    POINT(H_MOTION, Hero_UpdateMotionInput, "rac1.player.update_motion_input", game_motion);
    POINT(H_TURN, Hero_TurnToHeading, "rac1.player.turn_to_heading", game_turn);
    POINT(H_PLANAR, Hero_SetPlanarVelocity, "rac1.player.set_planar_velocity", game_planar);
    POINT(H_CAMERA, FollowCamera_ApplyOverrides, "rac1.camera.follow.apply_overrides", game_camera);
    POINT(H_ADVANCE, Hero_AdvanceAnimation, "rac1.player.advance_animation", game_advance);
    POINT(H_APPROACH, Hero_ApproachSpeed, "rac1.player.approach_speed", game_approach);
    POINT(H_HERO_UPDATE, Hero_Update, "rac1.player.update", game_hero_update);
    POINT(H_ENTER, Hero_EnterMoveState, "rac1.player.enter_move_state", game_enter);
    POINT(H_MOVEMENT, Hero_UpdateMovement, "rac1.player.update_movement", game_movement);
    POINT(H_ITEMS, Hero_UpdateEquippedItems, "rac1.player.update_equipped_items", game_items);
    POINT(H_STEER, Hero_SteerPlanarVelocity, "rac1.player.steer_planar_velocity", game_steer);
    POINT(H_LEVEL, Level_UpdatePlay, "rac1.level.update_play", game_level);
    POINT(H_BLASTER, Weapon_Blaster_PickTarget, "rac1.weapon.blaster.pick_target", game_blaster);
    POINT(H_RYNO, Weapon_Ryno_PickTarget, "rac1.weapon.ryno.pick_target", game_ryno);
    POINT(H_GOLD_DEV, Weapon_GoldDevastator_PickTarget, "rac1.weapon.gold_devastator.pick_target", game_gold_dev);
#undef POINT
}

static int host_hook(openrac_mod* m, const char* name, const char* signature, void* replacement, void** original) {
    (void)m;
    for (int i = 0; i < H_COUNT; ++i) {
        hook_point* p = &points[i];
        if (strcmp(name, p->id) != 0 && strcmp(name, p->alias) != 0) {
            continue;
        }
        if (strcmp(signature, p->signature) != 0) {
            out("hook %s refused: signature %s", p->alias, signature);
            return OPENRAC_HOOK_SIGNATURE;
        }
        *original = p->top;
        p->top = replacement;
        out("hook %s", p->alias);
        return OPENRAC_HOOK_OK;
    }
    out("hook %s refused: unknown", name);
    return OPENRAC_HOOK_UNKNOWN;
}

/* ======== Laying out a tick ======== */

static const int states[] = {0x00, 0x01, 0x02, 0x03, 0x04, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0E,
                             0x10, 0x11, 0x13, 0x14, 0x15, 0x17, 0x1C, 0x1E, 0x20, 0x23, 0x2D, 0x3F, 0x4C, 0x73, 0x81};
static const int modes[] = {0, 1, 2, 3, 4, 5, 6, 8, 0xC};
static const int items[] = {0, 2, 8, 8, 8, 15, 16, 21, 9};
static const uint32_t pad_bits[] = {OMNI_PAD_L2, OMNI_PAD_R2, OMNI_PAD_L1, OMNI_PAD_R1, OMNI_PAD_CIRCLE, OMNI_PAD_CROSS, OMNI_PAD_SQUARE,
                                    0x0200, 0x0400};

static int pick_state(void) { return states[rnd() % (sizeof states / sizeof states[0])]; }

static uint32_t pick_buttons(int percent_each) {
    uint32_t b = 0;
    for (size_t i = 0; i < sizeof pad_bits / sizeof pad_bits[0]; ++i) {
        if (chance(percent_each)) {
            b |= pad_bits[i];
        }
    }
    return b;
}

/* The objects that stay put between ticks: his moby, its class and animation sequences, the
 * follow camera and the item. */
static void lay_out_world(void) {
    wr32(HERO_MOBY + OMNI_MOBY_CLASS, HERO_CLASS);
    for (int seq = 0; seq < 8; ++seq) {
        const uint32_t rec = SEQ_TABLE + 0x100u * (uint32_t)seq;
        const int keys = 6 + seq;
        wr32(HERO_CLASS + OMNI_CLASS_SEQS + 4u * (uint32_t)seq, rec);
        wr8(rec + OMNI_SEQ_FRAME_COUNT, (uint8_t)keys);
        wr8(rec + OMNI_SEQ_TRIGGER_COUNT, 2);
        for (int k = 0; k < keys; ++k) {
            const uint32_t data = KEY_DATA + 0x400u * (uint32_t)seq + 0x10u * (uint32_t)k;
            wrf(data, 0.25f + 0.05f * (float)k);
            wr32(rec + OMNI_SEQ_FRAMES + 4u * (uint32_t)k, data);
        }
        /* Two sound triggers after the keys: place in the high half, sound in the low. */
        wr32(rec + OMNI_SEQ_FRAMES + 4u * (uint32_t)keys, (uint32_t)(16 << 16) | 101u);
        wr32(rec + OMNI_SEQ_FRAMES + 4u * (uint32_t)(keys + 1), (uint32_t)(60 << 16) | 102u);
    }
    wr32(FOLLOW_CAM + OMNI_CAMERA_VARS, CAM_VARS);
    wr16(ITEM_MOBY + 0xA6, 0x99);
}

/* Each tick: a new random situation, keeping a little continuity (the state mostly carries on). */
static void lay_out_tick(void) {
    /* Did the mod set up a strafe flip last tick (the flick it adds to the press history)? Then
     * the game would be in the high jump now. */
    int flip_started = 0;
    for (int i = 0; i < 30; ++i) {
        flip_started |= (rd32(PAD(OMNI_PAD_HIST_BTN + 4 * i)) & OMNI_PAD_FLICK) != 0;
    }

    const int pal = strcmp(disc->version, "pal") == 0;
    tick_ft = pal ? 0.02f : 1.0f / 60.0f;
    tick_fs2 = pal ? 1.44f : 1.0f;
    const int unset = chance(3); /* now and then the game hasn't set its timing yet */
    wrf(disc->frame_time, unset ? 0.0f : tick_ft);
    wrf(disc->frame_time_sq, tick_ft * tick_ft);
    wrf(disc->frame_scale_sq, tick_fs2);
    wrf(disc->frame_scale, pal ? 1.2f : 1.0f);
    wr32(disc->cam_option, (uint32_t)pick_int(0, 2));
    wr32(disc->game_mode, chance(4) ? 1u : 0u);
    wrf(disc->camera_yaw, pick_float(-3.14f, 3.14f));
    wr32(disc->follow_cam, chance(95) ? FOLLOW_CAM : 0u);
    wr16(FOLLOW_CAM + OMNI_CAMERA_KIND, chance(90) ? 0 : 2);
    wr32(CAM_VARS + OMNI_CAMERA_TURN_FLAGS, (uint32_t)pick_int(0, 3));
    wrf(disc->cam_gain, pick_float(0.01f, 0.08f));
    for (int i = 0; i < 4; ++i) {
        wrf(disc->cam_matrix + 4u * (uint32_t)i, pick_float(-1.0f, 1.0f));
    }

    /* The hero. */
    const int old_state = (int)rd32(HERO(OMNI_HERO_STATE));
    const int st = chance(75) ? old_state : pick_state();
    const int timer = st == old_state ? (int)rd32(HERO(OMNI_HERO_STATE_TIMER)) + 1 : 0;
    wr32(HERO(OMNI_HERO_STATE), (uint32_t)st);
    wr32(HERO(OMNI_HERO_PREV_STATE), (uint32_t)(st == old_state ? (int)rd32(HERO(OMNI_HERO_PREV_STATE)) : old_state));
    wr32(HERO(OMNI_HERO_STATE_TIMER), (uint32_t)timer);
    wr32(HERO(OMNI_HERO_CONTROL_MODE), (uint32_t)modes[rnd() % (sizeof modes / sizeof modes[0])]);
    wr32(HERO(OMNI_HERO_STEP), (uint32_t)pick_int(0, 2));
    wr32(HERO(OMNI_HERO_MOBY), chance(97) ? HERO_MOBY : 0u);
    wr8(HERO(OMNI_HERO_VEHICLE_MODE), chance(95) ? 0 : 1);
    {
        const uint8_t gravity = chance(85) ? 0 : 1;
        if (strcmp(current->name, "ghost_wrench") != 0) {
            wr8(HERO(OMNI_HERO_GRAVITY_MODE), gravity);
        }
    }

    const float stick = chance(15) ? 0.0f : pick_float(0.0f, 1.0f);
    const float angle = pick_float(-3.14f, 3.14f);
    wrf(HERO(OMNI_HERO_STICK), stick);
    wrf(HERO(OMNI_HERO_STICK_X), stick * sinf(angle));
    wrf(HERO(OMNI_HERO_STICK_Y), stick * cosf(angle));
    for (int i = 0; i < 4; ++i) {
        wrf(HERO(OMNI_HERO_STICK_DIR + 4 * i), pick_float(-1.0f, 1.0f));
    }
    for (int i = 0; i < 3; ++i) {
        wrf(HERO(OMNI_HERO_MOMENTUM + 4 * i), pick_float(-0.4f, 0.4f));
        wrf(HERO(OMNI_HERO_GROUND_NORMAL + 4 * i), i == 2 ? 1.0f : 0.0f);
        wrf(HERO(OMNI_HERO_POS + 4 * i), pick_float(-50.0f, 50.0f));
        wrf(HERO(OMNI_HERO_DISPLACEMENT + 4 * i), pick_float(-0.2f, 0.2f));
    }
    wrf(HERO(OMNI_HERO_FACING), pick_float(-3.14f, 3.14f));
    wrf(HERO(OMNI_HERO_MOVE_YAW), pick_float(-3.14f, 3.14f));
    wrf(HERO(OMNI_HERO_YAW_ERROR), pick_float(-3.14f, 3.14f));
    wrf(HERO(OMNI_HERO_YAW_RATE), pick_float(-0.3f, 0.3f));
    wrf(HERO(OMNI_HERO_SPEED_XY), pick_float(0.0f, 0.3f));
    wrf(HERO(OMNI_HERO_FLAT_SPEED), pick_float(0.0f, 0.3f));
    wrf(HERO(OMNI_HERO_TARGET_SPEED), pick_float(0.0f, 0.3f));
    wrf(HERO(OMNI_HERO_GROUND_SPEED), pick_float(0.0f, 0.3f));
    wrf(HERO(OMNI_HERO_PUSH), chance(90) ? 0.0f : 0.05f);
    wrf(HERO(OMNI_HERO_GROUND_DISTANCE), pick_float(0.0f, 8.0f));
    wrf(HERO(OMNI_HERO_LAST_GROUND_Z), pick_float(-5.0f, 5.0f));
    wrf(HERO(OMNI_HERO_AIR_STICK_SPEED), pick_float(0.0f, 0.2f));
    wrf(HERO(OMNI_HERO_DRIFT_SPEED), pick_float(0.0f, 0.2f));
    wr16(HERO(OMNI_HERO_UNK308), chance(85) ? 0 : 1);
    wr16(HERO(OMNI_HERO_AIR_FRAMES), (uint16_t)pick_int(0, 12));
    wr16(HERO(OMNI_HERO_PAST_APEX), chance(50) ? 0 : 1);
    wr16(HERO(OMNI_HERO_TURNAROUND), chance(80) ? 0 : 1);
    wr32(HERO(OMNI_HERO_TAKEOFF_FRAME), (uint32_t)pick_int(0, 8));
    wr32(HERO(OMNI_HERO_FRAMES_TO_LAND), (uint32_t)pick_int(0, 30));
    wr32(HERO(OMNI_HERO_UNK450), (uint32_t)pick_int(0, 4));
    wr32(HERO(OMNI_HERO_RAIL_LAND), chance(90) ? 0u : 1u);
    wr8(HERO(OMNI_HERO_ON_ICE), chance(90) ? 0 : 1);
    wr8(HERO(OMNI_HERO_ON_SLIP), chance(90) ? 0 : 1);
    wr32(HERO(OMNI_HERO_MELEE_TARGET), chance(70) ? 0u : TARGET_MOBY);
    wr32(HERO(OMNI_HERO_HEADING_LOCKED), chance(50) ? 0u : 1u);
    wr32(HERO(OMNI_HERO_ATTACK_RECORD), (uint32_t)pick_int(-1, 5));

    wrf(HERO(OMNI_HERO_ANIM_FRAME), (float)pick_int(0, 40) + (chance(50) ? 0.5f : 0.0f));
    wrf(HERO(OMNI_HERO_ANIM_SPEED), pick_float(0.2f, 1.5f));
    wr32(HERO(OMNI_HERO_ANIM_FLAGS), chance(80) ? 0u : 2u);
    wr32(HERO(OMNI_HERO_ANIM_CHANGING), chance(80) ? 0u : 1u);
    wr32(HERO(OMNI_HERO_ANIM_BLEND_CURVE), chance(80) ? 0xFFFFFFFFu : 1u);
    wr32(HERO(OMNI_HERO_ANIM_LOOP_FRAME), chance(85) ? 0xFFFFFFFFu : 3u);
    wr32(HERO(OMNI_HERO_ANIM_QUEUED), chance(85) ? 0u : 1u);

    wr32(HERO(OMNI_HERO_ITEM_ID), (uint32_t)items[rnd() % (sizeof items / sizeof items[0])]);
    wr32(HERO(OMNI_HERO_ITEM_STATE), chance(80) ? 2u : 1u);
    wr32(HERO(OMNI_HERO_ITEM_MOBY), chance(90) ? ITEM_MOBY : 0u);
    wr8(HERO(OMNI_HERO_ITEM_THROWN), chance(85) ? 0 : 1);
    wr8(HERO(OMNI_HERO_ITEM_ANIM), chance(60) ? 0 : 1);
    wr16(HERO(OMNI_HERO_ITEM_FLAG), chance(70) ? 0 : 1);

    /* His animation: mostly the walk or run, playing steadily. */
    const int seq = chance(70) ? pick_int(OMNI_SEQ_WALK, OMNI_SEQ_RUN) : pick_int(0, 7);
    wr8(HERO_MOBY + OMNI_MOBY_SEQ, (uint8_t)seq);
    wr8(HERO_MOBY + OMNI_MOBY_PREV_SEQ, (uint8_t)(chance(85) ? seq : pick_int(0, 7)));
    wr8(HERO_MOBY + OMNI_MOBY_FRAME, (uint8_t)pick_int(0, 6 + seq));
    wr8(HERO_MOBY + OMNI_MOBY_NEXT, (uint8_t)pick_int(0, 5));
    wrf(HERO_MOBY + OMNI_MOBY_ANIM_TIME, pick_float(0.0f, 1.0f));

    /* The pad: what's held, the press history ring and its stick angles, the analog pressures. */
    const uint32_t held = pick_buttons(25);
    wr32(PAD(OMNI_PAD_HELD), held);
    wr32(PAD(OMNI_PAD_PRESSED), held & pick_buttons(40));
    wr32(PAD(OMNI_PAD_RELEASED), pick_buttons(8));
    wr32(PAD(OMNI_PAD_PREV_HELD), pick_buttons(25));
    wr32(PAD(OMNI_PAD_RAW_HELD), held);
    wr32(PAD(OMNI_PAD_RAW_PRESSED), held & pick_buttons(40));
    wr32(PAD(OMNI_PAD_RAW_RELEASED), pick_buttons(8));
    wr32(PAD(OMNI_PAD_PREV_RAW_HELD), pick_buttons(25));
    wr32(PAD(OMNI_PAD_LATCHED), held);
    wr16(PAD(OMNI_PAD_PRESS_LOCK), chance(90) ? 0 : 1);
    wr16(PAD(OMNI_PAD_HIST_IDX), (uint16_t)pick_int(0, 29));
    wr32(PAD(OMNI_PAD_HIST_COUNT), (uint32_t)pick_int(0, 30));
    for (int i = 0; i < 30; ++i) {
        wr32(PAD(OMNI_PAD_HIST_BTN + 4 * i), pick_buttons(6));
        wrf(PAD(OMNI_PAD_HIST_ANG + 4 * i), pick_float(-3.14f, 3.14f));
    }
    for (int i = 0; i < 16; ++i) {
        wrf(PAD(OMNI_PAD_ANALOG + 4 * i), chance(70) ? 0.0f : pick_float(0.0f, 1.0f));
    }

    level_loaded = chance(97) ? 1 : -1;

    /* Most ticks lean toward one of the situations the mod acts in, so each feature gets plenty of
     * coverage rather than an occasional lucky roll. */
    /* A flip lasts a while: keep him in the high jump for its length. */
    if (flip_started) {
        flip_left = pick_int(15, 45);
    }
    const int in_flip = flip_left > 0;
    if (in_flip) {
        --flip_left;
    }
    switch (in_flip ? 3 : pick_int(0, 4)) {
        case 1: { /* swinging the wrench */
            static const int swing_states[] = {0x13, 0x13, 0x15, 0x14, 0x00, 0x02, 0x07};
            wr32(HERO(OMNI_HERO_STATE), (uint32_t)swing_states[rnd() % 7]);
            wr32(HERO(OMNI_HERO_CONTROL_MODE), (uint32_t)pick_int(0, 6));
            wr32(HERO(OMNI_HERO_ITEM_ID), 8);
            wr32(HERO(OMNI_HERO_ITEM_STATE), 2);
            wr32(HERO(OMNI_HERO_ITEM_MOBY), ITEM_MOBY);
            wr32(HERO(OMNI_HERO_ATTACK_RECORD), (uint32_t)pick_int(0, 3));
            wr32(HERO(OMNI_HERO_STATE_TIMER), (uint32_t)pick_int(0, 60));
            wr16(PAD(OMNI_PAD_HIST_IDX), 10);
            wr32(PAD(OMNI_PAD_HIST_COUNT), 30);
            for (int back = 1; back <= 30; ++back) {
                uint32_t b = 0;
                if (chance(back < 12 ? 25 : 5)) b |= OMNI_PAD_SQUARE;
                if (chance(back < 12 ? 12 : 3)) b |= OMNI_PAD_CROSS;
                wr32(PAD(OMNI_PAD_HIST_BTN + 4 * ((10 - back + 30) % 30)), b);
            }
            break;
        }
        case 2:   /* strafing on the ground */
        case 3: { /* strafing in the air */
            static const int ground[] = {0x00, 0x02, 0x02, 0x73, 0x20, 0x23};
            static const int air[] = {0x07, 0x09, 0x0B, 0x0B, 0x06, 0x0E, 0x10};
            /* Flips run on: the high jump carries on over several ticks, low over the ground late on. */
            const int was = (int)rd32(HERO(OMNI_HERO_PREV_STATE));
            const int carry_flip = (int)rd32(HERO(OMNI_HERO_STATE)) == 0x0B || (was == 0x0B && chance(50));
            const int st = in_flip || (carry_flip && chance(85)) ? 0x0B
                           : pick_int(2, 3) == 2                  ? ground[rnd() % 6]
                                                                  : air[rnd() % 7];
            if (flip_started) {
                wr32(HERO(OMNI_HERO_STATE_TIMER), 0);
            }
            if (st == 0x0B) {
                wrf(HERO(OMNI_HERO_GROUND_DISTANCE), pick_float(0.0f, 1.5f));
                wr8(HERO(OMNI_HERO_GRAVITY_MODE), 0);
            }
            wr32(HERO(OMNI_HERO_STATE), (uint32_t)st);
            wr32(HERO(OMNI_HERO_CONTROL_MODE), (uint32_t)(st <= 2 || st == 0x73 ? pick_int(0, 1) : 4));
            wr32(HERO(OMNI_HERO_MOBY), HERO_MOBY);
            wr8(HERO(OMNI_HERO_VEHICLE_MODE), 0);
            wr32(disc->game_mode, 0);
            wr32(disc->follow_cam, FOLLOW_CAM);
            wr16(FOLLOW_CAM + OMNI_CAMERA_KIND, 0);
            level_loaded = 1;
            const uint32_t held = OMNI_PAD_L2 | (chance(30) ? OMNI_PAD_SQUARE : 0u) | (chance(30) ? OMNI_PAD_R2 : 0u);
            wr32(PAD(OMNI_PAD_HELD), held);
            wr32(PAD(OMNI_PAD_RAW_HELD), held);
            wrf(PAD(OMNI_PAD_ANALOG + 4 * 14), 1.0f);
            /* The stick often pulled back, for the backwards walk. */
            if (chance(40)) {
                const float s = pick_float(0.3f, 1.0f);
                wrf(HERO(OMNI_HERO_STICK), s);
                wrf(HERO(OMNI_HERO_STICK_X), pick_float(-0.2f, 0.2f));
                wrf(HERO(OMNI_HERO_STICK_Y), -s);
                wr8(HERO_MOBY + OMNI_MOBY_SEQ, OMNI_SEQ_RUN);
                wr8(HERO_MOBY + OMNI_MOBY_PREV_SEQ, OMNI_SEQ_RUN);
                wr32(HERO(OMNI_HERO_ANIM_BLEND_CURVE), 0xFFFFFFFFu);
                wr32(HERO(OMNI_HERO_ANIM_QUEUED), 0);
                wr32(HERO(OMNI_HERO_ANIM_LOOP_FRAME), 0xFFFFFFFFu);
            }
            if (chance(35)) { /* the stick pushed hard to one side: flip territory */
                const float side = chance(50) ? 1.0f : -1.0f;
                wrf(HERO(OMNI_HERO_STICK), 1.0f);
                wrf(HERO(OMNI_HERO_STICK_X), side);
                wrf(HERO(OMNI_HERO_STICK_Y), pick_float(-0.2f, 0.2f));
                wr16(HERO(OMNI_HERO_UNK308), 0);
                wr16(HERO(OMNI_HERO_AIR_FRAMES), 0);
            }
            if (chance(35)) { /* X just pressed: jumps and flips */
                const int newest = (rd32(PAD(OMNI_PAD_HIST_IDX)) & 0xFFFF) % 30;
                const uint32_t slot = PAD(OMNI_PAD_HIST_BTN + 4 * (uint32_t)((newest + 29) % 30));
                wr32(slot, rd32(slot) | OMNI_PAD_CROSS);
                wr32(PAD(OMNI_PAD_HIST_COUNT), 30);
            }
            break;
        }
        default:
            break;
    }

    /* The follow camera's own record as its update leaves it (rows forward, left, up; its place +0x30): looking
     * the way its yaw says and a little down, 6 behind him and 2 up. Without it the mod's camera finds no view of
     * the game's to start from and never shows its own. Nothing here is picked, so the scenarios' numbers stay. */
    {
        const float yaw = rdf(disc->camera_yaw), pitch = -0.2f;
        const float f[3] = {cosf(yaw) * cosf(pitch), sinf(yaw) * cosf(pitch), sinf(pitch)};
        const float l[3] = {-sinf(yaw), cosf(yaw), 0.0f};
        const float u[3] = {f[1] * l[2] - f[2] * l[1], f[2] * l[0] - f[0] * l[2], f[0] * l[1] - f[1] * l[0]};
        for (uint32_t i = 0; i < 3; ++i) {
            wrf(FOLLOW_CAM + 4 * i, f[i]);
            wrf(FOLLOW_CAM + 0x10 + 4 * i, l[i]);
            wrf(FOLLOW_CAM + 0x20 + 4 * i, u[i]);
            wrf(FOLLOW_CAM + 0x30 + 4 * i, rdf(HERO(OMNI_HERO_POS + 4 * i)) - 6.0f * f[i] + (i == 2 ? 2.0f : 0.0f));
        }
    }
}

/* ======== One tick, in the game's order ======== */

/* Where the raw report's button word goes. The mod reads it from bytes 0-1 (as OpenRAC hands the
 * report over: play-tests confirm R1 + Square and L2 + Square only fire with those buttons). The
 * older combinations put it at bytes 2-3, where the mod never sees a press; they keep that so their
 * recordings stay as they were. Combinations whose name starts "r1_" use bytes 0-1. */
static int buttons_at(void) {
    return current && strncmp(current->name, "r1_", 3) == 0 ? 0 : 2;
}

static void raw_report(void) {
    uint8_t report[18];
    memset(report, 0xFF, sizeof report);
    const uint16_t pressed = (uint16_t)pick_buttons(20);
    const int at = buttons_at();
    if (at == 0) {
        /* The controller's own order: the game's shoulder and face buttons (L2 0x1 ... Square 0x80)
         * are the report's second byte (L2 bit 8 ... R1 bit 11 ... Square bit 15). */
        report[0] = (uint8_t)~((pressed >> 8) & 0xFF);
        report[1] = (uint8_t)~(pressed & 0xFF);
    } else {
        report[at] = (uint8_t)~(pressed & 0xFF);
        report[at + 1] = (uint8_t)~(pressed >> 8);
    }
    for (int i = 4; i < 18; ++i) {
        report[i] = (uint8_t)pick_int(0, 255);
    }
    pad_fn(pad_user, 0, report, (int)sizeof report);
    out("pad_fn report %02x%02x", report[at], report[at + 1]);
}

static void report_changes(void) {
    struct {
        uint32_t lo, hi;
        uint8_t* shadow;
    } regions[] = {{GLOBALS_LO, GLOBALS_HI, shadow_globals}, {OBJECTS_LO, OBJECTS_HI, shadow_objects}};
    for (int r = 0; r < 2; ++r) {
        for (uint32_t a = regions[r].lo; a < regions[r].hi; a += 4) {
            uint32_t before;
            memcpy(&before, regions[r].shadow + (a - regions[r].lo), 4);
            const uint32_t now = rd32(a);
            if (now != before) {
                out("changed %08x %08x -> %08x", a, before, now);
            }
        }
    }
}

static void snapshot(void) {
    memcpy(shadow_globals, ram + GLOBALS_LO, GLOBALS_HI - GLOBALS_LO);
    memcpy(shadow_objects, ram + OBJECTS_LO, OBJECTS_HI - OBJECTS_LO);
}

/* A pack long jump, a short glide down to a lower floor, one tick of running there with the game's air frames still
 * counting (it never sees him land: the owner's 1.2.611 log, frame 497), and off again in a second long jump with no
 * glide. The camera's height must stay over that lower floor in the second jump (1.2.620). */
static void quick_landing_tick(void) {
    const float high = 10.0f, low = 8.0f;
    int state = 2, mode = 1, air = 0;
    float z = high, floor = high;
    if (tick_no >= 20 && tick_no < 60) {
        const float u = (float)(tick_no - 20) / 40.0f;
        state = 0xA, mode = 4, air = tick_no - 19;
        z = high + 6.0f * u * (1.0f - u);
    } else if (tick_no >= 60 && tick_no < 80) {
        state = 8, mode = 5, air = tick_no - 19;
        z = high - 2.0f * (float)(tick_no - 60) / 20.0f;
    } else if (tick_no == 80) {
        air = tick_no - 19;
        z = low;
    } else if (tick_no > 80 && tick_no < 130) {
        const float u = (float)(tick_no - 80) / 50.0f;
        state = 0xA, mode = 4, air = tick_no - 19;
        z = low + 6.0f * u * (1.0f - u);
    } else if (tick_no >= 130) {
        z = floor = low;
    }
    wr32(HERO(OMNI_HERO_STATE), (uint32_t)state);
    wr32(HERO(OMNI_HERO_CONTROL_MODE), (uint32_t)mode);
    wr32(HERO(OMNI_HERO_MOBY), HERO_MOBY);
    wr8(HERO(OMNI_HERO_VEHICLE_MODE), 0);
    wr16(HERO(OMNI_HERO_AIR_FRAMES), (uint16_t)air);
    wrf(HERO(OMNI_HERO_POS), 0.0f);
    wrf(HERO(OMNI_HERO_POS + 4), 0.0f);
    wrf(HERO(OMNI_HERO_POS + 8), z);
    wrf(HERO(OMNI_HERO_LAST_GROUND_Z), floor);
    wr32(disc->game_mode, 0);
    wr32(disc->follow_cam, FOLLOW_CAM);
    wr16(FOLLOW_CAM + OMNI_CAMERA_KIND, 0);
}

/* The game stopped with the level still on the screen (mode word 4), as a message or another mod's pause does it: only
 * the pad is read and the frame callbacks run, the hero, the camera and the level stand still. The mod's view must stay
 * as it was, with no release and no new start (1.2.723). Ticks 30-49 in a jump, 150-169 standing. */
static int game_stopped(void) {
    return strcmp(current->name, "camera_game_stopped") == 0
           && ((tick_no >= 30 && tick_no < 50) || (tick_no >= 150 && tick_no < 170));
}

/* The views the level holds the follow camera at (1.2.724), each a landing after a scene:
 *   ticks 0-59    kind 23 takes hold a tick after the follow camera is back: shown (no camera_set) till he walks out (60);
 *   ticks 90-99   the game shakes its camera by 0.25: the view shown is moved up by it;
 *   ticks 120-139 kind 17 type 5 takes hold with the mod's camera his already: not shown;
 *   ticks 140-219 a new level, then the same again: shown till he turns the camera (180), and not again (a scene, 200);
 *   ticks 230-299 a new level, then kind 23: shown till he strafes (270);
 * The level asks for a distance on ticks 100-110, for the trace's line. */
#define HELD_VIEW_CAM 0x01F38000u
#define CAMERA_DEFS 0x01F38100u
#define SWING_PARAMS 0x01F38200u
/* He stands still at the origin, 10 up; the game's camera behind him, on this level (-1: none), in play or in a scene. */
static void stand_before_camera(float pitch, float back, float up, int level, int scene) {
    const float rows[12] = {cosf(pitch), 0, sinf(pitch), 0, 0, 1, 0, 0, -sinf(pitch), 0, cosf(pitch), 0};
    wr32(HERO(OMNI_HERO_STATE), 0);
    wr32(HERO(OMNI_HERO_CONTROL_MODE), 0);
    wr32(HERO(OMNI_HERO_MOBY), level < 0 ? 0u : HERO_MOBY);
    level_loaded = level;
    for (uint32_t i = 0; i < 12; ++i) {
        wrf(FOLLOW_CAM + 4 * i, rows[i]);
    }
    wrf(FOLLOW_CAM + 0x30, -back);
    wrf(FOLLOW_CAM + 0x34, 0.0f);
    wrf(FOLLOW_CAM + 0x38, 10.0f + up);
    wrf(disc->camera_yaw, 0.0f);
    wr8(HERO(OMNI_HERO_VEHICLE_MODE), 0);
    wr16(HERO(OMNI_HERO_AIR_FRAMES), 0);
    wr8(HERO(OMNI_HERO_GRAVITY_MODE), 0);
    wrf(HERO(OMNI_HERO_POS), 0.0f);
    wrf(HERO(OMNI_HERO_POS + 4), 0.0f);
    wrf(HERO(OMNI_HERO_POS + 8), 10.0f);
    wrf(HERO(OMNI_HERO_LAST_GROUND_Z), 10.0f);
    wrf(PAD(OMNI_PAD_ANALOG), 0.0f);
    wrf(PAD(OMNI_PAD_ANALOG + 4), 0.0f);
    wr32(disc->game_mode, scene ? 1u : 0u);
    wr32(disc->follow_cam, FOLLOW_CAM);
    wr16(FOLLOW_CAM + OMNI_CAMERA_KIND, 0);
    wr32(CAM_VARS + OMNI_CAMERA_TURN_FLAGS, 0);
    wrf(CAM_VARS + OMNI_CAMERA_DISTANCE_DEFAULT, 4.64f);
}
/* The level's volume camera that has the follow camera: its kind (0: none), a swing volume's type and turn. */
static void level_volume(int kind, int type, float turn) {
    wr32(disc->camera_defs, CAMERA_DEFS);
    wr32(CAMERA_DEFS + OMNI_CAMERA_DEF_SIZE + OMNI_CAMERA_DEF_PARAMS, SWING_PARAMS);
    wr16(SWING_PARAMS + OMNI_SWING_VOLUME_TYPE, (uint16_t)type);
    wrf(SWING_PARAMS + OMNI_SWING_VOLUME_TURN, turn);
    wr16(HELD_VIEW_CAM + OMNI_CAMERA_KIND, (uint16_t)kind);
    wr16(HELD_VIEW_CAM + OMNI_CAMERA_DEF, 1);
    wr32(CAM_VARS + OMNI_CAMERA_VOLUME, kind ? HELD_VIEW_CAM : 0u);
}
/* The controller's report, with only Strafe held or nothing (its second byte, its first bit; a pressed button reads 0). */
static void hold_strafe(int held) {
    for (int i = 0; i < pad_fn_count; ++i) {
        uint8_t report[18];
        memset(report, 0xFF, sizeof report);
        memset(report + 4, 0x80, 4);
        report[1] = held ? 0xFE : 0xFF;
        pad_fns[i](pad_users[i], 0, report, (int)sizeof report);
    }
}
static void landing_view_tick(void) {
    const int t = tick_no;
    const int loading = t < 10 || (t >= 140 && t < 150) || (t >= 230 && t < 240);
    const int scene = loading || (t >= 200 && t < 205);
    const int kind = (t >= 11 && t < 60) || t >= 240 ? 23 : (t >= 120 && t < 140) || (t >= 150 && t < 220) ? 17 : 0;
    /* The game's camera: the held view 8 behind him, low and looking up; else 6 behind and 2 up, a little down. */
    stand_before_camera(kind ? 0.2f : -0.2f, kind ? 8.0f : 6.0f, kind ? 1.0f : 2.0f, loading ? -1 : 1, scene);
    wrf(PAD(OMNI_PAD_ANALOG), t >= 180 && t < 185 ? 1.0f : 0.0f);
    level_volume(kind, 5, 0.0f);
    wr16(CAM_VARS + OMNI_CAMERA_DISTANCE_ASKED, t >= 100 && t < 111);
    wrf(CAM_VARS + OMNI_CAMERA_DISTANCE_GOAL, 7.0f);
    const uint32_t shake = disc->game_camera + OMNI_GAME_CAMERA_SHAKE;
    wrf(shake + OMNI_SHAKE_OFFSET, 0.25f);
    wr32(shake + OMNI_SHAKE_LENGTH, t >= 90 && t < 100 ? 20u : 0u);
    hold_strafe(t >= 270);
}

/* What a level asks of the follow camera (1.2.725), on Kerwan:
 *   ticks 40-159  a ledge's box: 8 back, 4 up, turning the camera to look along +y as the game does (the turn builds up);
 *   ticks 160-199 nothing: back to its own;
 *   ticks 200-259 4 back, 4 up, the stick locked: a push on 205-214 turns nothing, strafing (240-259) takes none of it;
 *   ticks 270-299 the same on a planet that isn't picked: none of it. */
static void level_hints_tick(void) {
    const int t = tick_no;
    const int ledge = t >= 40 && t < 160, cave = t >= 200, loading = t < 10 || (t >= 260 && t < 270);
    const float pi = 3.14159265f;
    stand_before_camera(-0.2f, 6.0f, 2.0f, loading ? -1 : t < 260 ? 3 : 1, loading);
    wrf(PAD(OMNI_PAD_ANALOG), (t >= 205 && t < 215) ? 1.0f : 0.0f);
    level_volume(ledge || cave ? 17 : 0, ledge ? 1 : 0, ledge ? 8.0f : 0.0f);
    wr16(CAM_VARS + OMNI_CAMERA_DISTANCE_ASKED, ledge || cave);
    wrf(CAM_VARS + OMNI_CAMERA_DISTANCE_GOAL, ledge ? 8.0f : 4.0f);
    wr16(CAM_VARS + OMNI_CAMERA_HEIGHT_ASKED, ledge || cave);
    wrf(CAM_VARS + OMNI_CAMERA_HEIGHT_GOAL, 4.0f);
    wr16(CAM_VARS + OMNI_CAMERA_LOOK_ASKED, 0);
    wr32(CAM_VARS + OMNI_CAMERA_TURN_FLAGS, cave ? 3u : 0u);
    wrf(CAM_VARS + OMNI_CAMERA_AUTO_PITCH, 0.0f);
    for (uint32_t i = 0; i < 3; ++i) {
        wrf(CAM_VARS + OMNI_CAMERA_PIVOT + 4 * i, i == 2 ? 10.0f : 0.0f);
    }
    wrf(CAM_VARS + OMNI_CAMERA_HEIGHT, 2.0f);
    if (t < 10) { /* behind him (the mod turns it with its own camera, keeping its length) */
        wrf(CAM_VARS + OMNI_CAMERA_ORBIT, -4.64f);
        wrf(CAM_VARS + OMNI_CAMERA_ORBIT + 4, 0.0f);
        wrf(CAM_VARS + OMNI_CAMERA_ORBIT + 8, 0.0f);
    }
    /* The game's own turn (set_follow_camera_angle_blend_from_direction), from the way its camera was left last tick. */
    const float way = atan2f(-rdf(CAM_VARS + OMNI_CAMERA_ORBIT + 4), -rdf(CAM_VARS + OMNI_CAMERA_ORBIT));
    const float left = remainderf(pi / 2 - way, 2 * pi);
    const float share = fminf(1.0f, fabsf(left) / (pi / 2));
    wrf(CAM_VARS + OMNI_CAMERA_AUTO_YAW, ledge ? copysignf(share * (2 - share), left) : 0.0f);
    wrf(CAM_VARS + OMNI_CAMERA_AUTO_SPEED, 8.0f * pi / 180 * fminf(1.0f, (float)(t - 39) / 200));
    hold_strafe(t >= 240 && t < 260);
}

/* The four small things vanilla's camera does (1.2.726). He stands at the origin, 10 up; the game's camera's record is as the
 * mod left it, but where the game starts it afresh:
 *   ticks 40-119  a ceiling 1.8 over the floor: the point looked from goes to half way between them (10.9, from 11.5);
 *   ticks 150-179 what he stands on turns him by 0.02 a tick: the camera with him, but not while it is pushed (165-169);
 *   tick 200      a teleporter: he stands elsewhere, facing +y, the game's camera behind him in a cut: so is the mod's;
 *   tick 210      he is moved back, the game's camera left alone: the mod's too;
 *   ticks 230-269 the fatal fall, half a unit a tick: the camera stops and watches him;
 *   tick 270      the respawn, as the teleporter. */
static float kept_record[20]; /* the game's camera's record when the last tick ended */
static uint32_t kept_camera;  /* ...and which camera it ran (handovers_tick) */
/* His state there, given again after his update (the sim's changes it at random). */
static void small_things_state(void) {
    const int falls = tick_no >= 230 && tick_no < 270;
    wr32(HERO(OMNI_HERO_STATE), falls ? G1_STATE_FATAL_FALL : G1_STATE_IDLE);
    wr32(HERO(OMNI_HERO_CONTROL_MODE), falls ? G1_MODE_FALL : G1_MODE_IDLE);
}
static void small_things_tick(void) {
    const int t = tick_no, loading = t < 10, warped = t == 200 || t == 270, away = t >= 200 && t < 210;
    stand_before_camera(-0.2f, 6.0f, 2.0f, loading ? -1 : 1, loading);
    level_volume(0, 0, 0.0f);
    flat_floor = t >= 230 && t < 270 ? -1000.0f : away ? 40.0f : 10.0f;
    flat_ceiling = t >= 40 && t < 120 ? 11.8f : 1000.0f;
    wrf(HERO(OMNI_HERO_POS), away ? 50.0f : 0.0f);
    if (away) {
        wrf(HERO(OMNI_HERO_POS + 8), 40.0f);
    }
    if (t >= 230 && t < 270) {
        small_things_state();
        wr16(HERO(OMNI_HERO_AIR_FRAMES), (uint16_t)(t - 229));
        wrf(HERO(OMNI_HERO_POS + 8), 10.0f - 0.5f * (float)(t - 229));
    }
    if (t > 11) {
        for (uint32_t i = 0; i < 20; ++i) {
            wrf(FOLLOW_CAM + 4 * i, kept_record[i]);
        }
    }
    if (warped) { /* behind him, facing +y */
        const float rows[12] = {0, 1, 0, 0, -1, 0, 0, 0, 0, 0, 1, 0};
        for (uint32_t i = 0; i < 12; ++i) {
            wrf(FOLLOW_CAM + 4 * i, rows[i]);
        }
        wr16(HERO(OMNI_HERO_AIR_FRAMES), 1);
    }
    wr16(FOLLOW_CAM + OMNI_CAMERA_HARD_CUT, 1);
    wrf(CAM_VARS + OMNI_CAMERA_CARRY_YAW, t >= 150 && t < 180 ? 0.02f : 0.0f);
    wrf(PAD(OMNI_PAD_ANALOG), t >= 165 && t < 170 ? 1.0f : 0.0f);
    wr16(CAM_VARS + OMNI_CAMERA_DISTANCE_ASKED, 0);
    wr16(CAM_VARS + OMNI_CAMERA_HEIGHT_ASKED, 0);
    wr16(CAM_VARS + OMNI_CAMERA_LOOK_ASKED, 0);
    hold_strafe(0);
}

/* Every handover (1.2.727), with a small copy of the game's own camera system under it: its follow camera, one other camera,
 * its cut, blend and hand-off between them (SwitchCamera, Camera_CaptureTransform), and the picture it makes, which the mod's
 * view is held over. Each tick writes the picture shown, for a script to measure its steps.
 * The mod's camera on all the time (1):
 *   tick 10       the level starts, the game's camera reset behind him: a cut;
 *   ticks 50-89   first person, by a blend; back by a blend; 100-129 again, before the glide back has ended;
 *   ticks 180-184 a scene elsewhere; then he is at another place, the camera reset: a cut;
 *   ticks 210-239 a grind rail, its camera going with him; a hand-off at its end, him going on as fast to tick 279;
 *   ticks 280-299 Strafe, over his shoulder; from 296 first person, by a blend.
 * Only while Strafe is held (2), him running from tick 20 to 159:
 *   ticks 40-79   Strafe; 88-119 again, before the view has eased back, the camera turned meanwhile;
 *   ticks 160-179 first person; 190-204 Strafe, while the game still eases back from it;
 *   ticks 240-299 Strafe, on metal (252-291) where the game's camera leans over and the mod's lets go.
 * Over walls of it (4): walls_tick.
 * On the Magneboots' metal (3), the mod's camera on all the time: on it in ticks 40-199, the game's camera leaning over with
 *   it; 90-99 a crouch, 100-129 the wrench throw; 150-159 a gun fired standing. Nothing there may change the camera. */
/* camera_on_walls' ticks: he begins to run, comes to the metal, hops, throws (15 ticks each), falls off, lands. */
enum { WALLS_RUN = 12, WALLS_METAL = 62, WALLS_HOP = 102, WALLS_THROW = 192, WALLS_OFF = 212, WALLS_DOWN = 262 };
static int walls_throws(void) { return tick_no >= WALLS_THROW && tick_no < WALLS_THROW + 15; }
static int walls_looks(void) { return tick_no >= 132 && tick_no < 142; } /* first person, on the wall */
static int walls_falls(void) { return tick_no >= WALLS_OFF && tick_no < WALLS_DOWN; }
static int on_metal(void) {
    return handovers() == 4 ? tick_no >= WALLS_METAL && tick_no < WALLS_OFF
           : handovers() == 3 ? tick_no >= 40 && tick_no < 200 : handovers() == 2 && tick_no >= 252 && tick_no < 292;
}
static int metal_state(void) {
    const int t = tick_no;
    if (handovers() == 4) {
        return walls_falls() ? 6 : walls_throws() ? 0x15 : t >= WALLS_HOP && t < WALLS_HOP + 15 ? 0x71 : on_metal() ? 0x3F : t >= WALLS_RUN ? 2 : 0;
    }
    if (handovers() != 3 || !on_metal()) {
        return 0;
    }
    return t >= 90 && t < 100 ? 4 : t >= 100 && t < 130 ? 0x15 : t >= 150 && t < 160 ? 0x20 : t < 180 ? 0x3F : 0;
}
#define OTHER_CAM 0x01F39000u
enum { SWITCH_CUT, SWITCH_BLEND, SWITCH_HANDOFF };
static float him[3], him_was[3], him_before[3]; /* where he is, at the follow camera's last step, the tick before */
static struct {
    float from[6], now[6], t; /* an eye and a way each */
} easing;

static void view_rows(uint32_t at, uint32_t eye_at, const float eye[3], float yaw, float pitch, float roll) {
    const float f[3] = {cosf(yaw) * cosf(pitch), sinf(yaw) * cosf(pitch), sinf(pitch)};
    const float l[3] = {-sinf(yaw), cosf(yaw), 0.0f};
    const float u[3] = {-sinf(pitch) * cosf(yaw), -sinf(pitch) * sinf(yaw), cosf(pitch)};
    for (uint32_t i = 0; i < 3; ++i) {
        wrf(at + 4 * i, f[i]);
        wrf(at + 0x10 + 4 * i, l[i] * cosf(roll) + u[i] * sinf(roll));
        wrf(at + 0x20 + 4 * i, u[i] * cosf(roll) - l[i] * sinf(roll));
        wrf(eye_at + 4 * i, eye[i]);
    }
}
static void switch_camera(uint32_t to, int how) {
    const uint32_t from = rd32(disc->follow_cam), phase = disc->game_camera + OMNI_GAME_CAMERA_BLEND;
    if (how == SWITCH_BLEND) {
        wr16(phase, rd16(phase) == 0 ? 1 : 2);
    } else if (how == SWITCH_HANDOFF) {
        for (uint32_t i = 0; i < 16; ++i) {
            wr32(to + 4 * i, rd32(from + 4 * i));
        }
    }
    memcpy(him_was, him_before, sizeof him); /* (the follow camera goes on from where it is given the picture) */
    wr16(from + OMNI_CAMERA_HARD_CUT, 0);
    wr16(to + OMNI_CAMERA_HARD_CUT, how == SWITCH_CUT);
    if (rd16(phase) == 1) { /* nothing was easing: from the last camera's own record; else from where the easing got to */
        for (uint32_t i = 0; i < 3; ++i) {
            easing.now[i] = rdf(from + 0x30 + 4 * i);
            easing.now[3 + i] = rdf(from + 4 * i);
        }
    }
    if (rd16(phase) == 1 || rd16(phase) == 2) {
        memcpy(easing.from, easing.now, sizeof easing.from);
        easing.t = 0.0f;
        wr16(phase, 3);
    }
    wr32(disc->follow_cam, to);
}
/* The follow camera, inside the hook: it goes with him, turns by the stick unless told to leave it, and leans on metal. */
static void follow_camera_step(void) {
    const float yaw0 = atan2f(rdf(FOLLOW_CAM + 4), rdf(FOLLOW_CAM)), pitch = asinf(fmaxf(-1, fminf(1, rdf(FOLLOW_CAM + 8))));
    const float turn = rd32(CAM_VARS + OMNI_CAMERA_TURN_FLAGS) & 1 ? 0.0f : 0.05f * rdf(PAD(OMNI_PAD_ANALOG));
    const float x = rdf(FOLLOW_CAM + 0x30) - him_was[0], y = rdf(FOLLOW_CAM + 0x34) - him_was[1];
    const float eye[3] = {him[0] + x * cosf(turn) - y * sinf(turn), him[1] + x * sinf(turn) + y * cosf(turn),
                          rdf(FOLLOW_CAM + 0x38) + him[2] - him_was[2]};
    view_rows(FOLLOW_CAM, FOLLOW_CAM + 0x30, eye, yaw0 + turn, pitch,
              (handovers() == 2 && tick_no >= 252 && tick_no < 306) || (handovers() == 3 && tick_no >= 40 && tick_no < 214) ? 0.6f : 0.0f);
    memcpy(him_was, him, sizeof him);
}
static int walls_mode(void) { return walls_falls() ? G1_MODE_FALL : walls_throws() ? G1_MODE_CROUCH : tick_no >= WALLS_RUN ? G1_MODE_RUN : 0; }
/* camera_on_walls: in a room (floor 10, ceiling 30, a wall at x = 13, round corners of 3 between them) he runs along the
 * floor, up the wall and back over the ceiling, 0.2 a tick, held by the metal from the first corner on; a hop on the wall, a
 * look in first person (ten ticks), a wrench throw standing on the ceiling; then he falls off it to the floor. */
static float walls_up[3];
static void walls_tick(void) {
    const int t = tick_no;
    const float quarter = 3.0f * 1.5707963f;
    float way = 0.2f * (float)(t < WALLS_RUN ? 0 : t < WALLS_THROW ? t - WALLS_RUN : t < WALLS_THROW + 15 ? WALLS_THROW - WALLS_RUN
                              : t < WALLS_OFF ? t - 15 - WALLS_RUN : WALLS_OFF - 15 - WALLS_RUN), at[3] = {0.0f, 0.0f, 10.0f};
    float up[3] = {0.0f, 0.0f, 1.0f};
    if (way < 10.0f) {
        at[0] = way;
    } else if ((way -= 10.0f) < quarter) {
        up[0] = -sinf(way / 3.0f), up[2] = cosf(way / 3.0f);
        at[0] = 10.0f - 3.0f * up[0], at[2] = 13.0f - 3.0f * up[2];
    } else if ((way -= quarter) < 14.0f) {
        up[0] = -1.0f, up[2] = 0.0f;
        at[0] = 13.0f, at[2] = 13.0f + way;
    } else if ((way -= 14.0f) < quarter) {
        up[0] = -cosf(way / 3.0f), up[2] = -sinf(way / 3.0f);
        at[0] = 10.0f - 3.0f * up[0], at[2] = 27.0f - 3.0f * up[2];
    } else {
        up[0] = 0.0f, up[2] = -1.0f;
        at[0] = 10.0f - (way - quarter), at[2] = 30.0f;
    }
    const float hop = t >= WALLS_HOP && t < WALLS_HOP + 15 ? 1.2f * sinf((float)(t - WALLS_HOP) / 15.0f * 3.1415927f) : 0.0f;
    if (t >= WALLS_OFF) {
        const float fell = 0.008f * (float)((t - WALLS_OFF + 1) * (t - WALLS_OFF + 1));
        at[2] = walls_falls() ? 30.0f - fell : 10.0f;
        up[0] = 0.0f, up[2] = 1.0f;
    }
    for (int i = 0; i < 3; ++i) {
        at[i] += up[i] * hop;
        wrf(HERO(OMNI_HERO_VELOCITY + 4 * (uint32_t)i), t > 0 ? at[i] - him[i] : 0.0f);
        wrf(HERO(OMNI_HERO_GRAVITY_DIR + 4 * (uint32_t)i), -up[i]);
        him[i] = at[i];
        walls_up[i] = up[i];
    }
    flat_floor = 9.99f, flat_ceiling = 30.01f, flat_wall = 13.01f;
    wr16(HERO(OMNI_HERO_AIR_FRAMES), hop > 0.0f ? (uint16_t)(t - WALLS_HOP + 1) : walls_falls() ? (uint16_t)(t - WALLS_OFF + 1) : 0);
    wrf(PAD(OMNI_PAD_MOVE_STICK), 0.0f);
    wrf(PAD(OMNI_PAD_MOVE_STICK + 4), t >= WALLS_RUN && !walls_throws() && t < WALLS_OFF ? -1.0f : 0.0f);
}
/* The camera reset behind him, facing `yaw`. */
static void reset_camera(float yaw) {
    const float eye[3] = {him[0] - 4.64f * cosf(yaw), him[1] - 4.64f * sinf(yaw), him[2] + 2.0f};
    view_rows(FOLLOW_CAM, FOLLOW_CAM + 0x30, eye, yaw, -0.107f, 0.0f);
    wr32(disc->follow_cam, FOLLOW_CAM);
    wr16(FOLLOW_CAM + OMNI_CAMERA_HARD_CUT, 1);
    wr16(disc->game_camera + OMNI_GAME_CAMERA_BLEND, 0);
    memcpy(him_was, him, sizeof him);
}
static float handover_yaw(uint32_t cam) { return atan2f(rdf(cam + 4), rdf(cam)); }

/* Before the tick: he, the level, the pad. */
static void handovers_tick(void) {
    const int t = tick_no, one = handovers() == 1, metal = handovers() >= 3, loading = t < 10, scene = loading || (one && t >= 180 && t < 185);
    if (t == 0) {
        memset(&easing, 0, sizeof easing);
        memset(&picture, 0, sizeof picture);
        picture.eye[0] = 500.0f, picture.forward[0] = picture.left[1] = picture.up[2] = 1.0f;
        him[0] = him[1] = 0.0f, him[2] = 10.0f;
        mods_holds = 0;
    }
    flat_floor = -1000.0f, flat_ceiling = 1000.0f;
    memcpy(him_before, him, sizeof him);
    if (one) {
        if (t == 185) {
            him[0] = 60.0f, him[1] = 40.0f;
            memcpy(him_before, him, sizeof him);
        }
        him[1] += t >= 210 && t < 280 ? 0.3f : 0.0f;
    } else if (handovers() == 4) {
        /* (below) */
    } else {
        him[0] += t >= 20 && t < 160 ? 0.15f : 0.0f;
    }
    wr32(HERO(OMNI_HERO_STATE), (uint32_t)metal_state());
    wr32(HERO(OMNI_HERO_CONTROL_MODE), handovers() == 4 ? (uint32_t)walls_mode() : 0);
    wr32(HERO(OMNI_HERO_MOBY), loading ? 0u : HERO_MOBY);
    level_loaded = loading ? -1 : 1;
    wr8(HERO(OMNI_HERO_VEHICLE_MODE), 0);
    wr16(HERO(OMNI_HERO_AIR_FRAMES), 0);
    wr8(HERO(OMNI_HERO_GRAVITY_MODE), on_metal() ? (handovers() == 2 ? 2 : 1) : 0);
    wrf(HERO(OMNI_HERO_GRAVITY_DIR), 0.0f), wrf(HERO(OMNI_HERO_GRAVITY_DIR + 4), 0.0f), wrf(HERO(OMNI_HERO_GRAVITY_DIR + 8), -1.0f);
    if (handovers() == 3 && on_metal()) { /* (its metal leans as its game camera does) */
        wrf(HERO(OMNI_HERO_GRAVITY_DIR + 4), sinf(0.6f)), wrf(HERO(OMNI_HERO_GRAVITY_DIR + 8), -cosf(0.6f));
    }
    if (handovers() == 4) {
        walls_tick();
    }
    for (uint32_t i = 0; i < 3; ++i) {
        wrf(HERO(OMNI_HERO_POS + 4 * i), him[i]);
    }
    wrf(HERO(OMNI_HERO_LAST_GROUND_Z), him[2]);
    wrf(PAD(OMNI_PAD_ANALOG), !one && handovers() != 4 && t >= 80 && t < 88 ? 1.0f : 0.0f);
    wrf(PAD(OMNI_PAD_ANALOG + 4), 0.0f);
    wr32(disc->game_mode, scene ? 1u : 0u);
    wr16(FOLLOW_CAM + OMNI_CAMERA_KIND, 0);
    wr32(CAM_VARS + OMNI_CAMERA_TURN_FLAGS, 0);
    wrf(CAM_VARS + OMNI_CAMERA_DISTANCE_DEFAULT, 4.64f);
    wrf(CAM_VARS + OMNI_CAMERA_CARRY_YAW, 0.0f);
    level_volume(0, 0, 0.0f);
    wr16(CAM_VARS + OMNI_CAMERA_DISTANCE_ASKED, 0);
    wr16(CAM_VARS + OMNI_CAMERA_HEIGHT_ASKED, 0);
    wr16(CAM_VARS + OMNI_CAMERA_LOOK_ASKED, 0);
    wr32(disc->game_camera + OMNI_GAME_CAMERA_SHAKE + OMNI_SHAKE_LENGTH, 0);
    wr32(disc->game_camera + OMNI_GAME_CAMERA_SHAKE + OMNI_SHAKE_SIZE + OMNI_SHAKE_LENGTH, 0);
    /* (what the random tick laid over the cameras, back) */
    if (t > 0) {
        for (uint32_t i = 0; i < 16; ++i) {
            wrf(FOLLOW_CAM + 4 * i, kept_record[i]);
        }
        wr32(disc->follow_cam, kept_camera);
    } else {
        wr32(disc->follow_cam, FOLLOW_CAM);
    }
    if (t <= 10) {
        reset_camera(0.0f);
    } else if (one && t == 185) {
        reset_camera(1.5707963f);
    }
    hold_strafe(one ? t >= 280 : !metal && ((t >= 40 && t < 80) || (t >= 88 && t < 120) || (t >= 190 && t < 205) || t >= 240));
}
/* The game's whole camera update (Camera_UpdateFrame): a switch, the camera's own update, the easing, the picture. */
static void handovers_camera(void) {
    const int t = tick_no, one = handovers() == 1;
    const uint32_t g = disc->game_camera, phase = g + OMNI_GAME_CAMERA_BLEND;
    const int first_person = one ? (t >= 50 && t < 90) || (t >= 100 && t < 130) || t >= 296 : handovers() == 4 ? walls_looks() : handovers() == 2 && t >= 160 && t < 180;
    const int rail = one && t >= 210 && t < 240;
    if (rd32(disc->game_mode) != 0) {
        return;
    }
    const uint32_t now = rd32(disc->follow_cam);
    if (first_person && now == FOLLOW_CAM) {
        const float eye[3] = {him[0], him[1], him[2] + 1.3f};
        if (handovers() == 4) { /* (his up is -x there, and he looks up the wall) */
            const float off[3] = {him[0] - 1.3f, him[1], him[2]};
            view_rows(OTHER_CAM, OTHER_CAM + 0x30, off, 0.0f, 1.5707963f, 0.0f);
        } else {
            view_rows(OTHER_CAM, OTHER_CAM + 0x30, eye, handover_yaw(FOLLOW_CAM), 0.0f, 0.0f);
        }
        wr16(OTHER_CAM + OMNI_CAMERA_KIND, 4);
        switch_camera(OTHER_CAM, SWITCH_BLEND);
    } else if (rail && now == FOLLOW_CAM) {
        wr16(OTHER_CAM + OMNI_CAMERA_KIND, 3);
        switch_camera(OTHER_CAM, SWITCH_HANDOFF);
    } else if (!first_person && !rail && now == OTHER_CAM) {
        switch_camera(FOLLOW_CAM, t == 240 && one ? SWITCH_HANDOFF : SWITCH_BLEND);
    }
    if (rd32(disc->follow_cam) == FOLLOW_CAM) {
        ((void (*)(uint32_t))TOP(H_CAMERA))(FOLLOW_CAM);
    } else if (rail) {
        wrf(OTHER_CAM + 0x34, rdf(OTHER_CAM + 0x34) + 0.3f);
    }
    const uint32_t cam = rd32(disc->follow_cam);
    if (rd16(phase) == 3) {
        easing.t += 0.018f;
        const float w = easing.t >= 1.0f ? 1.0f : easing.t * easing.t * (3.0f - 2.0f * easing.t);
        float len = 0.0f;
        for (uint32_t i = 0; i < 3; ++i) {
            easing.now[i] = easing.from[i] + (rdf(cam + 0x30 + 4 * i) - easing.from[i]) * w;
            easing.now[3 + i] = easing.from[3 + i] + (rdf(cam + 4 * i) - easing.from[3 + i]) * w;
            len += easing.now[3 + i] * easing.now[3 + i];
        }
        view_rows(g + OMNI_GAME_CAMERA_ROWS, g + OMNI_GAME_CAMERA_EYE, easing.now, atan2f(easing.now[4], easing.now[3]),
                  asinf(easing.now[5] / sqrtf(len)), 0.0f);
        if (w >= 1.0f) {
            wr16(phase, 0);
        }
    } else {
        for (uint32_t i = 0; i < 12; ++i) {
            wrf(g + OMNI_GAME_CAMERA_ROWS + 4 * i, rdf(cam + 4 * i));
        }
        for (uint32_t i = 0; i < 3; ++i) {
            wrf(g + OMNI_GAME_CAMERA_EYE + 4 * i, rdf(cam + 0x30 + 4 * i));
        }
    }
}
/* The tick done: the picture drawn. */
static void handovers_picture(void) {
    const uint32_t g = disc->game_camera;
    if (mods_holds) {
        picture = mods_set;
    } else {
        for (uint32_t i = 0; i < 3; ++i) {
            picture.eye[i] = rd32(disc->game_mode) ? 500.0f : rdf(g + OMNI_GAME_CAMERA_EYE + 4 * i);
            picture.forward[i] = rdf(g + OMNI_GAME_CAMERA_ROWS + 4 * i);
            picture.left[i] = rdf(g + OMNI_GAME_CAMERA_ROWS + 0x10 + 4 * i);
            picture.up[i] = rdf(g + OMNI_GAME_CAMERA_ROWS + 0x20 + 4 * i);
        }
    }
    out("picture %s eye %.4f %.4f %.4f way %.5f %.5f %.5f left %.5f %.5f %.5f him %.3f %.3f %.3f", mods_holds ? "mods" : "game",
        picture.eye[0], picture.eye[1], picture.eye[2], picture.forward[0], picture.forward[1], picture.forward[2],
        picture.left[0], picture.left[1], picture.left[2], him[0], him[1], him[2]);
}

static void play_tick(void) {
    if (game_stopped()) {
        out("(stopped)");
        wr32(disc->game_mode, 4);
        ((void (*)(uint32_t, uint32_t, int32_t))TOP(H_PAD))(disc->pad, 0x00100000u, 18);
        for (int i = 0; i < frame_fn_count; ++i) {
            frame_fns[i](frame_users[i]);
        }
        return;
    }
    lay_out_tick();
    if (strcmp(current->name, "camera_game_stopped") == 0) {
        quick_landing_tick();
    }
    if (strcmp(current->name, "camera_quick_landing") == 0) {
        quick_landing_tick();
    }
    int landing = strcmp(current->name, "camera_landing_view") == 0;
    if (landing) {
        landing_view_tick();
    }
    if (strcmp(current->name, "camera_level_hints") == 0) {
        level_hints_tick();
        landing = 1; /* (its own pad reports) */
    }
    if (strcmp(current->name, "camera_small_things") == 0) {
        small_things_tick();
        landing = 1;
    }
    if (handovers()) {
        handovers_tick();
        landing = 1;
    }
    if (strcmp(current->name, "ghost_wrench") == 0) {
        wr32(HERO(OMNI_HERO_ITEM_ID), 8);
        wr32(HERO(OMNI_HERO_ITEM_MOBY), ITEM_MOBY);
        wr32(ITEM_MOBY + 0x78, WRENCH_DATA);
    }
    if (strcmp(current->name, "debug_views") == 0) {
        /* The aim laser's shot line needs a crosshair gun in hand: Blaster, Devastator, R.Y.N.O. */
        static const uint16_t guns[] = {0xA8, 0x9D, 0x1C6, 0x99};
        wr16(ITEM_MOBY + 0xA6, guns[tick_no % 4]);
    }
    snapshot();

    if (pad_fn && !landing && chance(60)) {
        raw_report();
    }
    /* The pad: sometimes another pad's report, which the mod must leave alone. */
    ((void (*)(uint32_t, uint32_t, int32_t))TOP(H_PAD))(chance(10) ? disc->pad + 0x400 : disc->pad, 0x00100000u, 18);
    if (strcmp(current->name, "ghost_wrench") == 0) {
        fake_wrench_update(); /* objects update before the hero, at the start of the level's tick */
    }
    ((void (*)(void))TOP(H_ADVANCE))();
    ((void (*)(void))TOP(H_HERO_UPDATE))();
    if (strcmp(current->name, "camera_small_things") == 0) {
        small_things_state();
    }
    if (handovers()) {
        wr32(HERO(OMNI_HERO_STATE), (uint32_t)metal_state()); /* (the sim's hero update changes them at random) */
        wr32(HERO(OMNI_HERO_CONTROL_MODE), handovers() == 4 ? (uint32_t)walls_mode() : 0);
        handovers_camera();
    } else {
        ((void (*)(uint32_t))TOP(H_CAMERA))(FOLLOW_CAM);
    }
    ((void (*)(void))TOP(H_LEVEL))();
    if (handovers()) {
        handovers_picture();
    }
    if (chance(15)) {
        out("blaster -> %08x", ((uint32_t(*)(int32_t, uint32_t, uint32_t, uint32_t))TOP(H_BLASTER))(1, 2, 3, 4));
        out("ryno -> %08x", ((uint32_t(*)(uint32_t, uint32_t, uint32_t, float, float, float))TOP(H_RYNO))(1, 2, 3, 0.5f,
                                                                                                         1.5f, 2.5f));
        ((void (*)(uint32_t, uint32_t, uint32_t))TOP(H_GOLD_DEV))(1, 2, 3);
    }
    for (int i = 0; i < frame_fn_count; ++i) {
        frame_fns[i](frame_users[i]);
    }
    for (uint32_t i = 0; i < 20; ++i) {
        kept_record[i] = rdf(FOLLOW_CAM + 4 * i);
    }
    kept_camera = rd32(disc->follow_cam);
    draw_overlay();
    report_changes();
}

/* ======== Main ======== */

typedef void (*QueryCall)(openrac_mod_info*);
typedef int (*LoadCall)(const openrac_api*, openrac_mod*);

#define TICKS_PER_RUN 300

static void run_combo(LoadCall load, const omni_disc* d, const combo* c, uint64_t seed) {
    disc = d;
    current = c;
    rng_state = seed;
    tick_no = -1;
    printf("==== %s on %s\n", c->name, d->version);

    memset(ram, 0, RAM_SIZE);
    define_points();
    pad_fn = NULL;
    pad_user = NULL;
    pad_fn_count = 0;
    frame_fn_count = 0;
    overlay_fn = NULL;
    moby_gate = NULL;
    level_loaded = 0;
    flip_left = 0;
    lay_out_world();

    static openrac_api api;
    memset(&api, 0, sizeof api);
    api.size = sizeof api;
    api.api_major = OPENRAC_MOD_API_MAJOR;
    api.api_minor = OPENRAC_MOD_API_MINOR;
    api.game = "rac1";
    api.version = d->version;
    api.openrac_version = "sim";
    api.platform = "sim";
    api.memory = ram;
    api.log = host_log;
    api.fail = host_fail;
    api.setting_bool = host_bool;
    api.setting_int = host_int;
    api.setting_float = host_float;
    api.setting_string = host_string;
    api.hook = host_hook;
    api.function = host_function;
    api.relocate_data = same_address;
    api.relocate_level_data = same_level_address;
    api.loaded_level = host_loaded_level;
    api.on_pad = host_on_pad;
    api.on_frame = host_on_frame;
    api.collision_line = host_collision_line;
    api.camera_view = host_camera_view;
    api.camera_set = host_camera_set;
    api.play_status = host_play_status;
    api.moby_slot_of = host_moby_slot_of;
    api.on_overlay = host_on_overlay;
    api.stack_push = host_stack_push;
    api.stack_pop = host_stack_pop;
    api.on_moby_update = host_on_moby_update;
    api.input = host_input;
    api.moby_list = host_moby_list;
    api.moby_drive = host_moby_drive;
    api.on_moby_hit = host_on_moby_hit;
    api.moby_hit = host_moby_hit;
    api.moby_hide = host_moby_hide;
    api.data_dir = host_data_dir;
    api.hero_set_joints = host_hero_set_joints;
    api.on_mods_loaded = host_on_mods_loaded;
    api.service_find = host_service_find;
    api.service_provide = host_service_provide;
    api.on_overlay_phases = host_on_overlay_phases;
    api.button_label = host_button_label;
    api.game_data_dir = host_game_data_dir;
    api.moby_joint_position = host_moby_joint_position;
    api.overlay_image_create = host_overlay_image_create;

    fail_reason[0] = 0;
    if (load(&api, (openrac_mod*)&api) != 0) {
        printf("load refused: %s\n", fail_reason);
        return;
    }
    for (tick_no = 0; tick_no < TICKS_PER_RUN; ++tick_no) {
        play_tick();
    }
}

int main(int argc, char** argv) {
    if (argc != 2 && argc != 3) {
        fprintf(stderr, "usage: omni_hook_sim <library> [one scenario's name]\n");
        return 2;
    }
    report_crashes();
    void* lib = open_library(argv[1]);
    if (!lib) {
        fprintf(stderr, "cannot open %s\n", argv[1]);
        return 2;
    }
    QueryCall query = (QueryCall)find_symbol(lib, "openrac_mod_query");
    LoadCall load = (LoadCall)find_symbol(lib, "openrac_mod_load");
    if (!query || !load) {
        fprintf(stderr, "not an OpenRAC mod\n");
        return 2;
    }

    /* Only the launcher's settings count here: no test overrides. */
    clear_env("OPENRAC_UYA_MOVEMENT_TEST_STRAFE");
    clear_env("OPENRAC_UYA_MOVEMENT_TEST_CAMERA");
    clear_env("OPENRAC_UYA_MOVEMENT_TEST_SWITCHES");
    clear_env("OPENRAC_UYA_MOVEMENT_TRACE");
    set_env("OPENRAC_UYA_MOVEMENT_NO_PAD"); /* never the real controller on the desk (triggers.h) */

    openrac_mod_info info;
    memset(&info, 0, sizeof info);
    info.size = sizeof info;
    query(&info);
    printf("mod %s api %d.%d\n", info.id, info.api_major, info.api_minor);

    ram = (uint8_t*)calloc(1, RAM_SIZE);
    shadow_globals = (uint8_t*)malloc(GLOBALS_HI - GLOBALS_LO);
    shadow_objects = (uint8_t*)malloc(OBJECTS_HI - OBJECTS_LO);
    if (!ram || !shadow_globals || !shadow_objects) {
        return 2;
    }

    uint64_t seed = 0x0C0FFEEull;
    for (size_t c = 0; c < sizeof combos / sizeof combos[0]; ++c) {
        if (argc == 3 && strcmp(argv[2], combos[c].name) != 0) {
            seed += sizeof k_omni_discs / sizeof k_omni_discs[0]; /* (each scenario's numbers as in a full run) */
            continue;
        }
        for (size_t d = 0; d < sizeof k_omni_discs / sizeof k_omni_discs[0]; ++d) {
            run_combo(load, &k_omni_discs[d], &combos[c], seed++);
        }
    }

    /* An unknown disc is refused. */
    {
        static const omni_disc unknown = {"jp"};
        rng_state = 1;
        current = &combos[0];
        disc = &unknown;
        memset(ram, 0, RAM_SIZE);
        define_points();
        openrac_api api;
        memset(&api, 0, sizeof api);
        api.size = sizeof api;
        api.api_major = OPENRAC_MOD_API_MAJOR;
        api.api_minor = OPENRAC_MOD_API_MINOR;
        api.game = "rac1";
        api.version = "jp";
        api.memory = ram;
        api.log = host_log;
        api.fail = host_fail;
        api.setting_bool = host_bool;
        api.setting_int = host_int;
        api.setting_float = host_float;
        api.setting_string = host_string;
        api.hook = host_hook;
        api.function = host_function;
        api.relocate_data = same_address;
        api.relocate_level_data = same_level_address;
        api.loaded_level = host_loaded_level;
        api.on_pad = host_on_pad;
        api.on_frame = host_on_frame;
        fail_reason[0] = 0;
        printf("==== unknown disc: load %s: %s\n", load(&api, (openrac_mod*)&api) != 0 ? "refused" : "accepted",
               fail_reason);
    }
    return 0;
}
