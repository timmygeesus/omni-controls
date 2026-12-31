# Omni Controls

### Still in development. Not finished yet.

This isn't fully finished and has a lot of polishing to do. There are some issues with the camera, and
perhaps some compatibility issues with other mods. I've tried my hardest to consider many different
circumstances, but bugs will still happen.

An OpenRAC mod for Ratchet & Clank (PS2, PAL and NTSC-U) that makes the first game control more like
the later ones. Almost every feature has its own setting. Made for a controller; keyboard and mouse
work too.

A lot of time has gone into the small things: where each weapon and the wrench aim, how the camera moves
in and out when you aim, how quickly Ratchet answers the stick. I want it to feel natural, as if the game
was always meant to play this way. I'm still tweaking it.

Nearly every feature can be turned off or changed to your liking. Have a look through the in-game
settings: there's a lot in there to make it your own.

**I'm always working on it. If something doesn't feel right, feels unresponsive or is just plain wrong,
please open an issue here on GitHub or message me directly.**

**A quick look at the main features. There's a lot more to find: see [Every feature](#every-feature) below.**  
*Filmed in version 1.2.646, so some features may have changed since.*

https://github.com/user-attachments/assets/3adaef56-940b-4836-a017-528d765cd5fc

## Controls

| Action | Controller | Keyboard and mouse |
|---|---|---|
| Strafe | L2 | right click |
| Shoot | R2 | left click |
| Ready | R1 | Left Shift |
| Swap side | R3 | middle click |
| Activate (ship, vendor, talk) | as vanilla | E |

**Changing the keyboard and mouse keys:** edit `bindings.txt` in
`%LOCALAPPDATA%\openrac\mod-data\omni-controls` (the mod makes it the first time you play). A saved change
works at once.

## What is Ready?

Ready is the mod's take on R1, like the later games. Hold it and Ratchet keeps moving, ready to act:

- Ready + Wrench throws the wrench.
- Ready + Jump does the Heli-Pack and Thruster-Pack jumps.
- Ready while running sprints.

The **Crouch** setting picks what R1 does:

- **Ready:** all of the above (the default).
- **Pack jump:** one press of R1 does the pack jump.
- **Classic crouch:** the vanilla crouch.

**Ready sprint** at 0 takes the extra speed away.

## Settings

Change them in the OpenRAC launcher, or in game in the Omni Controls tab.

**Responsive movement** is one switch for everything that makes Ratchet answer sooner: his movement, the
wrench, moving while firing and the pack changes. Jump height, Jump momentum and Pack long jump steering have their own settings.

Tip: turn off OpenRAC's **Responsive controls** option.

## What stays on

A few things have no setting: the mod's camera speed and second fire button, its keyboard bindings,
moving while the Swingshot fires, no Bomb Glove auto-aim outside the aim camera, and target
reticles drawn on their enemies.

## DualSense (experimental)

Off by default: turn on **DualSense (experimental)** in the settings. On Windows, with a DualSense, Shoot's
trigger then feels like the weapon in Ratchet's hand:

- **Click** for weapons and gadgets that fire. The shot leaves at the click.
- **Stiff**, harder the further you pull, for weapons you hold down, and when you're out of ammo.

Tested with a cable. Bluetooth should work too, but hasn't been tried yet.

## NTSC-U

The Modified Suck Cannon, gold weapon reaches and Devastator missiles passing other enemies are PAL
only for now.

## UYA features

Features based on UYA aim to match it one to one. They use UYA's own numbers and have been checked
carefully, so they most likely do, but I can't guarantee an exact match.

## Installing

In the OpenRAC launcher's Mods tab: **Add from a link** with this repository's address, or
**Add a mod** with the zip from the Releases page. Windows, Linux and Android.

## Feedback

Open an issue. For bugs, turn on **Trace** first and press `]` when something looks wrong.

## Disclaimer

Omni Controls contains no game files: no models, textures, sounds or animations from Ratchet & Clank. You
need your own copy of the game to play. This is a fan project, not affiliated with or endorsed by Sony
Interactive Entertainment or Insomniac Games.

## Every feature

