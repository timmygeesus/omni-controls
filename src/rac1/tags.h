// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: tags, the mod's own gameplay states (owner, 1.2.161). A tag is a named fact about
// Ratchet now ("strafing", "in the lock-strafe mode", "sprinting", "in Quick Select"). Any file may
// ask one (tags::has); only its owner answers it, with a function registered at load
// (tags::provide). So a feature asks the state, never a button and never another feature's setting,
// and a feature can be split off, switched off or rebound without touching the ones that ask.
//
// A tag is worked out when asked, by its owner, from the same values as before tags existed: asking
// one gives exactly the answer its owner's own function gives at that moment. A tag no one provides
// (its feature not loaded) is never on.
//
// A new tag: a line in Tag and in k_tag_names (tags.cpp), provided by the one feature that owns it.
#ifndef OMNI_RAC1_TAGS_H
#define OMNI_RAC1_TAGS_H

namespace omni_controls::rac1::tags {

enum class Tag {
    Playing,        // under the player's control: a level, his moby, no cutscene, no vehicle (game.cpp)
    StrafeMode,     // the strafe mode: its button held and its view up (game.cpp in_strafe_mode)
    LockStrafe,     // the lock-strafe mode: the strafe mode with the UYA lock-strafe camera (game.cpp)
    LockStrafeCamera,  // the lock-strafe camera in use, its ease back after the strafe included (game.cpp)
    Strafing,       // this tick moves and turns as the strafe (not where the game moves him) (game.cpp)
    Backpedalling,  // strafing with the stick in his back half (game.cpp)
    Sprinting,      // the R1 sprint's speed is on (game.cpp sprinting)
    SprintMoves,    // the sprint's body movement shows (sprinting, not strafing) (game.cpp)
    R1Moves,        // the R1 action moves him: held, not backpedalling (extras.cpp r1_moves)
    InQuickSelect,  // the Quick Select ring is up (extras.cpp quick_select_busy)
    Count,
};

using Provider = bool (*)();

// Forgets every provider: at the start of the mod's load.
void reset();
// The tag's owner, at load: its answer from now on.
void provide(Tag tag, Provider provider);
// Whether the tag is on now (false if no one provides it).
bool has(Tag tag);
// Its name, for the trace.
const char* name(Tag tag);

}  // namespace omni_controls::rac1::tags

#endif  // OMNI_RAC1_TAGS_H
