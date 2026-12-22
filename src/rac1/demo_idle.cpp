// SPDX-License-Identifier: GPL-3.0-or-later
//
// The weapon demo idles (demo_idle.h): the Blaster's and the R.Y.N.O.'s, each by its setting.
//
// The game has no such move in a level: the item demos the pause menu shows are not in Ratchet's
// level class but in the disc's global lump ratchet_sequences (demo_clip.h). So this is a
// mod-built pose made from the game's own animation (docs-archive/ANIMATION-FRAMEWORK.md, rule 2):
// the demo's file is read from the game's data folder that OpenRAC extracted, unpacked, and played
// on his whole skeleton with hero_set_joints, every key of it, at its own rates.
//
// When: standing (state idle, control mode 0) with such a weapon in hand, the stick and every button
// left alone for kWaitTicks (5 s), outside scenes and the Quick Select. Then the clip plays once,
// blending in over kInTicks from what is drawn and out over its last kOutKeys keys; after another
// 5 s of stillness it plays again. Anything else (the stick, a button, another state or item)
// blends it out over kStopTicks while the clip runs on under the fade.
//
// His feet stay where he stands: the skeleton's root takes only the clip's change from its first
// key (its turn, and its rise and fall), not where the demo walks him on its little stage.
//
// The demo browser (its own Debug setting) finds which demo is which item's: [ and ] on the
// keyboard pick the demo before or after (they wrap round), which then plays over and over while
// he stands with nothing pressed, whatever he holds; a line on screen names it.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>

#include "rac1/demo_idle.h"

#include "openrac/mod.hpp"
#include "rac1/connect.h"
#include "rac1/data/addresses.h"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/data/weapons.h"
#include "rac1/debug_view.h"
#include "rac1/demo_clip.h"
#include "rac1/extras.h"
#include "rac1/tags.h"
#include "rac1/skeleton.h"
#include "rac1/throw_pose.h"

