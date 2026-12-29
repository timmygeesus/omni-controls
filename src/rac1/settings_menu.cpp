// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the mod's settings in the game (settings_menu.h).
#include "rac1/settings_menu.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "settings_table.h"

namespace omni_controls::rac1::settings_menu {

namespace {

constexpr const char* kTitle = "Omni Controls";
constexpr std::uint32_t kAboutAction = 1;    // the row that says when changes count
constexpr std::uint32_t kFirstAction = 100;  // the settings' rows: kFirstAction + their place in the table
constexpr int kCount = static_cast<int>(sizeof k_omni_settings / sizeof k_omni_settings[0]);
// A number's steps: the smallest of these that keeps its range within kMostSteps steps.
constexpr int kNiceSteps[] = {1, 2, 5, 10, 20, 25, 50, 100};
constexpr int kMostSteps = 20;
// ...but never coarser than kFineStep while that keeps it within kMostFineSteps (owner, 1.2.717: Crosshair size, 25 to
// 300, went in 20s: "it should be in chunks of 5").
constexpr int kFineStep = 5;
constexpr int kMostFineSteps = 60;

enum Type { kBool = 0, kInt = 1, kChoice = 2 };

openrac::Mod* s_mod = nullptr;
bool s_trace = false;
Live s_live{};
bool s_resync = false;   // the launcher changed the settings: the rows follow at the next tick boundary
bool s_labelled = false; // the rows' "(next start)" marks set (at the first tick boundary: load is over by then)
bool s_waiting = false;  // a change not yet taken (it waits for a quiet moment, game.cpp)
constexpr const char* kNextStart = " (next start)";

bool live(int i) { return s_live.is_live != nullptr && s_live.is_live(k_omni_settings[i].key); }

// A number's steps and their labels (kept: the rows' choices are made from them again on a resync).
struct Steps {
    std::vector<int> values;
    std::vector<std::string> labels;
    std::vector<const char*> pointers;
};
std::vector<Steps> s_steps(kCount);

void make_steps(int i, int current) {
    const OmniSettingInfo& s = k_omni_settings[i];
    const int range = s.max - s.min;
    int step = kNiceSteps[sizeof kNiceSteps / sizeof kNiceSteps[0] - 1];
    for (int nice : kNiceSteps) {
        if (range <= nice * kMostSteps) {
            step = nice;
            break;
        }
    }
    if (step > kFineStep && range <= kFineStep * kMostFineSteps) {
        step = kFineStep;
    }
    std::vector<int> v = {s.min, s.max, s.def, current};
    for (int x = (s.min / step + 1) * step; x < s.max; x += step) {
        v.push_back(x);
    }
    v.erase(std::remove_if(v.begin(), v.end(), [&](int x) { return x < s.min || x > s.max; }), v.end());
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
    Steps& out = s_steps[i];
    out.values = v;
    out.labels.clear();
    for (int x : v) {
        out.labels.push_back(std::to_string(x));
    }
    out.pointers.clear();
    for (const std::string& l : out.labels) {
        out.pointers.push_back(l.c_str());
    }
}

// The place of `value` in a number's steps (the nearest).
std::uint32_t step_index(int i, int value) {
    const std::vector<int>& v = s_steps[i].values;
    std::uint32_t best = 0;
    for (std::uint32_t k = 0; k < v.size(); ++k) {
        if (std::abs(v[k] - value) < std::abs(v[best] - value)) {
            best = k;
        }
    }
    return best;
}

std::uint32_t choice_index(int i, const std::string& value) {
    const OmniSettingInfo& s = k_omni_settings[i];
    for (int k = 0; k < s.choice_count; ++k) {
        if (value == s.choice_values[k]) {
            return static_cast<std::uint32_t>(k);
        }
    }
    return 0;
}

// A row shows the setting's value as the settings have it now.
void show(int i) {
    const OmniSettingInfo& s = k_omni_settings[i];
    const std::uint32_t action = kFirstAction + static_cast<std::uint32_t>(i);
    switch (s.type) {
    case kBool:
        s_mod->menu_switch(action, s_mod->setting<bool>(s.key));
        break;
    case kInt: {
        const int current = s_mod->setting<int>(s.key);
        if (std::find(s_steps[i].values.begin(), s_steps[i].values.end(), current) == s_steps[i].values.end()) {
            make_steps(i, current);  // a value the launcher set between the steps: it gets a step of its own
        }
        s_mod->menu_choice(action, s_steps[i].pointers.data(), static_cast<std::uint32_t>(s_steps[i].pointers.size()),
                           step_index(i, current));
        break;
    }
    case kChoice:
        s_mod->menu_choice(action, s.choice_names, static_cast<std::uint32_t>(s.choice_count),
                           choice_index(i, s_mod->setting<std::string>(s.key)));
        break;
    default:
        break;
    }
}

// A row the player changed: its value into the settings (saved for the launcher and the next start).
void take(int i) {
    const OmniSettingInfo& s = k_omni_settings[i];
    const int at = s_mod->menu_value(kFirstAction + static_cast<std::uint32_t>(i));
    if (at < 0) {
        return;
    }
    bool set = false;
    std::string said;
    switch (s.type) {
    case kBool:
        set = s_mod->set_setting(s.key, at != 0);
        said = at != 0 ? "on" : "off";
        break;
    case kInt:
        if (static_cast<std::size_t>(at) < s_steps[i].values.size()) {
            const int value = s_steps[i].values[static_cast<std::size_t>(at)];
            set = s_mod->set_setting(s.key, value);
            said = std::to_string(value);
        }
        break;
    case kChoice:
        if (at < s.choice_count) {
            set = s_mod->set_setting(s.key, std::string(s.choice_values[at]));
            said = s.choice_names[at];
        }
        break;
    default:
        break;
    }
    s_mod->info(std::string("In-game settings: ") + s.name + " -> " + said
                + (!set ? " (refused)" : live(i) ? " (saved; now)" : " (saved; from the next start)"));
    if (!set) {
        show(i);  // the row goes back to the setting's value
    }
}

// Each row's label: its setting's name, and "(next start)" when a change waits for the next start.
void label_rows() {
    for (int i = 0; i < kCount; ++i) {
        if (!live(i)) {
            s_mod->developer_menu_set_label(kFirstAction + static_cast<std::uint32_t>(i),
                                            (std::string(k_omni_settings[i].name) + kNextStart).c_str());
        }
    }
}

void tick_boundary() {
    if (!s_labelled) {
        s_labelled = true;
        label_rows();
    }
    bool changed = false;
    std::uint32_t action;
    while ((action = s_mod->take_developer_menu_action()) != 0) {
        const int i = static_cast<int>(action) - static_cast<int>(kFirstAction);
        if (i >= 0 && i < kCount) {
            take(i);
            changed = true;
        }
    }
    if (s_resync) {
        s_resync = false;
        changed = true;
        for (int i = 0; i < kCount; ++i) {
            show(i);
        }
        if (s_trace) {
            s_mod->info("In-game settings: the launcher changed the settings; the tab follows");
        }
    }
    if (s_live.poll != nullptr && s_live.poll()) {
        changed = true;  // the developer program's changes (developer_link.h)
    }
    s_waiting = s_waiting || changed;
    if (s_waiting && s_live.changed != nullptr) {
        const bool now = changed;
        s_waiting = !s_live.changed();  // the settings take their new values (at a quiet moment: else next time)
        if (!s_waiting && !now && s_trace) {
            s_mod->info("In-game settings: taken at a quiet moment");
        }
    }
}

}  // namespace

bool load(openrac::Mod& mod, bool trace, const Live& live_settings, std::string& why) {
    s_mod = &mod;
    s_trace = trace;
    s_live = live_settings;
    s_labelled = false;
    s_waiting = false;
    if (!mod.has_developer_menu() || !mod.has_menu_switches() || !mod.has_settings_set() || !mod.has_savestates()
        || mod.api().developer_menu == nullptr || mod.api().on_tick_boundary == nullptr) {  // (a host without them)
        why += " In-game settings: this OpenRAC has no mod tab in its menu.";
        return false;
    }
    const bool about = mod.has_menu_look();
    std::vector<openrac_developer_menu_item> items;
    if (about) {
        items.push_back({"Changes count at once, except rows marked (next start)", nullptr, kAboutAction, "About"});
    }
    for (int i = 0; i < kCount; ++i) {
        const OmniSettingInfo& s = k_omni_settings[i];
        items.push_back({s.name, nullptr, kFirstAction + static_cast<std::uint32_t>(i), s.section});
        if (s.type == kInt) {
            make_steps(i, mod.setting<int>(s.key));
        }
    }
    if (!mod.developer_menu(kTitle, items.data(), static_cast<std::uint32_t>(items.size()))) {
        why += " In-game settings: OpenRAC refused the tab.";
        return false;
    }
    if (about) {
        mod.menu_look(kAboutAction, OPENRAC_DEVELOPER_MENU_INFO);
    }
    for (int i = 0; i < kCount; ++i) {
        show(i);
    }
    mod.on_tick_boundary([](std::uint32_t) { tick_boundary(); });
    try {
        mod.on_settings([] { s_resync = true; });
    } catch (const openrac::Error&) {
        // The launcher's changes while the game runs: the rows keep the start's values.
    }
    if (trace) {
        mod.info("In-game settings: the Omni Controls tab has " + std::to_string(kCount) + " settings");
    }
    return true;
}

}  // namespace omni_controls::rac1::settings_menu
