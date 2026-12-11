# Modding notes: what Omni Controls learned about Ratchet & Clank

Omni Controls changes how the first Ratchet & Clank (rac1, PAL v2.00 and NTSC-U v1.00) controls
on OpenRAC. Getting there meant working out a lot about how the game runs inside. This file
collects that knowledge so other mods don't have to rediscover it. Each point says where in this
mod's code to look for a working example.

Addresses and offsets are in `src/rac1/data/` (`addresses.h` per disc, `memory.h` for structure
offsets). States and numbers are in `rac1_numbers.h`. The rac1, rac2 and rac3 decompilations are
the original sources for most of it.

---

## 1. The order things happen in a tick

Knowing this order is most of the battle. A change made at the wrong moment either does nothing or
gets overwritten.

1. **Pad report** (`Pad_ProcessReport`): the controller is read into the pad struct, including
   the press history.
2. **Animation advance** (`Hero_AdvanceAnimation`): Ratchet's animation steps forward.
3. **Hero update** (`Hero_Update`), which contains, in order:
   1. **Motion input** (`Hero_UpdateMotionInput`): the state machine works out turning
      (`Hero_TurnToHeading`), speed (`Hero_ApproachSpeed`) and velocity
      (`Hero_SetPlanarVelocity`).
   2. **Transitions**: the game decides the next state (jump, swing, stop...). The item input
      runs first in here.
   3. **Equipped items** (`Hero_UpdateEquippedItems`): weapons fire and aim.
   4. **Movement** (`Hero_UpdateMovement`, with `Hero_SteerPlanarVelocity`).
4. **Follow camera** (`FollowCamera_ApplyOverrides`).
5. **End of the level's tick** (`Level_UpdatePlay`): the last chance before the picture is drawn.

Example: `on_hero_motion()` in `game.cpp` does its "before" work, calls the original, then sets up
edits for the transitions that run right after.

## 2. Techniques that work

### Nudge the game's own code; don't replace it
The safest way to change a decision (when to stop, jump, chain a swing) is to work out what you
want, then **show the game's own code the inputs that make it choose that**. Examples: a slightly
lower speed so it stops without skidding, or a different animation frame so the next swing chains
sooner. Then **put those values back at the start of the next tick**.