namespace omni_controls::rac1::demo_idle {

namespace {

using openrac::gaddr;
using throw_pose::Quat;
using throw_pose::Vec3;
using namespace skeleton;

// ---- Timing ----

constexpr float kWaitTicks = 300.0f;  // 5 s of stillness first, in 60ths of a second
constexpr int kInTicks = 10;          // blending in, as the game's fresh crouch throw
constexpr float kOutKeys = 4.0f;      // blending out over the clip's last keys
constexpr int kStopTicks = 6;         // blending out when interrupted
constexpr float kStick = 0.1f;        // the stick pushed further than this is input
constexpr float kBrowseGap = 20.0f;   // the demo browser: the pause before each play, 60ths of a second

// The weapons with a demo idle: item and its setting; its demo is its line's in the weapon table
// (data/weapons.h). A new one is one line here, a field in Settings (demo_idle.h), its read in
// game.cpp and its entry in openrac-mod.json.
struct Weapon {
    int item;
    const char* name;
    bool Settings::*setting;
    bool on;  // its setting (set in load)
    int demo() const {
        const G1Weapon* w = g1_weapon_by_item(item);
        return w != nullptr ? w->demo : G1_DEMO_NONE;
    }
};
Weapon s_weapons[] = {
    {G1_ITEM_BLASTER, "Blaster", &Settings::blaster, false},
    {G1_ITEM_RYNO, "R.Y.N.O.", &Settings::ryno, false},
};

// The demos named so far (rac1_numbers.h), for the demo browser's label.
const char* known_name(int demo) {
    switch (demo) {
        case G1_DEMO_BLASTER_SPIN: return "Blaster spin";
        case G1_DEMO_BLASTER_HOLD: return "Blaster holding loop";
        case G1_DEMO_MORPH_O_RAY: return "Morph-o-Ray";
        default: return "not named yet";
    }
}

// The weapon with `item` whose idle is on and whose demo is known, or null.
const Weapon* weapon_of(int item) {
    for (const Weapon& w : s_weapons) {
        if (w.on && w.item == item && w.demo() >= 0) {
            return &w;
        }
    }
    return nullptr;
}

// ---- State ----

openrac::Mod* s_mod = nullptr;
const omni_disc* s_disc = nullptr;
bool s_trace = false;
std::string s_folder;       // the game's data folder (iso_data/... under it)
bool s_browser = false;     // the demo browser's setting
bool s_any = false;         // any demo idle on, or the browser (the frame callback is taken whatever, connect.h)
bool s_running = false;     // the frame callback taken
int s_test = 0;             // the demo browser's demo
int s_demo = -1;            // the demo playing
int s_item = -1;            // the item it plays for (-1 a test: any item)
int s_loaded = -1;          // the demo s_clip holds (-1 none)
int s_failed = -1;          // a demo that couldn't be read (not tried again)
demo_clip::Clip s_clip;
float s_still = 0.0f;       // how long he has stood still, 60ths of a second
bool s_playing = false;
throw_pose::Play s_play;
float s_stop = 1.0f;        // the interruption's fade (1 none)
bool s_stopping = false;
gaddr s_level_class = 0;    // the class s_parent is for
int s_level = -1;
std::vector<int> s_parent;
gaddr s_moby = 0;
float s_last_w = 0.0f;

void say(const std::string& text) {
    if (s_trace) {
        s_mod->info(text);
    }
}

// The demo `n`'s file, read and unpacked, as a clip for a skeleton of `joints` joints.
bool load_demo(int n, int joints) {
    if (n == s_loaded && !s_clip.empty() && s_clip.joints == joints) {
        return true;
    }
    if (n == s_failed) {
        return false;
    }
    char name[96];
    std::snprintf(name, sizeof name, "/iso_data/rac1/lumps/global/ratchet_sequences/%03d.bin", n);
    const std::string path = s_folder + name;
    std::vector<std::uint8_t> packed;
    if (std::FILE* f = std::fopen(path.c_str(), "rb")) {
        std::uint8_t buf[4096];
        for (std::size_t got; (got = std::fread(buf, 1, sizeof buf, f)) > 0;) {
            packed.insert(packed.end(), buf, buf + got);
        }
        std::fclose(f);
    }
    const std::vector<std::uint8_t> data = demo_clip::unpack(packed);
    const int file_joints = demo_clip::joints_of(data);
    demo_clip::Clip clip = file_joints == joints ? demo_clip::parse(data, joints) : demo_clip::Clip{};
    if (clip.empty()) {
        s_failed = n;
        s_mod->warn("Weapon demo idle: couldn't use item demo " + std::to_string(n) + " (" + path + ": "
                    + (packed.empty() ? std::string("not found")
                       : data.empty() ? std::string("couldn't unpack it")
                       : "made for " + std::to_string(file_joints) + " joints, he has " + std::to_string(joints))
                    + ")");
        return false;
    }
    s_clip = std::move(clip);
    s_loaded = n;
    float ticks = 0.0f;
    for (const demo_clip::Key& k : s_clip.keys) {
        ticks += 1.0f / k.rate;
    }
    char line[128];
    std::snprintf(line, sizeof line, "Weapon demo idle: item demo %d loaded (%zu keys, about %.1f s)", n,
                  s_clip.keys.size(), static_cast<double>(ticks / 60.0f));
    say(line);
    return true;
}

// Whether he stands still, untouched, with `item` in hand, where the idle may play.
bool still(int state, int mode) {
    const bool scene = s_disc->cinematic_mode != 0
                       && rd<std::int32_t>(s_mod->relocate_level(0, s_disc->cinematic_mode)) != 0;
    const std::uint32_t buttons = rd<std::uint32_t>(s_disc->pad + OMNI_PAD_RAW_HELD) & 0xFFFFu;
    return state == G1_STATE_IDLE && mode == G1_MODE_IDLE && !scene && !tags::has(tags::Tag::InQuickSelect) && buttons == 0
           && !(rd<float>(s_disc->hero + OMNI_HERO_STICK) > kStick);
}

void stop(const char* why) {
    if (s_playing && !s_stopping) {
        say(std::string("Weapon demo idle: blends out (") + why + ")");
        s_stopping = true;
    }
}

void clear() {
    s_playing = false;
    s_stopping = false;
    s_stop = 1.0f;
    s_last_w = 0.0f;
    put(kDemoIdle, {});
    s_moby = 0;
}

// One tick of the pose: the clip at its key, weighted `w`, over what is drawn.
bool pose(gaddr moby, float w) {
    const gaddr cls = rd<std::uint32_t>(moby + OMNI_MOBY_CLASS);
    const int joints = rd<std::uint8_t>(cls + OMNI_CLASS_JOINTS);
    const gaddr common = rd<std::uint32_t>(cls + OMNI_CLASS_COMMON);
    const int n = static_cast<int>(s_parent.size());
    if (n != joints || s_clip.joints != joints) {
        return false;
    }
    gaddr own_a = rd<std::uint32_t>(moby + OMNI_MOBY_FRAME_DATA);
    gaddr own_b = rd<std::uint32_t>(moby + OMNI_MOBY_NEXT_DATA);
    float own_t = rd<float>(moby + OMNI_MOBY_ANIM_TIME);
    if (!key_ok(own_a, joints)) {
        own_a = own_b;
        own_t = 0.0f;
    }
    if (!key_ok(own_b, joints) || !(own_t > 0.0f && own_t <= 1.0f)) {
        own_b = 0;
        own_t = 0.0f;
    }
    if (own_a == 0) {
        return false;
    }
    std::vector<Quat> own(static_cast<std::size_t>(n));
    for (int j = 0; j < n; ++j) {
        Quat q = key_quat(own_a, j);
        if (own_b != 0) {
            q = throw_pose::nlerp(q, key_quat(own_b, j), own_t);
        }
        own[static_cast<std::size_t>(j)] = q;
    }
    // What shows now, OpenRAC's layers included: the whole body is replaced, so none bleeds through.
    const auto drawn = rendered_joints(moby, common, own, own_a, own_b, own_t, std::vector<bool>(own.size(), true));

    const int last = static_cast<int>(s_clip.keys.size()) - 1;
    const int i = std::min(static_cast<int>(s_play.frame), last);
    const float f = i < last ? s_play.frame - static_cast<float>(i) : 0.0f;
    const demo_clip::Key& ka = s_clip.keys[static_cast<std::size_t>(i)];
    const demo_clip::Key& kb = s_clip.keys[static_cast<std::size_t>(std::min(i + 1, last))];
    const demo_clip::Key& k0 = s_clip.keys[0];

    std::vector<openrac_joint_offset> out;
    out.reserve(static_cast<std::size_t>(n));
    for (int j = 0; j < n; ++j) {
        const std::size_t u = static_cast<std::size_t>(j);
        const Vec3 rest = rest_trans(common, j);
        Quat clip_q = throw_pose::nlerp(ka.turn[u], kb.turn[u], f);
        Vec3 clip_t = throw_pose::lerp(demo_clip::place(ka, j, rest), demo_clip::place(kb, j, rest), f);
        if (s_parent[u] < 0) {
            // The root: only the clip's change from its first key (its turn, and its rise and
            // fall), over where he stands.
            const Vec3 t0 = demo_clip::place(k0, j, rest);
            clip_q = throw_pose::mul(drawn[u].turn, throw_pose::delta(k0.turn[u], clip_q));
            clip_t = Vec3{drawn[u].position.x, drawn[u].position.y, drawn[u].position.z + (clip_t.z - t0.z)};
        }
        const Quat want_q = throw_pose::nlerp(drawn[u].turn, clip_q, w);
        const Vec3 want_t = throw_pose::lerp(drawn[u].position, clip_t, w);
        const openrac_joint_offset o = offset(j, drawn[u].turn, want_q, drawn[u].position, want_t);
        const Vec3 d{want_t.x - drawn[u].position.x, want_t.y - drawn[u].position.y, want_t.z - drawn[u].position.z};
        if (std::fabs(o.rotation[3]) > 0.9999995f && std::fabs(d.x) + std::fabs(d.y) + std::fabs(d.z) < 1e-4f) {
            continue;
        }
        out.push_back(o);
    }
    if (out.size() > OPENRAC_JOINT_OFFSETS_MAX) {
        out.resize(OPENRAC_JOINT_OFFSETS_MAX);
    }
    return put(kDemoIdle, out);
}

void tick() {
    const gaddr hero = s_disc->hero;
    const gaddr moby = rd<std::uint32_t>(hero + OMNI_HERO_MOBY);
    if (!s_any || s_mod->loaded_level() < 0 || moby == 0 || rd<std::uint8_t>(hero + OMNI_HERO_VEHICLE_MODE) != 0) {
        if (s_playing) {
            clear();
        }
        s_still = 0.0f;
        return;
    }
    if (s_moby != 0 && moby != s_moby) {
        clear();
    }
    const gaddr cls = rd<std::uint32_t>(moby + OMNI_MOBY_CLASS);
    if (const int level = s_mod->loaded_level(); level != s_level || cls != s_level_class) {
        s_level = level;
        s_level_class = cls;
        s_parent = parents(cls);
    }
    if (s_parent.empty()) {
        return;
    }
    const int joints = static_cast<int>(s_parent.size());
    const int state = rd<std::int32_t>(hero + OMNI_HERO_STATE);
    const int mode = rd<std::int32_t>(hero + OMNI_HERO_CONTROL_MODE);
    const int item = rd<std::int32_t>(hero + OMNI_HERO_ITEM_ID);
    const bool calm = still(state, mode);

    float fs = rd<float>(s_mod->relocate(s_disc->frame_scale));
    if (!(fs > 0.5f && fs < 2.0f)) {
        fs = 1.0f;
    }

    // The demo browser: [ and ] on the keyboard pick the demo before or after, which then plays
    // over and over (any item in hand) while he stands untouched; the label names it.
    if (s_browser) {
        static const int prev_key = openrac::bind_from_name("BracketLeft");
        static const int next_key = openrac::bind_from_name("BracketRight");
        int step = 0;
        if (s_mod->has_input() && s_mod->api().input != nullptr) {
            const openrac::Input in = s_mod->input();
            if (in.focused() && !in.overlay()) {
                step = (in.pressed(next_key) ? 1 : 0) - (in.pressed(prev_key) ? 1 : 0);
            }
        }
        if (step != 0) {
            s_test = (s_test + step + G1_DEMO_COUNT) % G1_DEMO_COUNT;
            say("Demo browser: item demo " + std::to_string(s_test) + " (" + known_name(s_test) + ")");
            if (s_playing) {
                clear();
            }
            s_still = kBrowseGap;
        }
        char label[160];
        std::snprintf(label, sizeof label, "Item demo %d (0-%d): %s   [ ] to change%s", s_test, G1_DEMO_COUNT - 1,
                      known_name(s_test), calm ? "" : "   (stand still to play)");
        debug_view::set_label(debug_view::kDemoLabel, label);
    }

    // Waiting: still, untouched, with a weapon whose idle is on (the browser: any item, no wait).
    const Weapon* weapon = s_browser ? nullptr : weapon_of(item);
    s_still = calm ? s_still + fs : 0.0f;
    const float wait = s_browser ? kBrowseGap : kWaitTicks;
    if (!s_playing && calm && (weapon != nullptr || s_browser) && s_still >= wait) {
        const int demo = s_browser ? s_test : weapon->demo();
        if (load_demo(demo, joints)) {
            s_playing = true;
            s_stopping = false;
            s_stop = 1.0f;
            s_play = throw_pose::Play{0.0f, 0};
            s_demo = demo;
            s_item = s_browser ? -1 : item;
            say("Weapon demo idle: item demo " + std::to_string(demo) + " starts ("
                + (s_browser ? std::string("demo browser") : std::string(weapon->name)) + "), "
                + std::to_string(s_clip.keys.size()) + " keys, played whole");
        }
    }
    if (!s_playing) {
        return;
    }
    if (!calm) {
        stop(state != G1_STATE_IDLE ? "another move" : "input");
    } else if (s_item >= 0 && item != s_item) {
        stop("another item");
    }
    if (s_stopping) {
        s_stop -= 1.0f / static_cast<float>(kStopTicks);
    }
    const float end = static_cast<float>(s_clip.keys.size() - 1);
    const float w = throw_pose::weight(s_play, end, kInTicks, kOutKeys) * std::max(0.0f, s_stop);
    if (s_stop <= 0.0f || s_play.frame >= end) {
        say(std::string("Weapon demo idle: ") + (s_stop <= 0.0f ? "stopped" : "done"));
        clear();
        s_still = 0.0f;
        return;
    }
    s_last_w = w;
    if (!pose(moby, w)) {
        say("Weapon demo idle: his pose couldn't be read or set; stopped");
        clear();
        return;
    }
    s_moby = moby;
    const int key = static_cast<int>(s_play.frame);
    throw_pose::step(s_play, s_clip.keys[static_cast<std::size_t>(key)].rate, 1.0f);
}

}  // namespace

std::string trace_note() {
    if (!s_playing) {
        return "";
    }
    char buf[96];
    std::snprintf(buf, sizeof buf, " | demo %d key %.1f w %.2f", s_loaded, static_cast<double>(s_play.frame),
                  static_cast<double>(s_last_w));
    return buf;
}

std::string summary() {
    std::string out;
    for (const Weapon& w : s_weapons) {
        if (w.on) {
            out += std::string(", ") + w.name + " demo idle";
        }
    }
    if (s_browser) {
        out += ", demo browser";
    }
    return out;
}

bool load(openrac::Mod& mod, const Settings& settings, bool trace) {
    s_mod = &mod;
    set_mod(mod);
    bool any = false;
    for (Weapon& w : s_weapons) {
        w.on = settings.*w.setting;
        any = any || w.on;
    }
    s_browser = settings.browser;
    any = any || s_browser;
    s_any = any;
    s_trace = trace;
    if (!connect::first()) {
        // A setting changed while playing (connect.h): the frame callback asks s_any; a demo playing stops as ever.
        if (s_running && any) {
            say("Weapon demo idle: on" + summary());
        }
        return any;
    }
    s_running = false;
    s_disc = omni_find_disc(std::string(mod.version()).c_str());
    if (s_disc == nullptr) {
        return any;
    }
    if (mod.api().api_minor < 12) {
        if (any) {
            mod.warn("This OpenRAC is too old for the weapon demo idles (mod interface 1.12 or later): they are off");
        }
        return any;
    }
    s_folder.clear();
    if (mod.has_game_data() && mod.api().game_data_dir != nullptr) {
        mod.game_data_dir("rac1", s_folder);
    }
    if (s_folder.empty()) {
        if (any) {
            mod.warn("Weapon demo idle: OpenRAC didn't say where the game's files are: it is off");
        }
        return any;
    }
    s_test = 0;
    s_demo = s_item = -1;
    s_loaded = s_failed = -1;
    s_clip = demo_clip::Clip{};
    s_still = 0.0f;
    s_playing = s_stopping = false;
    s_stop = 1.0f;
    s_level_class = 0;
    s_level = -1;
    s_parent.clear();
    s_moby = 0;
    mod.on_frame([] { tick(); });  // (taken whatever the settings, connect.h: tick() asks s_any)
    s_running = true;
    if (any) {
        say("Weapon demo idle: on" + summary() + " (item demos from " + s_folder + ")");
    }
    return any;
}

}  // namespace omni_controls::rac1::demo_idle
