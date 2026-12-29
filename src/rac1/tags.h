// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: tags, the mod's own gameplay states (owner, 1.2.161). A tag is a named fact about
// Ratchet now ("strafing", "in the passive camera", "sprinting", "in Quick Select"). Any file may
// ask one (tags::has); only its owner answers it, with a function registered at load
// (tags::provide). So a feature asks the state, never a button and never another feature's setting,
// and a feature can be split off, switched off or rebound without touching the ones that ask.
//
// A tag is worked out when asked, by its owner, from the same values as before tags existed: asking
// one gives exactly the answer its owner's own function gives at that moment. A tag no one provides
// (its feature not loaded) is never on.
//
// A new tag: a line in Tag, provided by the one feature that owns it.
//
// The three blocks (owner, 1.2.306, 1.2.309): how Ratchet moves, which camera is on and how he aims
// are separate questions, so a feature asks the one it needs. Movement: StrafingMode (and, tick by
// tick, Strafing). Camera: PassiveCamera (and PassiveCameraShown). Aiming: Aiming. When each is on is
// modes.h's rules (game.cpp opt.modes).
#ifndef OMNI_RAC1_TAGS_H
#define OMNI_RAC1_TAGS_H

namespace omni_controls::rac1::tags {

enum class Tag {
    Playing,        // under the player's control: a level, his moby, no cutscene, no vehicle (game.cpp)
    OnFoot,         // playing, on foot (or knocked back by a hit), not the game's own strafe-like state
                    // 0x81: where the mod's strafe may take its button (game.cpp)
    // Movement
    StrafingMode, // strafing mode is on: he faces the camera's way and the stick moves him
                    // relative to it (also through a long jump or a hit, where the game moves him) (game.cpp)
    // Camera
    PassiveCamera,      // the passive camera is the camera (game.cpp)
    PassiveCameraShown, // the passive camera is on screen, its ease back to the Active Camera (Vanilla) included (game.cpp)
    // Aiming
    Aiming,         // the crosshair, guns at the screen's middle, targeting, the homing rule; only in the
                    // passive camera (game.cpp)
    // Movement, tick by tick
    Strafing,       // this tick moves and turns as the strafe (not where the game moves him) (game.cpp)
    Backpedalling,  // strafing with the stick in his back half (game.cpp)
    FlipOnLanding,  // a Jump taken on a landing tick now is a strafe flip: strafing, stick pushed, not forward (game.cpp)
    Sprinting,      // the Stance sprint's speed is on (game.cpp sprinting)
    SprintMoves,    // Ready shows the Sprint animation: running with Ready held, not strafing (game.cpp)
    StanceMoves,        // the Stance action moves him: held, not backpedalling (extras.cpp stance_moves)
    InQuickSelect,  // the Quick Select ring is up (extras.cpp quick_select_busy)
    // Debug
    ControllerReplay,  // the recorder's controller replay presses the pad: the real one is ignored (recorder_link.cpp)
    Count,
};

using Provider = bool (*)();

// Forgets every provider: at the start of the mod's load.
void reset();
// The tag's owner, at load: its answer from now on.
void provide(Tag tag, Provider provider);
// Whether the tag is on now (false if no one provides it).
bool has(Tag tag);

}  // namespace omni_controls::rac1::tags

#endif  // OMNI_RAC1_TAGS_H
