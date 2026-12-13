

https://github.com/user-attachments/assets/db59d71b-d442-48fd-a06d-3bffe5f7e0d3

# Omni Controls

An OpenRAC mod for Ratchet & Clank (PS2, PAL and NTSC-U) that makes the first game feel more
responsive and adds the control schemes of the newer games, while keeping it the first game at
heart. Every feature is its own setting, so you can make it your own.

Designed with a controller in mind. It's built around a gamepad's analog sticks and buttons, and hasn't been designed or tested for mouse and keyboard.

## Presets

Pick one in the launcher, then change any setting you like:

- **Vanilla**: the original game, untouched.
- **Vanilla Plus**: the first game's feel improved, with Up Your Arsenal's snappier movement. No
  strafing.
- **Vanilla Plus + Strafe**: adds Up Your Arsenal's L2 strafing and its strafe flips.
- **Modern** (the starting one): adds the lock-strafe camera, crosshairs, R2 to shoot, quick wrench
  throws and the R1 combo button.

## Settings

**Movement**

- **UYA movement**: Up Your Arsenal's running, air control, stick push and air steering.
- **Momentum kept in jumps**: a custom improvement, not from UYA. Ratchet keeps his running speed
  into and out of jumps. It doesn't change the game's challenge, but makes getting around
  substantially more satisfying.
- **More responsive firing**: no camera lock or slow turning while firing (Pyrocitor, Suck Cannon),
  and you can double jump while holding fire.
- **UYA wrench**: Up Your Arsenal's quicker combos and timing.
- **UYA jump height** (testing): UYA's jumps.

**Strafing and camera**

- **UYA strafing (L2)**: hold L2 to strafe as in Up Your Arsenal.
- **UYA strafe flips**: the strafe flip behaviour and animations seen in Up Your Arsenal.
- **UYA lock-strafe camera**: while strafing, the camera locks behind Ratchet and the guns aim up and
  down at the middle of the screen.
- **Crosshairs when strafing**: a crosshair while strafing, with either camera.
- **UYA camera**: Up Your Arsenal's camera feel. Your in-game camera speed and invert options still
  apply.

**Weapons**

- **Target reticles**: the green reticles weapons put on the enemy they lock onto. *Shown* (the
  original), *Hidden* (the weapons still lock on, only the reticles go), or *Off* (no lock-on and no
  reticles: shots go where you aim).
- **R2 shoots**: R2 fires your weapon or uses your gadget.

**Extra features**

- **L2 + Square wrench throw**: inspired by the modern games. While strafing, throw the wrench at the
  crosshair without stopping.
- **R1 button**: *Crouch* (the original), *Pack jump (crouch disabled)* (R1 alone does the pack's
  long or high jump, inspired by the modern games), or *Combo button (crouch disabled)* (R1 + Square
  throws the wrench, R1 + X does the pack's jump, inspired by A Crack in Time's wrench throw and the
  modern titles).

## Tip

Turn off OpenRAC's **Responsive controls** graphics option: with it on, the camera overshoots
slightly when a strafing turn stops.

## Installing

In the OpenRAC launcher's Mods tab, use **Add from a link** with this repository's address, or
**Add a mod** with a downloaded `.zip` from the Releases page.

## Feedback

Omni Controls is updated gradually based on player feedback: open an issue with what you'd like
changed. Turning on **Trace** in the mod's Debug settings writes a detailed log that helps with bug
reports.

## Building

Native OpenRAC mod (C++). `python3 tools/fetch_sdk.py`, then `cmake -B build && cmake --build build`;
`ctest` in `build` runs the tests. Pushing a tag `v<version>` builds and publishes a release.
