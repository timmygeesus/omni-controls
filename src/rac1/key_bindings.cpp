// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the keyboard and mouse bindings (key_bindings.h says what and how).
#include "rac1/key_bindings.h"

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "openrac/keys.h"
#include "rac1/activate.h"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/game_access.h"
#include "rac1/mod_files.h"
#include "rac1/prompt_words.h"
#include "rac1/stick_shape.h"
#include "rac1/tags.h"

namespace omni_controls::rac1::key_bindings {

namespace {

namespace fs = std::filesystem;

// What an action's keys do: press a button, press whichever button uses what is in front of him (activate.h), push the
// movement stick one way, or push it half way.
enum class Does { Button, Activate, Move, Walk };

// One action of the file: its name there, what it does (the button it presses, or the way it pushes
// the stick: x right, y back, as the report's bytes grow), its default keys.
struct Action {
    const char* name;
    Does does;
    std::uint32_t button;
    int x;
    int y;
    const char* keys;
};

constexpr int kActions = 16;
constexpr int kKeysEach = 2;  // at most two keys an action
constexpr int kFirstGame = 4;  // the file's sections: the mod's actions, the game's, moving
constexpr int kFirstMove = 11;
constexpr int kQuickSelect = 7;  // Quick Select's line of the table, and Activate's
constexpr int kActivate = 9;

// The actions in the file's order. The mod's four take their buttons from Bindings at load.
std::array<Action, kActions> s_actions = {{
    {"strafe", Does::Button, OMNI_PAD_L2, 0, 0, "MouseRight"},
    {"ready", Does::Button, OMNI_PAD_R1, 0, 0, "ShiftLeft"},
    {"shoot", Does::Button, OMNI_PAD_R2, 0, 0, ""},
    {"swap_side", Does::Button, OMNI_PAD_R3, 0, 0, "MouseMiddle"},
    {"jump", Does::Button, G1_BUTTON_JUMP, 0, 0, "Space"},
    {"wrench", Does::Button, G1_BUTTON_WRENCH, 0, 0, "KeyF"},
    {"fire", Does::Button, G1_BUTTON_FIRE, 0, 0, "MouseLeft"},
    {"quick_select", Does::Button, G1_BUTTON_QUICK_SELECT, 0, 0, "KeyQ"},
    {"look", Does::Button, G1_BUTTON_LOOK, 0, 0, "KeyV"},
    {"activate", Does::Activate, 0, 0, 0, "KeyE"},
    {"crouch", Does::Button, G1_BUTTON_CROUCH, 0, 0, ""},
    {"move_forward", Does::Move, 0, 0, -1, "KeyW"},
    {"move_back", Does::Move, 0, 0, 1, "KeyS"},
    {"move_left", Does::Move, 0, -1, 0, "KeyA"},
    {"move_right", Does::Move, 0, 1, 0, "KeyD"},
    {"walk", Does::Walk, 0, 0, 0, "AltLeft"},
}};

constexpr float kWalk = 0.5f;  // how far the walk key pushes the stick (OpenRAC's own walk's)

// The keys in use, by action: OPENRAC_BIND_NONE for none. Written by the reader (on_frame), read by
// the pad callback; each one whole.
std::array<std::atomic<int>, kActions * kKeysEach> s_keys{};

openrac::Mod* s_mod = nullptr;
bool s_loaded = false;  // the file's keys are in use (load)
std::string s_file;  // "" = no folder: the defaults
fs::file_time_type s_file_time{};
bool s_trace = false;
int s_frames = 0;
std::uint32_t s_last_mask = 0xFFFFFFFFu;  // for the trace: the buttons pressed last report
bool s_last_keys = false;                  // for the trace: the keyboard and mouse in use last report
int s_since_change = 0;                    // for the trace: reports since the keys last changed
constexpr int kReadAfter = 15;             // ...when to log what the game read

// The game's pressure of each action button among the pad's analog values (move/pad.h's numbering:
// Triangle 8 .. R2 15); in the report it is that + 2 (the sticks are bytes 2-5).
int pressure_slot(std::uint32_t button) {
    switch (button) {
        case OMNI_PAD_TRIANGLE: return 8;
        case OMNI_PAD_CIRCLE: return 9;
        case OMNI_PAD_CROSS: return 10;
        case OMNI_PAD_SQUARE: return 11;
        case OMNI_PAD_L1: return 12;
        case OMNI_PAD_R1: return 13;
        case OMNI_PAD_L2: return 14;
        case OMNI_PAD_R2: return 15;
        default: return -1;
    }
}

using mod_files::trim;

// Sets an action's keys from text ("KeyF" or "KeyF, MouseMiddle" or ""). Unknown names are skipped
// and told in the log.
void set_keys(int action, const std::string& text) {
    int n = 0;
    std::stringstream in(text);
    std::string name;
    while (std::getline(in, name, ',')) {
        name = trim(name);
        if (name.empty()) {
            continue;
        }
        const int bind = openrac_bind_from_name(name.c_str());
        if (bind == OPENRAC_BIND_NONE) {
            s_mod->warn("Keyboard bindings: \"" + name + "\" for " + s_actions[action].name
                        + " is no key name; see the list at the top of the file.");
            continue;
        }
        if (n < kKeysEach) {
            s_keys[action * kKeysEach + n++].store(bind);
        }
    }
    for (; n < kKeysEach; ++n) {
        s_keys[action * kKeysEach + n].store(OPENRAC_BIND_NONE);
    }
}

std::string default_text() {
    std::string t =
        "# Omni Controls: keyboard and mouse bindings.\n"
        "#\n"
        "# One action a line: action = key, or two keys: action = key, key. Leave it empty for none.\n"
        "# A saved change works at once in the game. Delete this file to get the defaults back.\n"
        "# Used while the setting \"Keyboard and mouse bindings\" is on and you play with the keyboard\n"
        "# and mouse.\n"
        "#\n"
        "# Key names: KeyA to KeyZ, Digit0 to Digit9, Space, Tab, CapsLock, ShiftLeft, ShiftRight,\n"
        "# ControlLeft, ControlRight, AltLeft, AltRight, Enter, Backspace, F1 to F12, ArrowUp, ArrowDown,\n"
        "# ArrowLeft, ArrowRight, Numpad0 to Numpad9, Comma, Period, Slash, Semicolon, Quote, Minus,\n"
        "# Equal, MouseLeft, MouseRight, MouseMiddle, MouseBack, MouseForward, WheelUp, WheelDown.\n"
        "#\n"
        "# The camera, Select, Start and the weapon number keys stay OpenRAC's own keyboard controls.\n"
        "# While Quick Select is held, OpenRAC's own keys pick on the ring.\n"
        "\n"
        "[keyboard]\n";
    for (int i = 0; i < kActions; ++i) {
        if (i == 0) {
            t += "# The mod's actions\n";
        } else if (i == kFirstGame) {
            t += "# The game's actions\n";
        } else if (i == kFirstMove - 1) {
            t += "# The game's crouch: the same button as Ready, so with Ready on a key it needs none.\n";
        } else if (i == kFirstMove) {
            t += "# Moving (walk: half speed while held)\n";
        }
        t += std::string(s_actions[i].name) + " = " + s_actions[i].keys + "\n";
    }
    return t;
}

// Adds to the file the actions it has no line for (made by an older version), with their defaults,
// so every action shows there.
void add_missing(const std::array<bool, kActions>& seen) {
    std::string lines;
    for (int i = 0; i < kActions; ++i) {
        if (!seen[i]) {
            lines += std::string(s_actions[i].name) + " = " + s_actions[i].keys + "\n";
        }
    }
    if (lines.empty()) {
        return;
    }
    std::ofstream out(fs::u8path(s_file), std::ios::binary | std::ios::app);
    out << "\n# Added by a newer Omni Controls (their defaults)\n" << lines;
    std::error_code e;
    s_file_time = fs::last_write_time(fs::u8path(s_file), e);
}

// Reads the file into s_keys: a line it lacks keeps its action's default (and is added to the
// file). Returns false when it can't be read.
bool read_file() {
    for (int i = 0; i < kActions; ++i) {
        set_keys(i, s_actions[i].keys);
    }
    std::ifstream in(fs::u8path(s_file));
    if (!in) {
        return false;
    }
    std::array<bool, kActions> seen{};
    std::string line;
    bool keyboard = true;  // lines before any [section] count as the keyboard's
    while (std::getline(in, line)) {
        const auto hash = line.find('#');
        line = trim(hash == std::string::npos ? line : line.substr(0, hash));
        if (line.empty()) {
            continue;
        }
        if (line.front() == '[') {
            keyboard = line == "[keyboard]";
            continue;
        }
        const auto eq = line.find('=');
        if (!keyboard || eq == std::string::npos) {
            continue;
        }
        const std::string name = trim(line.substr(0, eq));
        int action = -1;
        // An action's older name in a file written before its rename: "stance" (until 1.2.538) is "ready".
        const std::string known = name == "stance" ? "ready" : name;
        for (int i = 0; i < kActions; ++i) {
            if (known == s_actions[i].name) {
                action = i;
            }
        }
        if (action < 0) {
            s_mod->warn("Keyboard bindings: no action called \"" + name + "\".");
            continue;
        }
        set_keys(action, line.substr(eq + 1));
        seen[action] = true;
    }
    in.close();
    add_missing(seen);
    return true;
}

// The stick report byte the game reads as a push of v: stick_shape::game_byte.
using stick_shape::game_byte;

std::string describe() {
    std::string t;
    for (int i = 0; i < kActions; ++i) {
        std::string keys;
        for (int k = 0; k < kKeysEach; ++k) {
            const int bind = s_keys[i * kKeysEach + k].load();
            if (bind != OPENRAC_BIND_NONE) {
                keys += (keys.empty() ? "" : "/") + std::string(openrac_bind_to_name(bind));
            }
        }
        t += std::string(i == 0 ? "" : ", ") + s_actions[i].name + " " + (keys.empty() ? "none" : keys);
    }
    return t;
}

// Reads the file again when it changed (checked about twice a second).
void watch_file() {
    if (s_file.empty() || ++s_frames < 30) {
        return;
    }
    s_frames = 0;
    std::error_code e;
    const auto time = fs::last_write_time(fs::u8path(s_file), e);
    if (e || time == s_file_time) {
        return;
    }
    s_file_time = time;
    if (read_file()) {
        s_mod->info("Keyboard bindings changed: " + describe());
    }
}

// One of the action's keys is down.
bool action_held(const openrac::Input& in, int action) {
    for (int k = 0; k < kKeysEach; ++k) {
        if (in.held(s_keys[action * kKeysEach + k].load())) {
            return true;
        }
    }
    return false;
}

// None of the eight action buttons is pressed (byte 1, and how hard).
void let_go(std::uint8_t* report, int size) {
    report[1] = 0xFF;
    for (int bit = 0; size >= 18 && bit < 8; ++bit) {
        const int slot = pressure_slot(1u << bit);
        if (slot >= 0) {
            report[slot + 2] = 0;
        }
    }
}

void on_report(int port, std::uint8_t* report, int size) {
    if (port != 0 || size < 2 || tags::has(tags::Tag::ControllerReplay)) {  // (a replay presses the pad: recorder_link)
        return;
    }
    const bool keys = !game::on_controller();
    if (s_trace && keys != s_last_keys) {
        s_mod->info(std::string("Keyboard bindings: ") + (keys ? "the keyboard and mouse are in use" : "a controller is in use"));
    }
    s_last_keys = keys;
    if (!keys) {
        return;
    }
    // Only in play: OpenRAC's own keyboard controls hold the cursor captured there, and let it go in
    // the game's menus, whose keys (Enter, Escape, the arrows) stay theirs.
    const openrac::Input in = s_mod->input();
    // (The vendor's screen counts as a menu whether or not OpenRAC holds the cursor there.)
    const bool vendor = s_mod->loaded_level() >= 0 && game::hero_in_level() && game::scene_mode() == G1_GAME_MODE_VENDOR;
    if (in.overlay() || !in.captured() || s_mod->loaded_level() < 0 || vendor) {
        const std::uint32_t leaves = activate::button(action_held(in, kActivate), false);
        if (activate::held_from_play()) {
            let_go(report, size);
        } else if (leaves != 0 && !in.overlay()) {  // the vendor's screen: its leave button, pressed
            report[1] = static_cast<std::uint8_t>(report[1] & ~leaves);
            const int slot = pressure_slot(leaves);
            if (size >= 18 && slot >= 0) {
                report[slot + 2] = 0xFF;
            }
        }
        return;
    }
    std::uint32_t mask = 0;
    int x = 0;
    int y = 0;
    bool walk = false;
    bool ring = false;      // Quick Select held (its button, pressed by Activate, answers a prompt: no ring then)
    const bool activate_key = action_held(in, kActivate);
    for (int i = 0; i < kActions; ++i) {
        if (!action_held(in, i)) {
            continue;
        }
        switch (s_actions[i].does) {
            case Does::Button:
                mask |= s_actions[i].button;
                ring = ring || s_actions[i].button == G1_BUTTON_QUICK_SELECT;
                break;
            case Does::Activate: break;  // (activate_key)
            case Does::Move: x += s_actions[i].x; y += s_actions[i].y; break;
            case Does::Walk: walk = true; break;
        }
    }
    const std::uint32_t activates = activate::button(activate_key, true);
    mask |= activates;
    // None of the file's keys held: the report stays as OpenRAC made it. OpenRAC counts the keyboard in use from any
    // key, so a debug key (the ] mark) would otherwise let go of every button and the stick the controller holds.
    if (mask == 0 && x == 0 && y == 0 && !walk && !activate_key) {
        return;
    }
    // The movement stick (bytes 4 and 5, extras.cpp reads them too): the file's keys. A full push is
    // each held way to its end, so a diagonal is the stick in its corner, as a square gate or the
    // d-pad gives (the game caps the push at 1, so full speed every way, whatever it makes of the
    // corner). Walk: half a push the same length every way (game_byte). Not while Quick Select is
    // held: the ring is picked with this stick, and OpenRAC's own keys pick there.
    if (size >= 6 && !ring) {
        const float length = std::sqrt(static_cast<float>(x * x + y * y));
        const float push = !walk ? 1.0f : (length > 0.0f ? kWalk / length : 0.0f);
        report[4] = game_byte(static_cast<float>(x) * push);
        report[5] = game_byte(static_cast<float>(y) * push);
    }
    // Byte 1 holds the eight action buttons, 0 = pressed (move/pad.h: the game's bits 0x01..0x80).
    report[1] = static_cast<std::uint8_t>(~mask & 0xFFu);
    // Byte 0 (Select, L3, R3, Start, the d-pad: the game's bits 0x100..0x8000) stays OpenRAC's; the file's keys
    // only add their presses there (Swap side).
    report[0] = static_cast<std::uint8_t>(report[0] & ~(mask >> 8));
    if (size >= 18) {
        for (int bit = 0; bit < 8; ++bit) {
            const std::uint32_t button = 1u << bit;
            const int slot = pressure_slot(button);
            if (slot >= 0) {
                report[slot + 2] = (mask & button) != 0 ? 0xFF : 0x00;
            }
        }
    }
    // Trace: on each change, the buttons and the push.
    const std::uint32_t state = mask | (static_cast<std::uint32_t>(x + 1) << 8) | (static_cast<std::uint32_t>(y + 1) << 12)
                                | (walk ? 1u << 16 : 0u) | (activate_key ? 1u << 17 : 0u);
    if (s_trace && state != s_last_mask) {
        std::string held;
        for (int i = 0; i < kFirstMove; ++i) {
            if ((mask & s_actions[i].button) != 0) {
                held += std::string(held.empty() ? "" : " ") + s_actions[i].name;
            }
        }
        if (activate_key) {
            held += std::string(held.empty() ? "" : " ") + "activate ("
                    + (activates == 0 ? "nothing here" : "the prompt") + ")";
        }
        s_mod->info("Keyboard bindings: buttons " + (held.empty() ? std::string("none") : held) + ", move "
                    + (ring ? std::string("left to the ring") : std::to_string(x) + " across " + std::to_string(y) + " back")
                    + (walk ? " walking" : ""));
        s_since_change = 0;
    }
    s_last_mask = state;
    // Trace: a moment after a change while moving, what the game made of the stick (its own reading,
    // and the push he moves by), to check a diagonal is read as a full push.
    if (s_trace && ++s_since_change == kReadAfter && (x != 0 || y != 0) && !ring) {
        char line[200];
        std::snprintf(line, sizeof line,
                      "Keyboard bindings: sent stick bytes %u %u; the game reads %.2f %.2f, he moves by %.2f (%.2f %.2f)",
                      report[4], report[5], game::peek<float>(game::pad_at(OMNI_PAD_MOVE_STICK)),
                      game::peek<float>(game::pad_at(OMNI_PAD_MOVE_STICK + 4)), game::peek<float>(game::hero_at(OMNI_HERO_STICK)),
                      game::peek<float>(game::hero_at(OMNI_HERO_STICK_X)), game::peek<float>(game::hero_at(OMNI_HERO_STICK_Y)));
        s_mod->info(line);
    }
}

}  // namespace

bool load(openrac::Mod& mod, const Bindings& buttons, bool trace, std::string& why) {
    s_mod = &mod;
    s_trace = trace;
    s_frames = 0;
    s_last_mask = 0xFFFFFFFFu;
    s_last_keys = false;
    s_since_change = 0;
    s_actions[0].button = buttons.strafe;
    s_actions[1].button = buttons.stance;
    s_actions[2].button = buttons.shoot;
    s_actions[3].button = buttons.swap_side;
    if (!mod.has_input() || mod.api().input == nullptr) {
        why = "this OpenRAC has no keyboard and mouse for mods";
        return false;
    }
    if (!mod.has_button_label()) {
        why = "this OpenRAC can't tell the keyboard from a controller (it needs a newer OpenRAC)";
        return false;
    }

    // The file: made with the defaults when there is none.
    const std::string dir = mod.data_dir();
    s_file = dir.empty() ? "" : (fs::u8path(dir) / "bindings.txt").u8string();
    for (int i = 0; i < kActions; ++i) {
        set_keys(i, s_actions[i].keys);
    }
    if (s_file.empty()) {
        mod.warn("Keyboard bindings: OpenRAC gave the mod no folder, so the default keys are used.");
    } else {
        std::error_code e;
        if (!fs::exists(fs::u8path(s_file), e)) {
            std::ofstream out(fs::u8path(s_file), std::ios::binary);
            out << default_text();
            if (!out) {
                mod.warn("Keyboard bindings: couldn't write " + mod_files::for_log(s_file) + "; the default keys are used.");
            }
        }
        s_file_time = fs::last_write_time(fs::u8path(s_file), e);
        if (!read_file()) {
            mod.warn("Keyboard bindings: couldn't read " + mod_files::for_log(s_file) + "; the default keys are used.");
        }
    }
    mod.info("Keyboard bindings from " + (s_file.empty() ? std::string("the defaults") : mod_files::for_log(s_file)) + ": " + describe());

    mod.on_pad([](int port, std::uint8_t* report, int size) { on_report(port, report, size); });
    mod.on_frame([] { watch_file(); });
    s_loaded = true;
    return true;
}

std::string prompt_key() {
    if (!s_loaded || game::on_controller()) {
        return "";
    }
    for (const int action : {kActivate, kQuickSelect}) {
        for (int k = 0; k < kKeysEach; ++k) {
            const int bind = s_keys[action * kKeysEach + k].load();
            if (bind != OPENRAC_BIND_NONE) {
                return prompt_words::key_name(openrac_bind_to_name(bind));
            }
        }
    }
    return "";
}

}  // namespace omni_controls::rac1::key_bindings
