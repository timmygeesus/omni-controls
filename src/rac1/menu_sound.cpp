// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the game's menu sounds, played in play (menu_sound.h).
#include "rac1/menu_sound.h"

#include <cstdint>
#include <cstdio>

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/game_access.h"

namespace omni_controls::rac1::menu_sound {

namespace {
using namespace game;

using SoundCall = std::int32_t (*)(std::int32_t, std::int32_t, std::uint32_t);
SoundCall s_play = nullptr;
bool s_trace = false;
int s_last_slot = -1;  // for the trace: the slot the last sound was booked in

// For the trace: a sound slot's state (7 booked, 1 or 2 playing), its sound id and index, as a line.
void describe(int slot, char* out, std::size_t size) {
    const gaddr slots = disc().sound_slots;
    if (slot < 0 || slots == 0) {
        std::snprintf(out, size, "none");
        return;
    }
    const gaddr s = slots + OMNI_SOUND_SLOT_SIZE * static_cast<std::uint32_t>(slot);
    std::snprintf(out, size, "slot %d state %d, sound id %d, index %d", slot,
                  peek<std::uint8_t>(s + OMNI_SOUND_SLOT_STATE), peek<std::uint16_t>(s + OMNI_SOUND_SLOT_SOUND - 2),
                  peek<std::int16_t>(s + OMNI_SOUND_SLOT_SOUND));
}

// The menus' sound class's header in the level loaded now, or 0 when the level has it not.
gaddr menu_class() {
    const std::uint8_t slot = peek<std::uint8_t>(level_at(disc().class_slots) + G1_CLASS_MENU_SOUNDS);
    return slot == 0xFF ? 0 : peek<std::uint32_t>(level_at(disc().class_headers) + 4u * slot);
}
}  // namespace

bool load(openrac::Mod& mod, bool trace, std::string& why) {
    s_play = nullptr;
    s_trace = trace;
    s_last_slot = -1;
    if (disc().class_slots == 0 || disc().class_headers == 0) {
        why = " (the menu sounds are not known on this disc yet)";
        return false;
    }
    s_play = mod.function<SoundCall>(disc().play_sound);
    if (s_play == nullptr) {
        why = " (no sound call on this disc)";
        return false;
    }
    return true;
}

void play(int which) {
    if (s_play == nullptr || which < 0) {
        return;
    }
    const gaddr moby = peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY));
    const gaddr cls = valid(moby) ? peek<std::uint32_t>(moby + OMNI_MOBY_CLASS) : 0;
    const gaddr menu = menu_class();
    const gaddr sounds = valid(menu) ? peek<std::uint32_t>(menu + OMNI_CLASS_SOUNDS) : 0;
    const int menu_count = valid(menu) ? peek<std::uint8_t>(menu + OMNI_CLASS_SOUND_COUNT) : 0;
    if (!valid(cls) || !valid(sounds) || which >= menu_count) {
        if (s_trace) {
            char line[160];
            std::snprintf(line, sizeof line, "Menu sound %d: not played (hero class %#x, menu class %#x: table %#x, %d sounds)",
                          which, static_cast<unsigned>(cls), static_cast<unsigned>(menu), static_cast<unsigned>(sounds),
                          menu_count);
            mod().info(line);
        }
        return;
    }
    char before[96];
    if (s_trace) {
        describe(s_last_slot, before, sizeof before);
    }
    // The hero's class shown the menus' sound table for this one call, then given its own back.
    const std::uint32_t table = peek<std::uint32_t>(cls + OMNI_CLASS_SOUNDS);
    const std::uint8_t count = peek<std::uint8_t>(cls + OMNI_CLASS_SOUND_COUNT);
    poke<std::uint32_t>(cls + OMNI_CLASS_SOUNDS, sounds);
    poke<std::uint8_t>(cls + OMNI_CLASS_SOUND_COUNT, static_cast<std::uint8_t>(menu_count));
    const int slot = s_play(which, G1_MENU_SOUND_FLAGS, moby);
    poke<std::uint32_t>(cls + OMNI_CLASS_SOUNDS, table);
    poke<std::uint8_t>(cls + OMNI_CLASS_SOUND_COUNT, count);
    if (s_trace) {
        char now[96];
        describe(slot, now, sizeof now);
        char line[320];
        std::snprintf(line, sizeof line,
                      "Menu sound %d: booked %s (menu class %#x: table %#x, %d sounds); the last one's slot is now %s",
                      which, now, static_cast<unsigned>(menu), static_cast<unsigned>(sounds), menu_count, before);
        mod().info(line);
    }
    s_last_slot = slot;
}

namespace {
SoundCall s_menu_play = nullptr;  // the same call, for the menus' own mobys (load_in_menus)
}  // namespace

bool load_in_menus(openrac::Mod& mod) {
    s_menu_play = mod.function<SoundCall>(disc().play_sound);
    return s_menu_play != nullptr;
}

void play_in_menu(int which, std::uint32_t moby) {
    if (s_menu_play != nullptr && which >= 0 && valid(moby)) {
        s_menu_play(which, G1_MENU_SOUND_FLAGS, moby);
    }
}

}  // namespace omni_controls::rac1::menu_sound
