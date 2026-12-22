// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: "A fired shot keeps its target" (owner 2026-12-19; docs-archive/SHOT-KEEPS-TARGET.md). One rule for
// the weapons on the kept-shot table (data/weapons.h k_g1_kept_shots; step 1: the Devastator). While the homing rule
// is in force (lock_cam::homing_rule_on: strafing, crosshair targeting), a shot fired with a green marker on an enemy
// keeps that enemy until it dies or the shot ends:
// - Fired at it: a weapon whose own pick takes the nearest enemy it finds (the line's hides_others) is shown only the
//   marked enemy during the item update (the others' aim-target flag, moby +0x34 0x1000, hidden and put back), so the
//   game itself aims the shot at it.
// - Its target: written into the shot each tick while the enemy lives.
// - It flies through other enemies: before the shot's own update, every other enemy is marked as already tested by
//   the next collision query (OMNI_MOBY_QUERY_MARK), which is the shot's contact test; it still hits the level,
//   objects that aren't enemies, and its target. Only where the disc's coll_result is known (PAL).
// - Its marker turns red: on the enemy while a shot fired at it flies, never green (it is still the lock). Drawn
//   through world_markers, in its weapon's own reticle picture.
// The mod's own shots (the Modified Suck Cannon's, 1.2.545) keep their target in their own module and join the rest of
// the rule here: their red reticle and flown_at (note_own_shot), flying through other enemies (passes).
// - Trace: each shot's target every tick, and what it hit.
#ifndef OMNI_RAC1_KEEPS_TARGET_H
#define OMNI_RAC1_KEEPS_TARGET_H

#include <string>

#include "openrac/mod.hpp"

namespace omni_controls::rac1::keeps_target {

// During load, after world_markers::load: takes the shots' update hooks. False (and `why` says so) when none could be
// taken; the parts this disc or OpenRAC lacks (flying through, the red marker) are named in `why`.
// `on`: the setting. The hook is taken at the start whatever it is (connect.h); called again when a setting changes
// while playing. Returns whether it is on.
bool load(openrac::Mod& mod, bool on, bool trace, std::string& why);
// A kept shot flying, or one just fired (a setting change waits for none: game.cpp's quiet moment).
bool busy();

// Around the hero's item update (game.cpp's Hero_UpdateEquippedItems hook): before it, after lock_cam::aim_begin;
// after it, before lock_cam::aim_end.
void before_items();
void after_items();

// After the level's tick, before world_markers::after_level_tick: forgets the shots that ended and adds the red markers
// (every tick, whatever the settings: the mod's own shots report whatever the Devastator's setting).
void after_level_tick();

// Whether a kept shot still flies at this enemy: its marker stays red, never green, until the shot ends
// (lock_cam::weapon_marker asks it; owner 1.2.506). A game shot on the table, or one of the mod's own (note_own_shot).
bool flown_at(openrac::gaddr enemy);

// The mod's own shots (projectile.h; the Modified Suck Cannon's, 1.2.545) join the rule: each tick, after the level's
// tick and before after_level_tick, each one in flight at a target reports it (`item`: its weapon, for the red
// reticle's look). Its target then shows red (in its weapon's look) and counts for flown_at until the next tick's end.
// Whatever the Devastator's setting.
void note_own_shot(int item, openrac::gaddr target);

// Whether a shot kept on `target` passes through `o` (flies on as if it weren't there): any other enemy (by its
// class's kind, alive or not). Objects that aren't enemies, the level and the target still stop it. The one answer
// for every kept shot: the Devastator's missiles (their contact query) and the mod's own (the Suck Cannon's skip).
bool passes(openrac::gaddr target, openrac::gaddr o);

// The ] mark (Trace): the shots flying and their targets.
void trace_mark();

}  // namespace omni_controls::rac1::keeps_target

#endif  // OMNI_RAC1_KEEPS_TARGET_H
