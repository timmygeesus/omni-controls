# Omni Controls

An OpenRAC mod for Ratchet & Clank (PS2, PAL and NTSC-U) that makes the first game feel more
responsive and adds the control schemes of the newer games, while keeping it the first game at
heart. Every feature is its own setting, so you can make it your own.

Designed with a controller in mind. It's built around a gamepad's analog sticks and buttons, and
hasn't been designed or tested for mouse and keyboard.

## Presets

- **Vanilla Plus**: the original game made responsive. Up Your Arsenal's movement, jumps, wrench
  and camera, L2 strafing and strafe flips, momentum kept in jumps and quicker weapons, with nothing new added on top.
- **Modern** (the starting one): Vanilla Plus, plus the lock strafe camera, crosshairs, R2 to shoot,
  quick wrench throws, the R1 combo button and sprint, and the modified Bomb Glove and Suck Cannon.

Change any setting you like from either.

## Settings

**Vanilla Plus**

- **UYA movement**: Up Your Arsenal's running, air control, stick push and air steering.
- **UYA jump height**: Up Your Arsenal's jumps. *Off*, *From the start*, or *After the Heli-Pack*
  (the default: the original jumps until you unlock the Heli-Pack).
- **UYA wrench**: Up Your Arsenal's quicker combos and timing.
- **UYA camera**: Up Your Arsenal's camera feel. Your in-game camera speed and invert options still
  apply.
- **Strafing (L2)**: hold L2 to strafe as in Up Your Arsenal, with the normal camera.
- **UYA strafe flips**: the strafe flip behaviour and animations seen in Up Your Arsenal.
- **Momentum kept in jumps**: a custom improvement, not from UYA. Ratchet keeps his running speed
  into and out of jumps. It doesn't change the game's challenge, but makes getting around
  substantially more satisfying.
- **More responsive firing**: no camera lock or slow turning while firing (Pyrocitor, Suck Cannon),
  and you can double jump while holding fire.
- **Gloves throw instantly**: the Bomb, Mine, Decoy and Doom gloves let go the moment you press fire.
- **Bomb Glove: no vanilla auto-aim**: the Bomb Glove no longer turns to a nearby enemy on its own;
  it throws where Ratchet faces.
- **Quick Select Time Freeze**: holding Triangle stops the world while you choose.
- **Fixes to the original game**: no sideways camera sweep during Classic hyperstrikes, the glove
  throw sound plays once, and an empty glove clicks once per press.

**Modern**

- **Lock strafe camera**: while strafing, the camera locks behind Ratchet and the guns aim up and
  down at the middle of the screen.
- **Crosshairs when strafing**: a crosshair while strafing, with either camera; it can grow in and
  turn red on enemies.
- **Target reticles**: the green reticles weapons put on the enemy they lock onto. *Shown* (the
  original), *Hidden* (the weapons still lock on, only the reticles go), or *Off* (no lock-on and no
  reticles: shots go where you aim).
- **Auto-aim on the crosshair's enemy**: in the lock strafe camera, weapons lock onto the enemy your
  crosshair is on.
- **R2 shoots**: R2 fires your weapon or uses your gadget.
- **L2 + Square wrench throw**: inspired by the modern games. While strafing, throw the wrench at the
  crosshair without stopping.
- **R1 button**: *Crouch* (the original), *Pack jump (crouch disabled)* (R1 alone does the pack's
  long or high jump, inspired by the modern games), or *Combo button (crouch disabled)* (R1 + Square
  throws the wrench, R1 + X does the pack's jump, inspired by A Crack in Time's wrench throw and the
  modern titles).
- **R1 sprint**: hold R1 while running to run faster.
- **Gloves aim with the aim camera**, **Modified Bomb Glove**, **Modified Suck Cannon**, **Suck
  Cannon pulls where the camera looks**: the gloves and the Suck Cannon aim where you look in the
  lock strafe camera.

## Tip

Turn off OpenRAC's **Responsive controls** graphics option: with it on, the camera overshoots
slightly when a strafing turn stops.

## Installing

In the OpenRAC launcher's Mods tab, use **Add from a link** with this repository's address, or
**Add a mod** with a downloaded `.zip` from the Releases page.

## Feedback

Omni Controls is updated gradually based on player feedback: open an issue with what you'd like
changed. OpenRAC's own log helps with bug reports.

## How the code is organised

Written to be read: if you're making your own OpenRAC mod, feel free to borrow the structure.
**[MODDING_NOTES.md](MODDING_NOTES.md)** collects what this mod worked out about how the game runs inside
(tick order, safe ways to change the game's decisions, the controller, camera, weapons, animation).

- **`src/rac1/move/`**: the movement *decisions* (running, air control, strafing, camera, wrench timing) as
  plain functions. They take numbers in and give numbers back, with no game memory involved, so they
  can be tested on their own.
- **`src/rac1/game.cpp`**: the connection to the game. Each hook reads Ratchet's state from memory,
  asks a `move/` function what Up Your Arsenal would do, and writes the answer back, or nudges the
  game's own code into making that choice.
- **`src/rac1/data/`**: where things are in memory (`addresses.h`, `memory.h`) and each game's own
  numbers (`rac1_numbers.h` for this game, `rac2_numbers.h` for Going Commando / UYA).
- **`src/rac1/extras.cpp`, `lock_cam.cpp`, `throw_swing.cpp`**: the extra features (R1 button,
  L2 + Square throw, the lock-strafe camera and crosshairs, target reticles).
- **Setting groups**: one launcher toggle can switch on several internal switches; the block marked
  `==== Setting groups ====` in `game.cpp` shows each one, so a group can be split again.
- **`tests/`**: `golden/` records every decision's output, `sim/` runs the built mod in a stand-in
  game and records everything it does, and `manifest_check.py` checks the launcher settings match
  the code. If any behaviour changes, a test says exactly where.

## Building

Native OpenRAC mod (C++). `python3 tools/fetch_sdk.py`, then `cmake -B build && cmake --build build`;
`ctest` in `build` runs the tests. That is the development build, with every setting (testing and
debug ones too); `cmake -B build-release -DOMNI_RELEASE=ON` makes the release build players get.

## Credits and forks

Omni Controls is free and open source under the GPL-3.0 license (see `LICENSE`). You are welcome
to learn from it, fork it or build on it. If you do, please credit Omni Controls and link back to
this repository. Thank you!
