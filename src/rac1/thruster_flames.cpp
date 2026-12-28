// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the Thruster-Pack's flames in a late double jump (thruster_flames.h).
#include "rac1/thruster_flames.h"

#include <cstdint>
#include <string>

#include "openrac/games/rac1.hpp"
#include "rac1/connect.h"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/data/rac2_numbers.h"
#include "rac1/game_access.h"

namespace omni_controls::rac1::thruster_flames {

namespace {
using namespace game;
namespace hp = openrac::rac1;

bool s_on = false;

// The double jump still has rising to do: its lift is still pushing, or he is going up. (Under the game's usual
// gravity only: on a magnetic walkway "up" is another way, and there the flames are left as they are.)
bool double_jump_rising() {
    if (!hero_in_level() || state() != G1_STATE_DOUBLE_JUMP
        || peek<std::uint8_t>(hero_at(OMNI_HERO_GRAVITY_MODE)) != 0) {
        return false;
    }
    const omni_tick tick = read_tick();
    const bool lifting =
        peek<std::int32_t>(hero_at(OMNI_HERO_STATE_TIMER)) < omni_g1_ticks(G1_DOUBLE_JUMP_LIFT_TICKS, &tick);
    return lifting || peek<float>(hero_at(OMNI_HERO_VELOCITY + 8)) >= G1_JUMP_APEX_SPEED;
}
}  // namespace

void load(openrac::Mod& mod, bool on) {
    s_on = on;
    if (!connect::first()) {
        return;
    }
    try {
        mod.hook<hp::Moby_Class167_Update>([](auto original, std::uint32_t flame) {
            const gaddr mark = hero_at(OMNI_HERO_PAST_APEX);
            const std::int16_t past_top = s_on ? peek<std::int16_t>(mark) : 0;
            if (past_top == 0 || !double_jump_rising()) {
                original(flame);
                return;
            }
            // Hidden from this flame's update alone; the game's own mark back after it, unless the game changed it.
            poke<std::int16_t>(mark, 0);
            original(flame);
            if (peek<std::int16_t>(mark) == 0) {
                poke<std::int16_t>(mark, past_top);
            }
        });
    } catch (const openrac::Error& e) {
        if (on) {
            mod.warn(std::string("Thruster-Pack flames in a late double jump: unavailable (") + e.what() + ").");
        }
    }
}

}  // namespace omni_controls::rac1::thruster_flames
