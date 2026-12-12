// SPDX-License-Identifier: GPL-3.0-or-later
//
// While L2 strafes the guns aim at the crosshair's point (always), and with "Crosshairs while
// strafing" (setting lock_camera, a picture only) draw their crosshairs as in their first-person view, and the wrench shows its reticle (lock_cam.h).
#include "rac1/lock_cam.h"

#include <cmath>
#include <cstdio>
#include <string>

namespace omni_controls::rac1::lock_cam {

namespace {

openrac::Mod* s_mod = nullptr;
bool s_trace = false;
openrac::gaddr s_hero = 0;
openrac::gaddr s_queue = 0;
bool s_on = false;
bool s_draw = true;  // the crosshair is drawn (setting lock_camera); the aiming is the same either way

void say(const char* text) {
    if (s_trace) {
        s_mod->info(text);
    }
}

}  // namespace

namespace {
// The Devastator's lock-on while strafing (devastator_lock): the level's live moby list
// (active_mobies, level data) and the ammo counts (weapon_ammo_counts), by disc.
openrac::gaddr s_active_mobies = 0;
openrac::gaddr s_ammo = 0;
}  // namespace

// The game's moby_point_position: where a point of a model is in the world, as the weapons ask for
// their muzzle (point 0) when they fire. Found at load; null on a port without it.
using MobyPointCall = void (*)(std::uint32_t moby, std::int32_t point, std::uint32_t out);
MobyPointCall s_moby_point = nullptr;

void load(openrac::Mod& mod, bool trace, openrac::gaddr hero, const char* moby_point_fn) {
    s_mod = &mod;
    s_moby_point = moby_point_fn ? mod.function<MobyPointCall>(moby_point_fn) : nullptr;
    const bool pal = mod.version() == "pal";
    s_active_mobies = pal ? 0x001ABD80u : 0x001ABA00u;
    s_ammo = pal ? 0x0013D530u : 0x0013D428u;
    s_trace = trace;
    s_hero = hero;
    s_on = false;
}

void set_reticle_queue(openrac::gaddr reticle_queue) {
    s_queue = reticle_queue;
}

namespace {
openrac_camera s_view{};
bool s_view_on = false;
std::string s_note;  // this tick's aim, for the trace's tick line
}  // namespace

const std::string& note() {
    return s_note;
}

void set_view(const openrac_camera* view) {
    s_view_on = view != nullptr;
    if (view != nullptr) {
        s_view = *view;
    }
}

bool s_probe = false;
std::uint32_t s_ticks = 0;
AimRecord s_aim_rec;

void set_probe(bool on) { s_probe = on; }
std::uint32_t aim_ticks() { return s_ticks; }
const AimRecord& last_aim() { return s_aim_rec; }

void set_on(bool on_now) {
    ++s_ticks;
    if (on_now != s_on) {
        say(on_now ? "lock camera on" : "lock camera off");
    }
    s_on = on_now;
}

bool on() {
    return s_on;
}

void set_draw(bool draw) {
    s_draw = draw;
}

int s_reticles = 0;  // 0 shown, 1 hidden, 2 off (lock_cam.h)

void set_reticles(int mode) {
    s_reticles = mode;
}

// ---- Aiming ----

namespace {

constexpr std::uint32_t kHeroPos = 0x80;
constexpr std::uint32_t kHeroFacing = 0x98;
constexpr std::uint32_t kHeroBasis = 0x640;       // three rows of four floats
constexpr std::uint32_t kHeroGroundPitch = 0x2E4;  // f32: the slope under him
constexpr std::uint32_t kHeroItemMoby = 0x1090;   // the item in hand's moby
constexpr std::uint32_t kHeroItemState = 0x10B4;  // 2 with the item in hand
constexpr std::uint32_t kHeroMoby = 0x2080;
constexpr std::uint32_t kHeroItemId = 0x10B8;    // the item in hand
constexpr int kWrenchItemId = 8;
constexpr std::uint32_t kMobyClass = 0xA6;        // s16 oclass
constexpr std::uint32_t kMobyPos = 0x10;          // its place (Moby.pos)
constexpr std::uint32_t kMobyState = 0x20;        // u8 state (0x80 and up: dying)
constexpr std::uint32_t kMobyFlags = 0x34;        // u16 flags (0x1000: an enemy weapons aim at)
constexpr std::uint32_t kMobyPvars = 0x78;        // its variables (the Devastator's: +0 cooldown)
constexpr float kGunHeight = 1.0f;
constexpr float kAimReach = 80.0f;
constexpr float kWrenchReach = 8.0f;  // how far the thrown wrench flies (measured in a log)
constexpr float kMaxBend = 1.3962634f;            // 80 degrees, UYA's limit

// The crosshair each weapon shows in rac1's first-person view (L1), by its class (rac1-decomp: the
// EffectQueue_Add each makes with no place, in the middle of the screen): the Blaster's red 0x26
// (blaster_update), the Devastator's spinning 0x27 (devastator_update), the R.Y.N.O.'s 0x23
// (ryno_update), the Swingshot's 0x24 (swingshot_update) and the wrench's 0x25 (wrench_update,
// the throw held). Other weapons show none. While L2 strafes the mod queues the same one.
struct Reticle {
    int kind;
    std::uint32_t colour;
    bool spins;
};
bool reticle_for(int oclass, Reticle& out) {
    switch (oclass) {
        case 0xA8:   // Blaster
        case 0x5B2:  // Gold Blaster
            out = {0x26, 0xFF0F0FFFu, false};
            return true;
        case 0x9D:   // Devastator
        case 0x5B5:  // Gold Devastator
            out = {0x27, 0xFF180A65u, true};
            return true;
        case 0x1C6:  // R.Y.N.O.
            out = {0x23, 0xFF0F0FFFu, false};
            return true;
        case 0xD0:   // Swingshot
            out = {0x24, 0xFF0000FFu, false};
            return true;
        case 0x47:   // Wrench
            out = {0x25, 0xFF917267u, false};
            return true;
        default:
            return false;
    }
}

// The guns that aim at their crosshair's point while strafing (their shots along the middle of
// the screen): the ones above that shoot. Every other weapon works as without strafing.
bool crosshair_gun(int oclass) {
    switch (oclass) {
        case 0xA8:   // Blaster
        case 0x5B2:  // Gold Blaster
        case 0x9D:   // Devastator
        case 0x5B5:  // Gold Devastator
        case 0x1C6:  // R.Y.N.O.
            return true;
        default:
            return false;
    }
}

// The Devastator's crosshair's turn: as devastator_update spins it, one whole turn every
// scale_ticks(240) ticks (240 / frame scale).
float s_spin = 0.0f;
float s_frame_scale = 1.0f;

bool s_aimed = false;
float s_saved_basis[12] = {};
bool s_aim_said = false;

}  // namespace

void set_frame_scale(float frame_scale) {
    if (frame_scale > 0.5f && frame_scale < 2.0f) {
        s_frame_scale = frame_scale;
    }
}

// ---- The Devastator's lock-on while strafing ----
//
// As devastator_update does in first person: the enemy (moby flag 0x1000) on the line through the
// crosshair is marked for 20 ticks, kept while the line stays on it, and while the gun is ready
// (no cooldown, ammo) it gets the green marker, turning the other way to the red crosshair and
// shrinking with distance. Firing, the game's own third-person search picks the enemy nearest the
// aim, the one under the crosshair, and the missiles go to it.
namespace {
openrac::gaddr s_lock = 0;      // the marked enemy
int s_lock_ticks = 0;           // ticks left
float s_lock_height = 0.0f;     // where on it the line met it, over its place
float s_lock_spin = 0.0f;
}  // namespace

// The moby in slot `slot`, from the level's live list, or 0.
openrac::gaddr moby_in_slot(int slot) {
    if (slot < 0 || s_active_mobies == 0) {
        return 0;
    }
    auto m = s_mod->memory();
    const openrac::gaddr list = s_mod->relocate_level(0, s_active_mobies);
    for (std::uint32_t i = 0; i < 1024; ++i) {
        const openrac::gaddr o = m.read<std::uint32_t>(list + 4 * i);
        if (o == 0 || o >= 0x02000000u) {
            return 0;
        }
        if (s_mod->moby_slot_of(o) == slot) {
            return o;
        }
    }
    return 0;
}

void devastator_lock(openrac::gaddr item, const openrac_camera& view, const openrac_line_hit& hit) {
    auto m = s_mod->memory();
    // The marked one lasts 20 ticks, or until it dies (its state's high bit).
    if (s_lock != 0 && (--s_lock_ticks <= 0 || (m.read<std::uint8_t>(s_lock + kMobyState) & 0x80) != 0)) {
        s_lock = 0;
    }
    if (hit.hit && hit.moby >= 0) {
        const openrac::gaddr o = moby_in_slot(hit.moby);
        if (o != 0 && (m.read<std::uint16_t>(o + kMobyFlags) & 0x1000) != 0) {
            if (o != s_lock && s_trace) {
                char line[96];
                std::snprintf(line, sizeof line, "devastator lock: slot %d class %#x", hit.moby,
                              m.read<std::int16_t>(o + kMobyClass));
                s_mod->info(line);
            }
            s_lock = o;
            s_lock_ticks = static_cast<int>(20.0f / s_frame_scale + 0.5f);
            s_lock_height = hit.point[2] - m.read<float>(o + kMobyPos + 8);
        }
    }
    s_lock_spin = std::remainder(s_lock_spin - 6.2831853f * s_frame_scale / 240.0f, 6.2831853f);
    if (s_lock == 0 || s_queue == 0) {
        return;
    }
    const openrac::gaddr vars = m.read<std::uint32_t>(item + kMobyPvars);
    const bool ready = vars != 0 && vars < 0x02000000u && m.read<std::int32_t>(vars) == 0
                       && m.read<std::int32_t>(s_ammo + 4u * 0x0B) > 0;
    const int n = m.read<std::int32_t>(s_queue + 0xC0);
    if (!ready || n < 0 || n >= 3) {
        return;
    }
    float p[3];
    for (std::uint32_t i = 0; i < 3; ++i) {
        p[i] = m.read<float>(s_lock + kMobyPos + 4 * i);
    }
    p[2] += s_lock_height;
    const float dx = p[0] - view.eye[0], dy = p[1] - view.eye[1], dz = p[2] - view.eye[2];
    const float d = std::sqrt(dx * dx + dy * dy + dz * dz) / 100.0f;
    const openrac::gaddr e = s_queue + 0x30u * static_cast<std::uint32_t>(n);
    for (std::uint32_t i = 0; i < 3; ++i) {
        m.write<float>(e + 4 * i, p[i]);
    }
    m.write<float>(e + 0x0C, 1.0f);
    m.write<float>(e + 0x10, std::fabs(0.9f - d * 0.57f));  // scale
    m.write<std::uint32_t>(e + 0x14, 0xFF0FFF0Fu);          // green
    m.write<std::int32_t>(e + 0x18, 0x27);                  // the Devastator's reticle
    m.write<float>(e + 0x1C, s_lock_spin);
    m.write<std::uint32_t>(e + 0x20, item);
    m.write<std::int16_t>(e + 0x24, 1);                     // placed at the point
    m.write<std::int16_t>(e + 0x26, 0);
    m.write<float>(e + 0x28, 1.5707964f);
    m.write<std::int32_t>(e + 0x2C, 2);
    m.write<std::int32_t>(s_queue + 0xC0, n + 1);
}

// Queues the weapon's own first-person crosshair in the middle of the screen (no place given),
// unless one with no place is queued already (auto-aim ones have a place).
void queue_reticle(openrac::gaddr item, int oclass) {
    Reticle ret{};
    if (!reticle_for(oclass, ret) || s_queue == 0 || s_queue >= 0x02000000u) {
        return;
    }
    auto m = s_mod->memory();
    const int n = m.read<std::int32_t>(s_queue + 0xC0);
    for (int i = 0; i < n && i < 3; ++i) {
        if (m.read<std::int16_t>(s_queue + 0x30u * static_cast<std::uint32_t>(i) + 0x24) == 0) {
            return;
        }
    }
    if (n < 0 || n >= 3) {
        return;
    }
    const openrac::gaddr e = s_queue + 0x30u * static_cast<std::uint32_t>(n);
    m.write<float>(e + 0x10, 1.0f);                       // scale
    if (ret.spins) {
        s_spin = std::remainder(s_spin + 6.2831853f * s_frame_scale / 240.0f, 6.2831853f);
    }
    m.write<std::uint32_t>(e + 0x14, ret.colour);         // colour
    m.write<std::int32_t>(e + 0x18, ret.kind);            // reticle
    m.write<float>(e + 0x1C, ret.spins ? s_spin : 0.0f);  // spin
    m.write<std::uint32_t>(e + 0x20, item);               // the weapon
    m.write<std::int16_t>(e + 0x24, 0);                   // no place: the middle
    m.write<std::int16_t>(e + 0x26, 0);
    m.write<float>(e + 0x28, 1.5707964f);
    m.write<std::int32_t>(e + 0x2C, 2);
    m.write<std::int32_t>(s_queue + 0xC0, n + 1);
}

float s_saved_ground = 0.0f;

// The gun's muzzle: its model's point 0, asked of the game as the weapons ask when they fire.
bool muzzle_point(openrac::gaddr gun, float out[3]) {
    if (!s_moby_point) {
        return false;
    }
    openrac::StackFrame room(*s_mod, 16);
    s_moby_point(gun, 0, room.address());
    auto m = s_mod->memory();
    for (int i = 0; i < 3; ++i) {
        out[i] = m.read<float>(room.address() + 4u * i);
        if (!std::isfinite(out[i])) {
            return false;
        }
    }
    return true;
}

// ---- The aiming rule every weapon shares ----
//
// 1. The crosshair's line: from the camera through the middle of the screen.
// 2. Looked along only from Ratchet's distance on: anything between the camera and him (a ledge,
//    a crate), and he himself, is ignored.
// 3. The first thing it hits, but no further than the weapon's range (the wrench ~8 units, guns
//    80); hitting nothing, the point on the line exactly that range from where the shot leaves.
// 4. The weapon fires from its hand or gun straight at that point.
struct CrosshairPoint {
    float point[3] = {0, 0, 0};
    const char* hit = "none";  // "level", "moby" (an enemy or object), or "none" (the range's point)
    openrac_line_hit line{};
};

CrosshairPoint crosshair_point(const openrac_camera& v, const float from[3], float range) {
    auto m = s_mod->memory();
    CrosshairPoint out;
    const float* eye = v.eye;
    const float* f = v.forward;

    // How far along the line Ratchet is (his middle, 1.0 above his feet).
    const float body[3] = {m.read<float>(s_hero + kHeroPos), m.read<float>(s_hero + kHeroPos + 4),
                           m.read<float>(s_hero + kHeroPos + 8) + kGunHeight};
    float t_start = (body[0] - eye[0]) * f[0] + (body[1] - eye[1]) * f[1] + (body[2] - eye[2]) * f[2];
    t_start = std::fmax(t_start, 0.0f);

    // How far along the line the weapon's range reaches, measured from where the shot leaves.
    const float rel[3] = {eye[0] - from[0], eye[1] - from[1], eye[2] - from[2]};
    const float b = f[0] * rel[0] + f[1] * rel[1] + f[2] * rel[2];
    const float c = rel[0] * rel[0] + rel[1] * rel[1] + rel[2] * rel[2] - range * range;
    float t_end = b * b - c >= 0.0f ? -b + std::sqrt(b * b - c) : t_start + range;
    t_end = std::fmax(t_end, t_start);

    float start[3];
    for (int i = 0; i < 3; ++i) {
        start[i] = eye[i] + f[i] * t_start;
        out.point[i] = eye[i] + f[i] * t_end;
    }
    if (t_end - t_start > 1e-3f) {
        const int self = s_mod->moby_slot_of(m.read<std::uint32_t>(s_hero + kHeroMoby));
        if (s_mod->collision_line(start, out.point, out.line, OPENRAC_LINE_LEVEL | OPENRAC_LINE_MOBYS, self)
            && out.line.hit) {
            out.hit = out.line.moby >= 0 ? "moby" : "level";
            for (int i = 0; i < 3; ++i) {
                out.point[i] = out.line.point[i];
            }
        }
    }
    return out;
}

void aim_begin() {
    aim_end();
    s_note.clear();
    if (!s_on || s_hero == 0) {
        s_aim_said = false;
        return;
    }
    auto m = s_mod->memory();
    if (s_probe) {
        // Debug laser: the aim point alone, so it shows whatever is in hand (a gun's record below
        // replaces it).
        openrac_camera v{};
        v.size = sizeof v;
        if (s_view_on || s_mod->camera_view(v)) {
            if (s_view_on) {
                v = s_view;
            }
            AimRecord r;
            r.tick = s_ticks;
            r.valid = true;
            const float middle[3] = {m.read<float>(s_hero + kHeroPos), m.read<float>(s_hero + kHeroPos + 4),
                                     m.read<float>(s_hero + kHeroPos + 8) + kGunHeight};
            const CrosshairPoint cp = crosshair_point(v, middle, kAimReach);
            r.hit = cp.hit;
            for (int i = 0; i < 3; ++i) {
                r.cam_up[i] = v.up[i];
            }
            for (int i = 0; i < 3; ++i) {
                r.aim_point[i] = cp.point[i];
            }
            s_aim_rec = r;
        }
    }
    const openrac::gaddr item = m.read<std::uint32_t>(s_hero + kHeroItemMoby);
    if (item == 0 || item >= 0x02000000u || m.read<std::int32_t>(s_hero + kHeroItemState) != 2) {
        return;
    }
    const int oclass = m.read<std::int16_t>(item + kMobyClass);
    if (s_draw) {
        queue_reticle(item, oclass);
    }
    // The wrench in hand (item 8) under the lock-strafe view: its throw's aim, live, for the laser.
    if (s_probe && s_view_on && m.read<std::int32_t>(s_hero + kHeroItemId) == kWrenchItemId) {
        const float hx = m.read<float>(s_hero + kHeroPos), hy = m.read<float>(s_hero + kHeroPos + 4);
        const float hz = m.read<float>(s_hero + kHeroPos + 8);
        float hand[3] = {m.read<float>(item + kMobyPos), m.read<float>(item + kMobyPos + 4),
                         m.read<float>(item + kMobyPos + 8)};
        const char* from = "hand";
        if (!((hand[0] - hx) * (hand[0] - hx) + (hand[1] - hy) * (hand[1] - hy) + (hand[2] - hz) * (hand[2] - hz)
              < 9.0f)) {
            hand[0] = hx, hand[1] = hy, hand[2] = hz + kGunHeight;
            from = "feet";
        }
        const CrosshairPoint aim = crosshair_point(s_view, hand, kWrenchReach);
        AimRecord r;
        r.tick = s_ticks;
        r.valid = true;
        r.hit = aim.hit;
        r.shot = true;
        r.wrench = true;
        r.from_kind = from;
        for (int i = 0; i < 3; ++i) {
            r.from[i] = hand[i];
            r.to[i] = aim.point[i];
            r.aim_point[i] = aim.point[i];
            r.cam_up[i] = s_view.up[i];
        }
        s_aim_rec = r;
    }
    if (!crosshair_gun(oclass)) {  // the wrench, gadgets and the other weapons: as without strafing
        return;
    }

    openrac_camera view{};
    view.size = sizeof view;
    if (s_view_on) {
        view = s_view;
    } else if (!s_mod->camera_view(view)) {
        return;
    }

    // From the muzzle (the gun model's point 0, where the game spawns the shot); else the gun's
    // own place; else his feet + 1.0 if neither is near him.
    const float facing = m.read<float>(s_hero + kHeroFacing);
    const float hx = m.read<float>(s_hero + kHeroPos), hy = m.read<float>(s_hero + kHeroPos + 4);
    const float hz = m.read<float>(s_hero + kHeroPos + 8);
    auto near_him = [&](const float p[3]) {
        const float ox = p[0] - hx, oy = p[1] - hy, oz = p[2] - hz;
        return ox * ox + oy * oy + oz * oz < 9.0f;
    };
    float origin[3] = {m.read<float>(item + kMobyPos), m.read<float>(item + kMobyPos + 4),
                       m.read<float>(item + kMobyPos + 8)};
    const char* from = "gun";
    float muzzle[3];
    if (muzzle_point(item, muzzle) && near_him(muzzle)) {
        for (int i = 0; i < 3; ++i) {
            origin[i] = muzzle[i];
        }
        from = "muzzle";
    } else if (!near_him(origin)) {
        origin[0] = hx, origin[1] = hy, origin[2] = hz + kGunHeight;
        from = "feet";
    }
    const float gx = origin[0], gy = origin[1], gz = origin[2];

    // At the point the shared rule gives (guns' range 80).
    const float gun[3] = {gx, gy, gz};
    const CrosshairPoint aim = crosshair_point(view, gun, kAimReach);
    const char* what = aim.hit;
    const float* target = aim.point;
    // The Devastator's green lock marker: only with the target reticles shown.
    if ((oclass == 0x9D || oclass == 0x5B5) && s_reticles == 0) {
        devastator_lock(item, view, aim.line);
    }

    // The yaw (within UYA's 80 degrees of his facing) and pitch his rows take.
    const float dx = target[0] - gx, dy = target[1] - gy, dz = target[2] - gz;
    const bool along_camera = false;
    const float reach = std::sqrt(dx * dx + dy * dy + dz * dz);
    const float flat = std::sqrt(dx * dx + dy * dy);
    float yaw = flat > 1e-4f ? std::atan2(dy, dx) : facing;
    const float off = std::remainder(yaw - facing, 6.2831853f);
    if (std::fabs(off) > kMaxBend) {
        yaw = facing + (off > 0.0f ? kMaxBend : -kMaxBend);
    }
    const float pitch = std::atan2(dz, std::fmax(flat, 1e-4f));
    if (s_trace) {
        char note[200];
        std::snprintf(note, sizeof note, " | aim %s %.1f from %s %.2f %.2f %.2f pitch %.0f bend %.0f%s", what, reach,
                      from, gx - hx, gy - hy, gz - hz, pitch * 57.29578f,
                      std::remainder(yaw - facing, 6.2831853f) * 57.29578f, std::fabs(off) > kMaxBend ? " capped" : "");
        s_note = note;
    }
    const float cp = std::cos(pitch), sp = std::sin(pitch), cy = std::cos(yaw), sy = std::sin(yaw);
    const float axes[3][3] = {{cp * cy, cp * sy, sp}, {-sy, cy, 0.0f}, {-sp * cy, -sp * sy, cp}};
    if (s_probe) {
        AimRecord r;
        r.tick = s_ticks;
        r.valid = true;
        r.hit = what;
        r.shot = true;
        r.from_kind = from;
        r.along_camera = along_camera;
        r.capped = std::fabs(off) > kMaxBend;
        for (int i = 0; i < 3; ++i) {
            r.cam_up[i] = view.up[i];
        }
        const float from_pos[3] = {gx, gy, gz};
        const float dir[3] = {cp * cy, cp * sy, sp};
        const float len = reach;
        for (int i = 0; i < 3; ++i) {
            r.aim_point[i] = target[i];
            r.from[i] = from_pos[i];
            r.to[i] = from_pos[i] + dir[i] * len;
        }
        s_aim_rec = r;
    }

    // His rows hold his axes as rows or as columns: whichever has his facing in its first.
    for (int r = 0; r < 3; ++r) {
        for (int i = 0; i < 4; ++i) {
            s_saved_basis[4 * r + i] = m.read<float>(s_hero + kHeroBasis + 16u * r + 4u * i);
        }
    }
    const float fx = std::cos(facing), fy = std::sin(facing);
    const float as_rows = s_saved_basis[0] * fx + s_saved_basis[1] * fy;
    const float as_cols = s_saved_basis[0] * fx + s_saved_basis[4] * fy;
    const bool cols = as_cols > as_rows;
    for (int r = 0; r < 3; ++r) {
        for (int i = 0; i < 3; ++i) {
            m.write<float>(s_hero + kHeroBasis + 16u * r + 4u * i, cols ? axes[i][r] : axes[r][i]);
        }
    }
    // On a slope the guns take half the ground's pitch off their own (the Blaster's
    // pitch -= ground_pitch * 0.5, visibomb_and_pyrocitor.c), so the shot dipped below the crosshair
    // going up or down hill. For the items' update the ground counts as flat.
    s_saved_ground = m.read<float>(s_hero + kHeroGroundPitch);
    m.write<float>(s_hero + kHeroGroundPitch, 0.0f);
    if (s_trace && std::fabs(s_saved_ground) > 0.02f) {
        char g[48];
        std::snprintf(g, sizeof g, " slope %.0f ignored", s_saved_ground * 57.29578f);
        s_note += g;
    }
    s_aimed = true;

    if (!s_aim_said && s_trace) {
        char line[160];
        std::snprintf(line, sizeof line, "lock camera aim: his axes as %s, pitch %.0f deg, gun class %#x",
                      cols ? "columns" : "rows", pitch * 57.29578f, oclass);
        s_mod->info(line);
        s_aim_said = true;
    }
}

void aim_end() {
    if (!s_aimed) {
        return;
    }
    auto m = s_mod->memory();
    for (int r = 0; r < 3; ++r) {
        for (int i = 0; i < 3; ++i) {
            m.write<float>(s_hero + kHeroBasis + 16u * r + 4u * i, s_saved_basis[4 * r + i]);
        }
    }
    // The game may have measured the ground again in the meantime: only our 0 is put back.
    if (m.read<float>(s_hero + kHeroGroundPitch) == 0.0f) {
        m.write<float>(s_hero + kHeroGroundPitch, s_saved_ground);
    }
    s_aimed = false;
}

// ---- The wrench throw (L2 + Square) under the lock-strafe camera ----
//
// rac1's aimed throw (launch_hero_wrench, the look state's) flies along gCameraLvl's yaw (+0x158)
// and its pitch (+0x154, negated, plus 0.122 rad), unless the wrench has a target of its own. For
// the throw's tick those two are set to point from the wrench in his hand at the shared aiming
// rule's point (crosshair_point, at the wrench's ~8 unit range; no lift), and put back after: in an
// empty room it turns round right on the crosshair, from any angle.
namespace {
openrac::gaddr s_fly_moby = 0;
float s_fly_from[3] = {0, 0, 0};
float s_fly_far = 0.0f;
int s_fly_ticks = 0;
bool s_fly_seen = false;
}  // namespace
namespace {
openrac::gaddr s_game_camera = 0;
bool s_throw_aimed = false;
float s_throw_saved[2] = {0, 0};
constexpr float kThrowLift = 0.12217305f;  // what the game adds to the pitch
}  // namespace

void set_game_camera(openrac::gaddr game_camera) {
    s_game_camera = game_camera;
}

void throw_aim_begin() {
    throw_aim_end();
    // Without the lock-strafe view the game's own camera direction is used, as in first person.
    if (!s_view_on || s_game_camera == 0 || s_hero == 0) {
        return;
    }
    auto m = s_mod->memory();

    // Where it leaves: the wrench in his hand, or his feet + 1.0 if the hand's place looks wrong.
    const float hx = m.read<float>(s_hero + kHeroPos), hy = m.read<float>(s_hero + kHeroPos + 4);
    const float hz = m.read<float>(s_hero + kHeroPos + 8);
    float from[3] = {hx, hy, hz + kGunHeight};
    const char* from_kind = "feet";
    const openrac::gaddr item = m.read<std::uint32_t>(s_hero + kHeroItemMoby);
    if (item != 0 && item < 0x02000000u) {
        const float x = m.read<float>(item + kMobyPos), y = m.read<float>(item + kMobyPos + 4);
        const float z = m.read<float>(item + kMobyPos + 8);
        if ((x - hx) * (x - hx) + (y - hy) * (y - hy) + (z - hz) * (z - hz) < 9.0f) {
            from[0] = x, from[1] = y, from[2] = z;
            from_kind = "hand";
        }
    }

    // The shared rule at the wrench's range: what the crosshair is on within 8 units, else the
    // crosshair's line exactly 8 units out (in an empty room it turns round right on the crosshair).
    const CrosshairPoint aim = crosshair_point(s_view, from, kWrenchReach);
    const float dir[3] = {aim.point[0] - from[0], aim.point[1] - from[1], aim.point[2] - from[2]};
    const float yaw = std::atan2(dir[1], dir[0]);
    const float pitch = std::atan2(dir[2], std::fmax(std::sqrt(dir[0] * dir[0] + dir[1] * dir[1]), 1e-4f));

    // The game flies it at -(+0x154) plus its lift: the lift is cancelled, so it goes exactly there.
    s_throw_saved[0] = m.read<float>(s_game_camera + 0x154);
    s_throw_saved[1] = m.read<float>(s_game_camera + 0x158);
    m.write<float>(s_game_camera + 0x154, kThrowLift - pitch);
    m.write<float>(s_game_camera + 0x158, yaw);
    s_throw_aimed = true;

    s_fly_moby = item != 0 && item < 0x02000000u ? item : 0;
    for (int i = 0; i < 3; ++i) {
        s_fly_from[i] = from[i];
    }
    s_fly_far = 0.0f;
    s_fly_ticks = 0;
    s_fly_seen = false;

    if (s_trace) {
        char line[160];
        std::snprintf(line, sizeof line, "wrench aim: %s, %.1f units out, yaw %.0f, pitch %.0f, from %s", aim.hit,
                      std::sqrt(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]), yaw * 57.29578f,
                      pitch * 57.29578f, from_kind);
        s_mod->info(line);
    }
}