**Movement**
- UYA's running: speeding up, turning and stopping
- A little tighter turning on the ground when the stick swings quickly
- UYA's speed and steering in the air
- Jumps leave the ground at once
- A moment longer to jump after running off an edge
- UYA's jump out of the water, with a double jump and a glide
- UYA's double jump under a low ceiling
- UYA's quicker crouch and crouch throw
- Jump height: Vanilla, or UYA (not recommended)
- Jump momentum: running speed kept into and out of jumps
- Pack long jump steering: the stick steers the Heli-Pack's and Thruster-Pack's long jumps to either side, harder to turn the further you go (can be switched off)
- Pull the stick back in a pack long jump to slow it down
- A modern movement stick: a small round dead zone, and full speed just before the stick's edge
- His speed follows the stick evenly, from a slow walk up to a full run
- Tapping Jump fast no longer starts a pack glide by accident
- The Thruster-Pack's flames and smoke last all the way up a double jump, even one pressed late

**Wrench**
- UYA's quicker wrench combos, same damage
- Presses made a little early still count
- A hyper-strike out of the packs' long jumps and high jumps

**Ready**
- Ready: R1 no longer stops him to crouch
- Ready + Wrench throws the wrench at once
- Ready + Jump does the pack jumps
- Pack long jumps chain one after another on landing, with either pack
- Ready sprint, with its own speed and animation
- Standing still with Ready held, he drops into a half crouch
- Or: Crouch as vanilla, or as a pack jump button

**Strafing**
- UYA-style strafing: Hold, Toggle or Always
- Strafe flips
- Wrench throw on strafe: a wrench throw aimed at the crosshair, with the same lock-on cone as the guns (can be switched off)
- Free movement with wrench: with the wrench in hand he moves any way you push while the camera stays (off by default)
- While strafing he keeps facing the camera's way: wrench swings don't turn him round

**Camera**
- Camera type: Vanilla, UYA, Modern or Passive
- Modern camera: follows his running, settles back behind him, looks down in a glide
- Smooth camera height, and smooth round walls and corners
- The camera stays on while swimming, hanging on a ledge and swinging, and comes up with him on a ledge
- The camera comes back as you left it after a vendor or a pause
- A planet's landing views show as in vanilla, and the camera shakes when vanilla's does
- On Kerwan and Orxon the camera moves back, up or round where the planet asks for it
- On Magneboots walls and ceilings the camera tilts with him
- After a teleporter or a respawn the camera starts behind him
- The camera comes down under low ceilings, turns with turning platforms, and watches him fall off a level
- Smoother changes between the game's cameras and the mod's
- Aim camera behind Ratchet
- Aim view: Centred or Over the shoulder, with Swap side
- Aim distance: UYA, Normal or Close
- Controller camera speed and aim speed
- Aim assist on a controller: the aim camera slows on the enemy under the crosshair and follows it a little,
  each by its own percentage
- Mouse look and mouse aim speed
- The Visibomb fires where the camera looks, and its view glides in from the camera

**Crosshairs and reticles**
- A crosshair in the aim camera
- A fallback crosshair for weapons with none
- Crosshair grows in and shrinks out
- Red crosshair on enemies; faint when out of ammo
- Red Swingshot crosshair on swing and grapple points
- Crosshair size and Crosshair opacity
- Target reticles: Shown or Off
- Reticle opacity
- Lock-on cones for controller and mouse
- Enemy lock-on size: how big every enemy is to lock on to
- Target crates and buttons

**Weapons**
- Shoot: a second fire button
- Responsive weapons: move freely and double jump while firing; gloves throw at once
- Modified Blaster
- Modified Devastator: missiles keep their target
- Modified R.Y.N.O.: fires only at marked enemies you can see
- Modified Bomb Glove: throws where you aim
- Mine and Decoy Gloves throw where you aim too
- Modified Suck Cannon: fired enemies fly where you aim and burst
- The Swingshot doesn't stop Ratchet when fired
- His left hand stays on a two-handed weapon while he walks, runs and sprints
- DualSense (experimental), on Windows: Shoot's trigger clicks for weapons that fire and is stiff for weapons you hold down (off by default)

**Keyboard and mouse**
- The mod's own key bindings
- Activate: one key for the ship, vendors, talking, teleporters and taxis
- Prompts name the keyboard key ("Press E to enter ship")

**Debug**
- Show lock-on
- Trace, for bug reports
