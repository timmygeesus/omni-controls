// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: when each of the mod's three blocks is on (owner, 1.2.309; docs-archive/MODES.md).
//
//   Movement: strafing mode (he faces the camera's way, the stick moves him relative to it); else
//             platformer mode (the game's: he runs any way).
//   Camera:   the passive camera (once the lock-strafe camera; the other is the Active Camera (Vanilla)).
//   Aiming:   the crosshair, and the guns aiming at the screen's middle. Needs the passive camera.
//
// Each block has an "on when" rule: never, while the Strafe action is held, or always. A way to play
// is one set of rules (ModeRules); a setting that lets players choose one only picks a set, and
// nothing that asks a block changes. Whether a block may work at all right now (on foot, the classic
// camera, gravity) is a separate question (game.cpp modes_can_work), and whether its feature is on at
// all is its setting.
//
// Pure: no game memory, so any file may use it.
#ifndef OMNI_RAC1_MODES_H
#define OMNI_RAC1_MODES_H

namespace omni_controls::rac1::modes {

enum class OnWhen {
    Never,
    StrafeHeld,  // while the Strafe action is held (any button or key bound to it)
    Always,
};

struct ModeRules {
    OnWhen movement;
    OnWhen camera;
    OnWhen aiming;
};

// The rules from the player's choices (owner, 1.2.314; 1.2.375): "Strafing" says when he is in strafing
// mode (Off = Never, Hold and Toggle = StrafeHeld (Toggle holds the button for him: strafe_toggle.cpp),
// Always). "Camera" Modern or Passive (`mods_camera`) keeps the mod's camera on always; Classic shows it
// only for the "Aim camera" (`aim_camera`), which comes with strafing mode. The aiming rule follows
// strafing mode either way (the Strafe wrench throw asks it); aiming itself shows only with the Aim
// camera on (game.cpp in_aiming).
constexpr ModeRules rules_for(OnWhen strafing, bool mods_camera, bool aim_camera) {
    return {strafing, mods_camera ? OnWhen::Always : aim_camera ? strafing : OnWhen::Never, strafing};
}

// Today's ways to play, the presets': the Active Camera (Vanilla), holding Strafe gives strafing mode (with the
// passive camera and the crosshair, if the Camera choice has the passive camera).
constexpr ModeRules k_strafe_held = rules_for(OnWhen::StrafeHeld, false, true);

// Whether a rule asks for its block now.
constexpr bool asked(OnWhen when, bool strafe_held) {
    return when == OnWhen::Always || (when == OnWhen::StrafeHeld && strafe_held);
}

// Whether a rule asks for its block now and has since `tick` (the button down by then): an "always"
// block has been on before any press.
constexpr bool asked_since(OnWhen when, bool strafe_held, int strafe_down, int tick) {
    return when == OnWhen::Always || (asked(when, strafe_held) && strafe_down <= tick);
}

}  // namespace omni_controls::rac1::modes

#endif  // OMNI_RAC1_MODES_H