void throw_aim_facing() {
    throw_aim_end();
    if (s_game_camera == 0 || s_hero == 0) {
        return;
    }
    auto m = s_mod->memory();
    const float facing = m.read<float>(s_hero + kHeroFacing);
    s_throw_saved[0] = m.read<float>(s_game_camera + 0x154);
    s_throw_saved[1] = m.read<float>(s_game_camera + 0x158);
    m.write<float>(s_game_camera + 0x154, kThrowLift);  // pitch 0: level
    m.write<float>(s_game_camera + 0x158, facing);
    s_throw_aimed = true;
    if (s_trace) {
        char line[96];
        std::snprintf(line, sizeof line, "wrench aim: along his facing, yaw %.0f", facing * 57.29578f);
        s_mod->info(line);
    }
}

void throw_aim_end() {
    if (!s_throw_aimed) {
        return;
    }
    auto m = s_mod->memory();
    m.write<float>(s_game_camera + 0x154, s_throw_saved[0]);
    m.write<float>(s_game_camera + 0x158, s_throw_saved[1]);
    s_throw_aimed = false;
}

// The throw's flight, for the trace: how far the wrench got from where it left his hand.

void throw_track() {
    if (s_fly_moby == 0 || !s_trace) {
        return;
    }
    auto m = s_mod->memory();
    const bool flying = m.read<std::uint8_t>(s_fly_moby + 0x20) == 10;
    if (flying) {
        s_fly_seen = true;
        ++s_fly_ticks;
        float d2 = 0.0f;
        for (int i = 0; i < 3; ++i) {
            const float d = m.read<float>(s_fly_moby + kMobyPos + 4u * i) - s_fly_from[i];
            d2 += d * d;
        }
        s_fly_far = std::fmax(s_fly_far, std::sqrt(d2));
    }
    if ((!flying && s_fly_seen) || s_fly_ticks > 600 || (!s_fly_seen && ++s_fly_ticks > 30)) {
        char line[120];
        std::snprintf(line, sizeof line, "wrench flew: %.1f units at most, %d ticks out and back%s", s_fly_far,
                      s_fly_ticks, s_fly_seen ? "" : " (never seen flying)");
        s_mod->info(line);
        s_fly_moby = 0;
    }
}

