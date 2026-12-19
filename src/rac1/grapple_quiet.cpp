// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the grapple's rope without its state (grapple_quiet.h).
#include "rac1/grapple_quiet.h"

#include <cstdint>
#include <cstdio>

#include "rac1/data/memory.h"
#include "rac1/data/rac1_numbers.h"
#include "rac1/game_access.h"

namespace omni_controls::rac1::grapple_quiet {

using namespace game;

namespace {

bool s_on = false;
bool s_trace = false;
bool s_pending = false;  // refused this tick: the rope starts at the item update
bool s_shown = false;    // the item is being shown the grapple state
int s_saved = 0;         // ...his own state, put back after
int s_ropes = 0;         // ropes started

void say(const char* text) {
    if (s_trace) {
        mod().info(text);
    }
}

// The item in hand's moby and its own state (G1_ROPE_* for the Swingshot), or -1 with no moby.
int item_moby_state(int* oclass) {
    const gaddr item = peek<std::uint32_t>(hero_at(OMNI_HERO_ITEM_MOBY));
    if (!valid(item)) {
        *oclass = -1;
        return -1;
    }
    *oclass = peek<std::int16_t>(item + OMNI_MOBY_OCLASS);
    return peek<std::uint8_t>(item + OMNI_MOBY_STATE);
}

// Asked the fire state: 0 = leave it to the game (not the Swingshot, or its rope pulling), 1 = refuse and start the
// rope, 2 = refuse only: the rope is already out (the game asks again for a few ticks after the press, its press
// window; 1.2.453's log: refused once, then given the second time).
int decide() {
    int oclass = 0;
    const int rope = item_moby_state(&oclass);
    const int id = peek<std::int32_t>(hero_at(OMNI_HERO_ITEM_ID));
    int r = 0;
    if (id == G1_ITEM_SWINGSHOT) {
        const bool swingshot = rope >= 0 && oclass == G1_CLASS_SWINGSHOT;
        r = !swingshot || rope < G1_ROPE_FLYING ? 1 : rope <= G1_ROPE_TIGHTENING ? 2 : 0;
    }
    char buf[160];
    std::snprintf(buf, sizeof buf, "grapple quiet: asked the fire state, item %d moby class %d state %d: %s", id, oclass,
                  rope, r == 1 ? "refused, the rope starts alone" : r == 2 ? "refused, the rope is out" : "left to the game");
    say(buf);
    return r;
}

}  // namespace

void set_on(bool on, bool trace) {
    s_on = on;
    s_trace = trace;
    s_pending = false;
    s_shown = false;
}

bool refuse() {
    if (!s_on) {
        return false;
    }
    const int r = decide();
    if (r == 1) {
        s_pending = true;
    }
    return r != 0;
}

void before_items() {
    if (!s_pending) {
        return;
    }
    s_pending = false;
    s_saved = state();
    poke<std::int32_t>(hero_at(OMNI_HERO_STATE), G1_STATE_GRAPPLE_FIRED);
    s_shown = true;
}

void after_items() {
    if (!s_shown) {
        return;
    }
    s_shown = false;
    if (state() == G1_STATE_GRAPPLE_FIRED) {
        poke<std::int32_t>(hero_at(OMNI_HERO_STATE), s_saved);
    }
    int oclass = 0;
    const int rope = item_moby_state(&oclass);
    if (rope >= G1_ROPE_FLYING && rope <= G1_ROPE_TIGHTENING) {
        ++s_ropes;
    }
    char buf[120];
    std::snprintf(buf, sizeof buf, "grapple quiet: after the item update, moby class %d state %d (2 = the rope flies), his state %#x",
                  oclass, rope, state());
    say(buf);
}

bool rope_out() {
    int oclass = 0;
    const int rope = item_moby_state(&oclass);
    return oclass == G1_CLASS_SWINGSHOT && rope >= G1_ROPE_FLYING && rope <= G1_ROPE_TIGHTENING;
}

int ropes_started() {
    return s_ropes;
}

}  // namespace omni_controls::rac1::grapple_quiet
