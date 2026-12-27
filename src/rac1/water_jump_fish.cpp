// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the fish and the water jump (water_jump_fish.h).
#include "rac1/water_jump_fish.h"

#include <cstdint>
#include <string>

#include "openrac/games/rac1.hpp"
#include "rac1/connect.h"
#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/game_access.h"
#include "rac1/move/air.h"

namespace omni_controls::rac1::water_jump_fish {

namespace {

namespace hp = ::openrac::rac1;
using game::hero_at;
using game::peek;
using game::poke;

bool s_on = false;
bool s_trace = false;
bool s_flight = false;  // he is in a flight that began with the jump out of the water
bool s_told = false;    // (Trace) this flight's line is written

template <class Original>
void on_fish(Original original, std::uint32_t fish) {
    const int st = peek<std::int32_t>(hero_at(OMNI_HERO_STATE));
    s_flight = omni_water_flight(s_flight, st, game::control_mode(), peek<std::int16_t>(hero_at(OMNI_HERO_AIR_FRAMES))) != 0;
    if (!s_flight) {
        s_told = false;
    }
    // Only while it swims about or waits: once it attacks, its update moves him and sets his state itself.
    const int does = game::valid(fish) ? peek<std::uint8_t>(fish + OMNI_MOBY_STATE) : 0;
    if (!s_on || !s_flight || st == G1_STATE_WATER_JUMP || (does != G1_FISH_SWIMS && does != G1_FISH_WAITS)) {
        original(fish);
        return;
    }
    if (s_trace && !s_told) {
        s_told = true;
        game::mod().info("fish: its wait runs on, he jumped out of the water (state " + std::to_string(st) + ")");
    }
    poke<std::int32_t>(hero_at(OMNI_HERO_STATE), G1_STATE_WATER_JUMP);
    original(fish);
    if (peek<std::int32_t>(hero_at(OMNI_HERO_STATE)) == G1_STATE_WATER_JUMP) {
        poke<std::int32_t>(hero_at(OMNI_HERO_STATE), st);
    }
}

}  // namespace

void load(openrac::Mod& mod, bool on, bool trace) {
    s_on = on;
    s_trace = trace;
    if (!connect::first()) {
        return;
    }
    s_flight = false;
    s_told = false;
    try {
        mod.hook<hp::Moby_Sharkigator_Update>([](auto original, std::uint32_t fish) { on_fish(original, fish); });
    } catch (const openrac::Error& e) {
        if (on) {
            mod.warn(std::string("The fish and the water jump: unavailable (") + e.what() + ").");
        }
    }
}

}  // namespace omni_controls::rac1::water_jump_fish