- The game keeps all its side effects (sounds, animations, other mods' hooks).
- Put a value back only if the game hasn't overwritten it since.
- Examples: `tick_edit()` and `undo_hero_edits()` in `game.cpp`; the wrench timing in
  `move/wrench.h` ("what UYA would do" vs "what the game is about to do").

### Never call a hook's original outside its own replacement
Keeping the "original" function pointer and calling it from a different hook crashed the game.
To make the game do something, set up the conditions and let its own code do it.

### Hide a flag only around the exact code that reads it
Hiding "firing" for 30 ticks to allow a double jump stopped the Blaster's bullets. The version that
works hides it after motion input, before the transitions, and puts it back at the start of
equipped items. That's one tick and one reader. See `fire_jump_hide` / `fire_jump_restore` in
`extras.cpp`.

### The press history is a ring you can edit
The pad keeps the last 30 polls of presses in a ring (`OMNI_PAD_HIST_*` in `memory.h`). The game
asks "was X pressed in the last N polls?" when deciding jumps and swings. You can:

- **add a press** to a recent poll, to make the game act on it (remembering Square longer);
- **hide a press**, to stop the game acting on it.

Undo both before the next poll. See `ring_press`, `ring_hide`, `polls_since_press` and
`undo_pad_edits` in `game.cpp`.

### Taking a button away from the game, but not from the menus
The pad has several copies of the buttons: held, pressed, released, the raw ones, the latched one.
The hero code reads those. Menus read separate unmasked copies. Clearing a button from the hero's
copies (and the newest poll of the history, and its analog pressure) frees it for your mod while
menus still work. See `on_pad_report` in `game.cpp`.

### Remapping a button must cover every mode that reads it
Making R2 act as Circle (fire) only in on-foot modes broke the Swingshot. Items also read the fire
button while grappling (control mode 0xD), swinging (0xE) and grinding (0xF). See `r2_fire` in
`game.cpp`.

## 3. Timing and PAL

- The game runs per **tick**. On PAL it stretches tick counts and scales speeds by the frame time.
  `g_frame_time`, `g_frame_time_sq`, `g_frame_scale_sq` and `frame_scale` are all in
  `addresses.h`.
- Until a level has set them, those values can be zero, so fall back to NTSC's. See `read_tick()`.
- Going Commando's numbers are per 60 Hz tick, and rac3's PAL numbers are per 50 Hz tick. Convert
  with the helpers in `rac2_numbers.h` (`g2_speed`, `g2_spring`, `omni_g2_ticks`...).
- Compile with `-ffp-contract=off` so float maths matches the game's.

## 4. States and control modes

- `hero state` (`+0x2084`) is the fine-grained state; `control mode` (`+0x208C`) is the broad
  one (standing, running, jumping, attacking...). `rac1_numbers.h` lists the useful values.
- "On foot" means control modes 0, 1, 2, 4, 5, 6, 8 and 0xC (`on_foot_mode()`).
- In play: a level is loaded, the hero moby exists, no cutscene (`cinematic_mode`), not in a
  vehicle. See `playing()`.
- Double jump: the game refuses it while a weapon's firing animation runs, and falls through to
  the heli-glide instead.

## 5. Camera

- **Follow camera**: its stick turn speed is a gain the game sets each update; change it after
  the overrides (`set_camera_turn_speed`).
- Strafing camera: the game's own strafe-like state (0x81) asks the camera for "no orbit clamp",
  "slide" and a gentle side spring. Calling the same three functions gives the same camera
  (`strafe_camera_requests`).
- **The game builds its picture inside its camera update.** Writing your own view into the game's
  camera record lagged badly. Overriding with OpenRAC's `camera_set`, then syncing the game's state
  afterwards, worked (`lock_cam.cpp` and `held_aim_*` in `game.cpp`).
- `camera_set` refuses rows that aren't exactly at right angles. Build the rows from yaw and pitch;
  never blend the rows themselves.
- A camera "bounce" when a turn stops can be OpenRAC's own *Responsive controls* graphics option,
  not your mod.

## 6. Weapons and aiming

- Guns subtract half the ground's slope from their aim, which pulls shots off a crosshair on
  slopes. Zero the ground pitch (`+0x2E4`) for the equipped-items update only.
- To aim guns somewhere else, tilt the hero's basis rows (`+0x640`) for the items update only,
  then put them back (`aim_begin` / `aim_end` in `lock_cam.cpp`).
- Target markers (green crosshairs) go through a draw queue (`reticle_queue`, 0x30 bytes per
  entry, count at `+0xC0`). You can remove entries after the level's tick. Auto-aim itself is the
  weapons' own target pick functions (`Weapon_Blaster_PickTarget` etc.). See `lock_cam.cpp` and
  the end of `load()`.

- **One aiming rule for every weapon** (`crosshair_point` in `lock_cam.cpp`). Draw the line from the
  camera through the screen centre, and start looking only from the character's distance, so
  nothing between the camera and him counts. Take the first thing hit within the weapon's range
  (the wrench ~8 units, guns 80), or the point on the line at that range. Fire from the hand or gun
  straight at it. There are no special cases, and it's consistent on the ground, in the air and on
  ledges.

- **Items in Ratchet's hand update inside his item update**, not with the other objects:
  `hero_update_items` calls each item's own update function, the thrown wrench's flight included.
  OpenRAC's per-object update hook never sees them; to change how the flying wrench behaves, wrap
  `Hero_UpdateEquippedItems` (see `wrench_ghost.cpp`).

## 7. Animation and the skeleton

- Each moby's animation is a sequence of keys. Every key's first float is its playback rate.
  Sound triggers follow the keys (place in the high 16 bits, sound id in the low 16). Ratchet's
  walk and run are sequences 3 and 4.
- **Playing an animation backwards** (walking backwards while strafing): step the moby's frame and
  time back yourself, play any sound trigger you cross, then let the game's advance run with an
  animation speed of 0. See `backpedal()`.
- **Per-bone yaw springs** (`pose_table`, 0xB0 bytes per record: hips record 0, upper body
  record 1) let you twist the hips and body separately (`twist()` / `untwist()`).
- The animation frame numbers in the game's own checks are not always key indices. Check in a log
  before relying on them.
- Turning a joint turns everything below it. Changing the gun arm or torso moves where the gun
  points.

## 8. Building and releasing an OpenRAC mod

- **Windows:** link MinGW statically (`-static -static-libgcc -static-libstdc++`, see
  `mingw.cmake`), or the DLL fails to load with "module could not be found". Check with
  `objdump -p` that it only needs `KERNEL32.dll` and `msvcrt.dll`.
- **Launcher:** the manifest's `presets` show as buttons at the top, settings can be grouped with
  `section`, and `conflicts` warns about mods that change the same thing. See
  `openrac-mod.json`.
- **Every hook** must be listed in the manifest's `hooks`. `tests/manifest_check.py` checks this
  against the code.
- **Debug logging:** a trace setting that writes one line per tick (state, stick, speeds, what the
  mod decided) made almost every bug in this mod quick to find. `trace_line()` in `game.cpp` is a
  template.

- **Seeing what the mod sees:** the Debug toggles *Aim laser* and *Info panel* draw over the game
  with OpenRAC's overlay: `project()` turns a point in the level into a spot on screen, and a
  "line" is just dots sampled along it. See `src/rac1/debug_view.cpp`: it only reads what the
  rest of the mod recorded, so it can't change the game.

## 9. Testing without the game

- **Keep decisions as pure functions** (numbers in, numbers out). They can then be tested on
  their own: `src/rac1/move/` plus `tests/golden/`.
- **Load the built mod into a stand-in game.** Play seeded random ticks through every hook,
  record everything it does, and compare against a recording from a version that was play-tested.
  Any change in behaviour shows up instantly, down to a single number. See `tests/sim/hook_sim.c`:
  it's a self-contained fake OpenRAC host you can copy for your own mod.
