# Omni Controls

An OpenRAC mod for Ratchet & Clank (PS2, PAL and NTSC-U) that brings the first game's controls closer to
the later games, while keeping it the first game at heart. Almost every feature has its own setting: keep
what you like, turn off the rest. A few small things have no setting and always apply: see
[What stays on](#what-stays-on).

Made for a controller; keyboard and mouse work too, with their own key bindings.

## What it adds

**Movement**

- UYA's running, turning and stopping, steering in the air, jumps that leave the ground at once, and UYA's
  quicker crouch and crouch throw.
- UYA's jump heights: full height from a running tap, a stronger double jump (from the start, or once you
  have the Heli-Pack).
- Your running speed carries into and out of jumps.
- UYA's jump out of the water, with a double jump and a glide.
- Steering left and right in the packs' long jumps (its own setting, in degrees; 0 off).
- UYA's quicker wrench combos, with the same damage, and a hyper-strike out of the packs' long jumps.

**Strafing and aiming**

- UYA-style strafing (hold, toggle or always), with optional strafe flips.
- An aim camera behind Ratchet, centred or over the shoulder, with crosshairs that turn red on enemies
  and fade when out of ammo, also for the weapons with no crosshair of their own.
- A second fire button, and full movement while firing.

**Camera**

- Vanilla, UYA, Modern (a free camera that follows your running) or Passive (it moves only when you move it).
- Mouse look in the Modern, Passive and aim cameras, using OpenRAC's own mouse settings.

**Ready**

- Hold Ready for a half crouch you can still move in. Ready + Wrench throws the wrench at once, Ready + Jump
  does the pack jumps, and Ready while running sprints.

**Weapons**

- The Blaster, Devastator, R.Y.N.O., Bomb Glove and Suck Cannon reworked for modern aiming, with the vanilla
  balance.
- Target reticles shown or off, and adjustable crosshair and reticle opacity (reticle opacity 0 hides them and keeps the lock-on).
- Lock-on cones set separately for controller and mouse: how far from the crosshair a weapon picks an enemy.
- Weapons target enemies only, or crates and buttons too if you choose.
- The Visibomb's view glides in from the camera instead of cutting to it.

## The mod's controls

| Action | Controller | Keyboard and mouse |
|---|---|---|
| Strafe | L2 | right click |
| Shoot | R2 | none |
| Ready | R1 | Left Shift |
| Swap side | R3 | middle click |

## Settings

Change any setting in the OpenRAC launcher, or in game in the Omni Controls tab of OpenRAC's menu, where
changes apply at once.

The Debug section's **Show lock-on** draws the lock-on cone and a ring round each enemy in reach, to help set
the lock-on cones. **Trace** (off by default) writes what the mod does to OpenRAC's log, for bug reports; it
makes the log large, so leave it off otherwise.

Tip: turn off OpenRAC's **Responsive controls** option, or the camera overshoots slightly when a strafing
turn stops.

## What stays on

With every setting off, the game is close to vanilla but not the same. These have no setting:

- **Controller camera speed** always sets how fast the stick turns the camera; the game's own camera speed
  option is not used. Crosshair and reticle opacity are sliders too: 100 is vanilla.
- **Shoot**, the second fire button.
- On keyboard and mouse, the mod's own key bindings (`bindings.txt` in the mod's data folder; OpenRAC's log
  says where).
- On a controller, the movement stick answers after a small dead zone, so a gentle push walks slowly.
- Firing the Swingshot at a grapple point doesn't stop Ratchet: he moves as usual until the rope pulls.
- Outside the aim camera the Bomb Glove throws straight ahead, with no auto-aim at a nearby enemy.
- Target reticles are drawn right on their enemies.
- Three vanilla fixes: the camera's sideways sweep in hyper-strikes, the glove throw sound playing twice, and
  the out-of-ammo click repeating.

## PAL and NTSC-U

Everything works on the PAL disc. On the NTSC-U disc a few parts are not there yet: the **Modified Suck
Cannon** stays vanilla, a Devastator missile can still hit an enemy in its way, and gold weapons use the
normal reach.

## Multiplayer

Omni Controls changes movement, targeting and weapons, so everyone in a party needs the same version and the
same settings. The camera's and the crosshairs' own settings (camera type and speeds, aim view, opacity) are
each player's.

## Installing

In the OpenRAC launcher's Mods tab, use **Add from a link** with this repository's address, or **Add a mod**
with the zip for your system from the Releases page. Windows, Linux and Android (on Android, a controller is
recommended: the mod has no touch buttons of its own yet).

## Feedback

Open an issue with bugs or ideas. OpenRAC's log helps with bug reports: turn on **Trace** first, and press `]`
the moment something looks wrong.

## License

Omni Controls is under the GPL-3.0 license (see `LICENSE`). If you'd like to build on Omni Controls, please
contact me by opening an issue on this repository.