// ---- Target reticles hidden or off ----

void after_level_tick() {
    if (s_reticles == 0 || s_queue == 0 || s_queue >= 0x02000000u) {
        return;
    }
    auto m = s_mod->memory();

    // The green target markers leave the queue; the rest keep their order.
    const int n = m.read<std::int32_t>(s_queue + 0xC0);
    if (n > 0 && n <= 4) {
        int kept = 0;
        for (int i = 0; i < n; ++i) {
            const openrac::gaddr e = s_queue + 0x30u * static_cast<std::uint32_t>(i);
            const std::uint32_t colour = m.read<std::uint32_t>(e + 0x14);
            const std::int32_t kind = m.read<std::int32_t>(e + 0x18);
            const bool placed = m.read<std::int16_t>(e + 0x24) != 0;
            const bool marker = placed && colour == 0xFF0FFF0Fu && (kind == 0x26 || kind == 0x23 || kind == 0x27);
            if (marker) {
                continue;
            }
            if (kept != i) {
                const openrac::gaddr to = s_queue + 0x30u * static_cast<std::uint32_t>(kept);
                for (std::uint32_t w = 0; w < 0x30; w += 4) {
                    m.write<std::uint32_t>(to + w, m.read<std::uint32_t>(e + w));
                }
            }
            ++kept;
        }
        if (kept != n) {
            m.write<std::int32_t>(s_queue + 0xC0, kept);
        }
    }

    // Off: the Devastator's missiles (class 0x99) fly on without a target (pvars +0x18).
    if (s_reticles == 2 && s_active_mobies != 0) {
        const openrac::gaddr list = s_mod->relocate_level(0, s_active_mobies);
        for (std::uint32_t i = 0; i < 1024; ++i) {
            const openrac::gaddr o = m.read<std::uint32_t>(list + 4 * i);
            if (o == 0 || o >= 0x02000000u) {
                break;
            }
            if (m.read<std::int16_t>(o + kMobyClass) != 0x99) {
                continue;
            }
            const openrac::gaddr pv = m.read<std::uint32_t>(o + 0x78);
            if (pv != 0 && pv < 0x02000000u && m.read<std::uint32_t>(pv + 0x18) != 0) {
                m.write<std::uint32_t>(pv + 0x18, 0);
            }
        }
    }
}

}  // namespace omni_controls::rac1::lock_cam
