// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "Gold weapon switch (Comma)" (gold_switch.h).
#include "rac1/gold_switch.h"

#include "rac1/connect.h"
#include "rac1/data/memory.h"
#include "rac1/data/weapons.h"
#include "rac1/game_access.h"

namespace omni_controls::rac1::gold_switch {

namespace {
using namespace game;
gaddr s_flags = 0;  // the gold flags, a byte an item
bool s_on = false;  // the setting (its frame callback taken whatever it is, connect.h)

void each_tick() {
    static const int key = openrac::bind_from_name("Comma");
    openrac::Mod& m = mod();
    if (!s_on || m.loaded_level() < 0 || !m.has_input() || m.api().input == nullptr) {
        return;
    }
    const openrac::Input in = m.input();
    if (!in.focused() || in.overlay() || !in.pressed(key)) {
        return;
    }
    const int item = peek<int32_t>(hero_at(OMNI_HERO_ITEM_ID));
    const G1Weapon* w = g1_weapon_by_item(item);
    if (!g1_marked(w, G1_MARK_HAS_GOLD)) {
        m.info(std::string("Gold weapon switch: ") + (w != nullptr ? w->name : "this item") + " has no gold version");
        return;
    }
    const gaddr flag = s_flags + static_cast<std::uint32_t>(item);
    const bool gold = peek<std::uint8_t>(flag) == 0;
    poke<std::uint8_t>(flag, gold ? 1 : 0);
    m.info(std::string("Gold weapon switch: ") + w->name + (gold ? " is gold" : " is normal"));
}
}  // namespace

bool load(openrac::Mod& mod, bool on, const omni_disc& disc, std::string& why) {
    s_on = false;
    s_flags = disc.weapon_gold;
    if (s_flags == 0) {
        if (on) {
            why = " Gold weapon switch: not on this disc yet.";
        }
        return false;
    }
    if (!mod.has_input()) {
        if (on) {
            why = " Gold weapon switch: this OpenRAC has no keyboard for mods.";
        }
        return false;
    }
    if (connect::first()) {
        mod.on_frame([] { each_tick(); });
    }
    s_on = on;
    return on;
}

}  // namespace omni_controls::rac1::gold_switch
