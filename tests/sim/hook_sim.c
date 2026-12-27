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
};
static const combo* current;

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
static int host_on_pad(openrac_mod* m, openrac_pad_fn fn, void* user) {
    (void)m;
    pad_fn = fn;
    pad_user = user;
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
    if (!c) {
        out("camera_set release");
    } else {
        out("camera_set eye %a %a %a fwd %a %a %a", c->eye[0], c->eye[1], c->eye[2], c->forward[0], c->forward[1],
            c->forward[2]);
    }
    return OPENRAC_HOOK_OK;
}
static int host_camera_view(openrac_camera* v) {
    memset(v, 0, sizeof *v);
    v->eye[1] = -6.0f;
    v->eye[2] = 2.5f;
    v->forward[1] = 1.0f;
    return OPENRAC_HOOK_OK;
}
static int host_collision_line(const float from[3], const float to[3], uint32_t flags, int32_t ignore,
                               openrac_line_hit* hit) {
    out("line %a %a %a -> %a %a %a flags %u ignore %d", from[0], from[1], from[2], to[0], to[1], to[2], flags, ignore);
    memset(hit, 0, sizeof *hit);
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
static void game_camera(uint32_t cam) {
    out("orig camera %08x mem %08x", cam, fingerprint());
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

static void play_tick(void) {
    lay_out_tick();
    if (strcmp(current->name, "camera_quick_landing") == 0) {
        quick_landing_tick();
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

    if (pad_fn && chance(60)) {
        raw_report();
    }
    /* The pad: sometimes another pad's report, which the mod must leave alone. */
    ((void (*)(uint32_t, uint32_t, int32_t))TOP(H_PAD))(chance(10) ? disc->pad + 0x400 : disc->pad, 0x00100000u, 18);
    if (strcmp(current->name, "ghost_wrench") == 0) {
        fake_wrench_update(); /* objects update before the hero, at the start of the level's tick */
    }
    ((void (*)(void))TOP(H_ADVANCE))();
    ((void (*)(void))TOP(H_HERO_UPDATE))();
    ((void (*)(uint32_t))TOP(H_CAMERA))(FOLLOW_CAM);
    ((void (*)(void))TOP(H_LEVEL))();
    if (chance(15)) {
        out("blaster -> %08x", ((uint32_t(*)(int32_t, uint32_t, uint32_t, uint32_t))TOP(H_BLASTER))(1, 2, 3, 4));
        out("ryno -> %08x", ((uint32_t(*)(uint32_t, uint32_t, uint32_t, float, float, float))TOP(H_RYNO))(1, 2, 3, 0.5f,
                                                                                                         1.5f, 2.5f));
        ((void (*)(uint32_t, uint32_t, uint32_t))TOP(H_GOLD_DEV))(1, 2, 3);
    }
    for (int i = 0; i < frame_fn_count; ++i) {
        frame_fns[i](frame_users[i]);
    }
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
