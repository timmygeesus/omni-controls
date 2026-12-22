// SPDX-License-Identifier: GPL-3.0-or-later
//
// "R.Y.N.O. fires only at what you see" (ryno_front_targets, owner 2026-12-18). The R.Y.N.O. fires a salvo of
// G1_RYNO_SALVO_SIZE missiles. Missile 1 goes at its aim target, the enemy with the green marker; the game picks each
// later missile's target with a far wider search: any enemy within G1_RYNO_SALVO_REACH, in any direction, on screen
// or not (data/weapons.h, the R.Y.N.O.'s picks). With this on, each later missile's target follows the aim target's
// own rule instead: an enemy drawn last frame, within G1_RYNO_AIM_ANGLE of the view and G1_RYNO_AIM_REACH, so no
// missile goes behind him or off screen. The game's own pick is steered (its arguments), not replaced. With no new
// enemy in view the game does as ever: a missile goes at one the salvo has already, or straight.
//
// "R.Y.N.O. marks every target" (ryno_mark_targets, step 3 of docs-archive/RYNO.md): while the game shows its green
// marker on the aim target, one more on each enemy the salvo's later missiles would go at now. The list is the
// game's own pick asked again and again, each time with the targets already listed kept out (the same way, and with
// the same rule, as the later missiles' own picks above), so the markers show what a salvo fired now would hit.
// They are drawn with the overlay (world_markers.h), the game's own reticle picture from the player's texture pack,
// sized and coloured as the game's own marker, which stays on the aim target (drawn the same way with "Green
// markers stay on their enemies").
//
// "R.Y.N.O. locks on when you fire" (ryno_marks_while_firing, owner 2026-12-18; needs the marks; 1.2.463 kept the
// markers only): the salvo goes only at the enemies marked when it fired (the list made just before), each in turn,
// then again at those already fired at (the game's own fallback); no new enemy is taken while it fires. Through the
// salvo and the second's wait after it (the game shows no marker then) the locked enemies keep their markers, red,
// each until it dies. When the R.Y.N.O. is ready again the green markers come back.
#ifndef OMNI_RAC1_RYNO_H
#define OMNI_RAC1_RYNO_H

#include <string>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::ryno {

// Takes the R.Y.N.O.'s target pick. False when refused; `why` says so. With trace, each missile's target goes to
// the log, with what the game's own pick would have chosen. Marks need world_markers loaded first (no marks, and a
// line in `why`, without its R.Y.N.O. picture). `hold`: "Locks on when you fire" (with the marks). `beep`: "R.Y.N.O.
// marker beep" (with the marks): the menus' cursor beep (menu_sound.h) each tick an enemy gets a green marker it
// didn't have the tick before. `sight`: "R.Y.N.O. locks on round the crosshair": every pick (the aim target,
// the marks, a later missile's) is the lock-on cone's (lock_cam::cone_enemies) in place of the game's own.
// The hook is taken at the start whatever the settings (connect.h); called again when a setting changes while
// playing. `on`: the setting; `none`: Target reticles Off (the pick finds nothing, whatever `on`). Returns whether
// it is on.
bool load(openrac::Mod& mod, bool on, bool none, bool trace, bool marks, bool hold, bool beep, bool sight,
          std::string& why);

// For the trace's mark (the ] key): each enemy on the R.Y.N.O.'s list, where it is from the view's middle, whether
// it is in the lock-on cone now and whether the game draws it.
void trace_mark();

// After the level's tick, before world_markers::after_level_tick: this tick's markers, on the targets the aim pick
// listed this tick, while the game's own R.Y.N.O. marker is up (none else).
void after_level_tick();

}  // namespace omni_controls::rac1::ryno

#endif  // OMNI_RAC1_RYNO_H
