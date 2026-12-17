# Changelog

- 1.2.300 · Change: a release build for players shows only two setting sections, Vanilla Plus (with the bug fixes) and Modern; the testing, experimental and debug settings are left out and kept at their Modern values (debug off). The dev build still shows everything.
- 1.2.300 · Change: the Gameplay Features section is now called Modern.

- 1.2.299 · Change: Gloves throw at once is now called Gloves throw instantly.
- 1.2.298 · Change: UYA strafe flips are part of Vanilla Plus: in its section and on in the Vanilla Plus preset (Modern unchanged).
- 1.2.297 · Change: two presets, Vanilla Plus (the original game made responsive: UYA movement, jumps, wrench and camera, L2 strafing, kept momentum, quicker gloves, Quick Select Time Freeze, the bug fixes) and Modern (unchanged).
- 1.2.297 · Change: launcher sections reorganised: Vanilla Plus, Gameplay Features, Weapon Testing, Vanilla Bug Fixes, Composite Animation Testing (was Testing menu), Experimental features, Debug.
- 1.2.297 · Change: renamed UYA strafing (L2) to Strafing (L2), UYA lock-strafe camera to Lock strafe camera, Gloves: no lock-on in the classic camera to Bomb Glove: no vanilla auto-aim.
- 1.2.296 · Change: the launcher shows only the Modern preset (Vanilla, Vanilla Plus and Vanilla Plus + Strafe hidden for now; every setting can still be changed by hand).
- 1.2.295 · Fix: Modified Suck Cannon: fired enemies sometimes vanished in flight (the game thought they were still where the gun fired them, off screen).
- 1.2.294 · Change: Suck Cannon blast: the normal cannon's blast is now the size of the original shot's hit ball (radius 0.86, was 3), the gold cannon's the original gold blast (2 damage within 3, was 4 within 6).
- 1.2.293 · Change: the Suck Cannon's distance crosshair (was "Suck Cannon laser marker", Debug) is now "Suck Cannon distance crosshair" in a new "Experimental features" section, off by default.
- 1.2.292 · Change: Modified Suck Cannon: shot speed now the original game's (100%, was 130%).
- 1.2.292 · Change: Modified Suck Cannon: fired enemies roll forward, head over heels, instead of spinning clockwise (same 4 turns a second).
- 1.2.291 · Change: Modified Suck Cannon: fired enemies spin 4 turns a second by default (was 2).
- 1.2.290 · Change: Modified Suck Cannon: removed the "fired enemies stretch" setting.
- 1.2.290 · Change: Modified Suck Cannon: new setting "fired enemies spin (turns a second)" (2 in Modern): fired enemies spin clockwise as you see them.
- 1.2.289 · Change: Modified Suck Cannon: new setting "fired enemies stretch (%)" (150 in Modern): a fired enemy stretches along the way it flies, cartoon-like, thinner the longer it gets.
- 1.2.288 · Fix: Modified Suck Cannon: fired enemies sit centred on the shot also when fired up or down, and a tall part (an antenna) no longer pulls them off centre.
- 1.2.288 · Change: Modified Suck Cannon: new setting "fired enemies leave in their flying pose": an enemy leaves the gun already curled up (or in whatever its flying pose is), never changing pose after the shot.
- 1.2.287 · Change: Trace log: a Modified Suck Cannon shot logs where its enemy's body is drawn each tick (to centre fired enemies on the shot). No change in play.
- 1.2.286 · Change: Modified Suck Cannon: no arc by default (shots fly straight); fired enemies no longer spin: the new setting "fired enemies face the camera's way" (replaces "fired enemies spin") keeps them upright, facing where the camera looked, the whole flight.
- 1.2.285 · Change: Modified Suck Cannon: shot speed now 130% by default (was 150%), so far shots arc more and reach its range of 60 more evenly.
- 1.2.284 · Change: Modified Suck Cannon: new setting "direct hits hurt", off: only the blast does damage now (normal and gold).
- 1.2.283 · Change: Modified Suck Cannon: the arc and the 1.5 times speed are back on by default; bursting at its range stays on.
- 1.2.282 · Change: Modified Suck Cannon: new settings for its arc (now off: shots fly straight), its shot speed (now the original game's, was 1.5 times) and bursting at its range (now on: in the air 60 units from Ratchet, as the original).
- 1.2.281 · Change: the Suck Cannon laser marker shows half see-through, 60 units out, when aimed at nothing.
- 1.2.280 · Change: the Suck Cannon laser marker disappears again when aimed at nothing (the sky, or too far).
- 1.2.279 · Change: the Suck Cannon laser marker shows only while the gun holds an enemy to fire, and shows again when aimed at nothing (at its smallest, 60 units out).
- 1.2.278 · Change: the Suck Cannon laser marker shrinks as an object would to a third of the crosshair's size at its furthest; the test keys for its sizes are removed.
- 1.2.277 · Change: the Suck Cannon laser marker's sizes to try are stepped with , and . instead of F6.
- 1.2.276 · Change: the Suck Cannon laser marker shrinks to a set smallest size at its furthest; for testing, F6 steps through six versions (25%, 33%, 50%; even steps or object-like), named on screen.
- 1.2.275 · Change: the Suck Cannon laser marker stays still in the middle of the screen; only its size changes with the laser's distance.
- 1.2.274 · Change: the Suck Cannon laser marker is the normal crosshair's size when the laser ends right by Ratchet (a wall he stands at), smaller further off.
- 1.2.273 · Change: the Suck Cannon's normal crosshair in the middle of the screen is back alongside the laser marker; both are grey and turn red on an enemy.
- 1.2.272 · Change: the Suck Cannon laser marker is grey, red on an enemy (as the normal crosshair), and replaces the Suck Cannon's crosshair in the middle of the screen.
- 1.2.271 · Change: the Suck Cannon laser marker shows only where the laser meets something; aimed at nothing (the sky, or too far) it disappears at once.
- 1.2.270 · Add: Debug toggle "Suck Cannon laser marker": in the aim camera, the Suck Cannon's crosshair in blue placed in the world where the aiming laser ends, facing the camera and sized like a thing in the world (a test).
- 1.2.269 · Remove: the "Suck Cannon: fired enemies stretch (%)" slider, shelved for now (neither try showed in game); the Suck Cannon is as in 1.2.266.
- 1.2.268 · Fix: "Suck Cannon: fired enemies stretch (%)" now stretches the enemy joint by joint, longer along its longest way and thinner across (1.2.267's stretch never showed in game).
- 1.2.267 · Add: slider "Suck Cannon: fired enemies stretch (%)" (for testing, 100-300, 150 in Modern): a fired enemy is drawn longer along its longest way and thinner across, stretching in over its first half second. Looks only; needs the fired enemies' spin.
- 1.2.266 · Change: a red crosshair turns back to grey at once when it leaves its target, for every weapon (it used to fade back).
- 1.2.265 · Change: tidy only, no change in play: the Swingshot code uses the mod's shared helpers, and the Swingshot's diagnostic line in the Trace log is gone.
- 1.2.264 · Change: tidy only, no change in play: the crosshair, marker and Swingshot code go through the level's objects with one shared walk instead of seven copies.
- 1.2.263 · Change: tidy only, no change in play: each weapon's line now says how its green marker looks, and one piece of code draws every weapon's marker (Suck Cannon, Devastator, Swingshot).
- 1.2.262 · Change: tidy only, no change in play: each weapon's line now says what its crosshair looks for (enemies, its own lock-on, or swing points), and one piece of code answers what the crosshair is on.
- 1.2.261 · Change: tidy only, no change in play: every crosshair rule now asks for the camera in one place.
- 1.2.260 · Change: in the aim camera the Swingshot shows the game's green marker on the swing or grapple point its crosshair is on, as its first-person view does (with target reticles shown).
- 1.2.259 · Change: the Swingshot's red crosshair looks for swing and grapple points in the same list of objects the game's own search walks; with Trace on, each tick's log line says what it found.
- 1.2.258 · Change: the Swingshot's strafing crosshair turns red exactly when the game's first-person (L1) view would put its green marker on a swing or grapple point, measured from the aim camera.
- 1.2.257 · Change: with "Crosshair turns red on enemies", the Swingshot's strafing crosshair is grey like the weapons', and turns the same red while it is on a swing or grapple point within the Swingshot's reach.
- 1.2.256 · Change: the Suck Cannon's green target marker shows the Suck Cannon's own crosshair picture (was the Blaster's).
- 1.2.255 · Change: strafing crosshairs back to the original game's: only the wrench throw, Suck Cannon, Devastator, Swingshot, Blaster and R.Y.N.O. show one, each its own picture and colour, none spinning; every other item (the gloves too) shows none.
- 1.2.254 · Change: the Devastator's strafing crosshair and its green lock-on marker no longer spin.
- 1.2.253 · Change: the Taunter and Hydrodisplacer show no strafing crosshair (nothing they do goes where you point).
- 1.2.252 · Change: new strafing crosshairs from the gloves' landing marker: the first picture for the Suck Cannon, Taunter and the Bomb, Mine, Decoy Gloves and Glove of Doom; the second for the Pyrocitor, Tesla Claw and Morph-o-Ray.
- 1.2.251 · Change: new setting "Modified Bomb Glove: aim": Floor (as before) or Crosshair (throws at whatever the screen's middle looks at within the glove's reach, enemies high up too, locking on only with the crosshair right on an enemy).
- 1.2.251 · Change: the Crosshair browser (Debug) also shows the gloves' landing marker's two pictures.
- 1.2.250 · Change: 1.2.249's lock-on onto high enemies removed; the Bomb Glove is as in 1.2.248.
- 1.2.249 · Change: in the aim camera the Bomb Glove also locks onto enemies high up (flying or on a ledge) when the screen's middle passes near them; floor throws are unchanged.
- 1.2.248 · Fix: in the aim camera the gloves' landing marker no longer sinks under the floor at times; it lies on slopes and walls too.
- 1.2.247 · Fix: the Bomb Glove's red landing marker no longer flashes white as the bomb is thrown.
- 1.2.246 · Change: the Bomb Glove's red landing marker is solid (covers the floor) instead of a glow.
- 1.2.245 · Change: the Bomb Glove's red landing marker uses the crosshair's red, at double strength (it was faint).
- 1.2.244 · Change: the red landing marker's test lines removed from the log (the marker itself works as in 1.2.243).
- 1.2.243 · Change: third try at the Bomb Glove's red landing marker on lock-on; the held bomb no longer glows red; with Trace on, more test lines.
- 1.2.242 · Change: second try at the Bomb Glove's red landing marker on lock-on (OpenRAC draws the held bomb's effects in red); with Trace on, lines say what OpenRAC accepted (for testing).
- 1.2.241 · Change: when the Bomb Glove locks onto an enemy, its own spinning landing marker turns red, replacing the red ring drawn over it.
- 1.2.240 · Fix: the gloves' landing marker no longer jumps back and forth when the aim moves quickly or reaches far (Decoy Glove past 2.5); it shows where the throw lands, walls and ledges included.
- 1.2.239 · Change: with Trace on, a line each tick while a glove aims in the aim camera gives the camera and the landing marker (for testing).
- 1.2.238 · Fix: in the aim camera, every throwing glove's landing marker now glides smoothly across the floor (it used to lag and catch up).
- 1.2.237 · Fix: looking straight down in the aim camera, the Mine Glove's landing marker sits at Ratchet's feet instead of off to his left.
- 1.2.236 · Fix: the Mine, Decoy and Doom gloves' landing marker no longer circles as Ratchet walks in the aim camera.
- 1.2.235 · Change: with "Gloves aim with the aim camera", the Mine Glove, Decoy Glove and Glove of Doom land where the screen's middle points, within each glove's own vanilla reach and throw arc, so their landing marker follows the camera steadily (no lock-on).
- 1.2.235 · Change: removed the temporary aim measurement from the Trace log.
- 1.2.234 · Fix: the game crashed when loading a level from the menus (since 1.2.232).

- 1.2.233 · Fix: the glove rules now run only in play, never in the menus (a possible cause of a crash at the title screen).

- 1.2.232 · Change: with Trace on, each glove logs its aim every tick in the lock-strafe camera (temporary, to find why the Mine and Decoy Gloves' landing markers jump).

- 1.2.231 · Change: new setting "Gloves: no lock-on in the classic camera": outside the lock-strafe camera the Bomb Glove no longer picks a nearby enemy (was part of the Modified Bomb Glove).

- 1.2.230 · Fix: 1.2.229's glove rules never ran (the glove wasn't recognised): the Bomb Glove's red ring and aim, throwing at once and the aim-camera throw for every glove work again.

- 1.2.229 · Change: "Bomb Glove throws at once" is now "Gloves throw at once" (Bomb, Mine and Decoy Gloves, Glove of Doom); new setting "Gloves aim with the aim camera": the Mine and Decoy Gloves (and the Bomb Glove) throw where the camera looks, at their own vanilla distances.

- 1.2.228 · Change: the Bomb Glove shows no crosshair again (the red ring still shows its lock-on).

- 1.2.227 · Change: the Modified Bomb Glove throws the original game's lob in the aim camera too (8.5 a second across, the same arc as the follow camera), homing included.

- 1.2.226 · Change: new setting "Bomb Glove throws at once" (Weapons, on in Modern): the bomb leaves the glove the moment fire is pressed, standing or moving; the animation is unchanged.

- 1.2.225 · Change: the Modified Bomb Glove's aim and lock-on stay within the vanilla throw's radius round Ratchet (8.5, gold 11).

- 1.2.224 · Change: the Modified Bomb Glove's aim, lock-on and homing are back to the first version's (reach 15, onto an enemy within 3 of the aim point, fast throw, homes on him); the "Bomb Glove homing" slider is removed. The red ring and crosshair stay.

- 1.2.223 · Change: new slider "Bomb Glove homing (%)" (default 50): a bomb thrown at a locked-on enemy follows that share of his movement after the throw; the aim and red ring stay on him.

- 1.2.222 · Change: "Fix repeated empty sound": an empty glove waits for its click to end before the next, as the Blaster does.

- 1.2.221 · Fix: "Fix repeated empty sound" also covers holding fire while an empty glove comes out (one click, not several).

- 1.2.220 · Fix: new Vanilla Bug Fix "Fix repeated empty sound": an empty Bomb Glove, Mine Glove, Glove of Doom, Drone Device or Decoy Glove clicks once per press, not several times.

- 1.2.219 · Change: the Bomb Glove shows the default crosshair while strafing, red exactly when the Modified Bomb Glove has locked on (with the red ring).

- 1.2.218 · Change: the Modified Bomb Glove throws at its enemy where he is (no aiming ahead), and locks on to an enemy within the vanilla distance round Ratchet (8.5, gold 11) that the aim passes within 3 of, not only one near where it ends.

- 1.2.217 · Change: the Modified Bomb Glove's bomb no longer bends after its enemy; it is aimed a little ahead of a moving enemy at the throw, as the original game does, and then flies as thrown.

- 1.2.216 · Change: the Modified Bomb Glove locks on only to enemies within the vanilla throw's reach (8.5 across, gold 11), as far as the vanilla bomb actually lands.

- 1.2.215 · Change: the Modified Bomb Glove locks on to enemies up to the vanilla 15 away, and a throw with no enemy goes the vanilla distance (8.5 ahead, gold 11, measured across as in the follow camera).

- 1.2.214 · Fix: the Bomb Glove really throws in the double jump now (1.2.213 read the game's flag the wrong way round).

- 1.2.213 · Fix: the Bomb Glove throws in the double jump (More responsive firing).
- 1.2.213 · Fix: pushing the stick ends a standing Bomb Glove throw once the bomb is away, so tapping fire no longer keeps Ratchet still (More responsive firing).

- 1.2.212 · Fix: a red ring is drawn over the Bomb Glove's landing marker when the throw is on an enemy (the game's own marker can't be recoloured).

- 1.2.211 · Fix: the Bomb Glove's landing marker turns red on an enemy (drawn with OpenRAC's energy material; the earlier way never reached it).

- 1.2.210 · Change: the in-world arc dots are removed; arcs are Debug only: one setting "Arc lines (Slash)" for the Suck Cannon and the Bomb Glove, hidden until Slash is pressed.
- 1.2.210 · Fix: the Bomb Glove's landing marker is matched by distance for the red tint (it stayed white).

- 1.2.209 · Change: Modified Bomb Glove: the landing marker turns red when the throw is on an enemy; the path is drawn in the world as glowing dots (hidden behind Ratchet and walls); in the classic follow camera the glove never turns toward or leads an enemy.

- 1.2.208 · Change: the Modified Bomb Glove throws at 12 a second instead of 20: a higher lob, closer to the original.

- 1.2.207 · Change: the settings "Bomb Glove aims with the aim camera" and "Bomb Glove arc line" are now one: "Modified Bomb Glove" (Weapons, on in Modern).

- 1.2.206 · Fix: aimed past the Bomb Glove's reach (or at the sky), the bomb no longer flies far beyond it: it lands on the ground under the reach's end.

- 1.2.205 · Change: the Bomb Glove's reach in the aim camera is the original game's again: 8.5, 11 gold.

- 1.2.204 · Change: in the aim camera the Bomb Glove throws up to 15 away, snaps to an enemy within 3 of where you aim (bending after him in flight), flies at 20 a second and goes off on the first thing it touches.
- 1.2.204 · Feature: setting "Bomb Glove arc line" (Weapons, on in Modern): draws the path a throw would fly, red when it ends on an enemy.

- 1.2.203 · Fix: in the aim camera the Bomb Glove's floor marker no longer jumps far and back, or snaps to Ratchet's feet: the bomb lands where the screen's middle meets the ground within 8.5 (11 gold), at least 1.5 ahead; aimed past that, it is thrown as far as it goes.

- 1.2.202 · Change: "Modified Bomb Glove" (1.2.201) removed: the glove throws the original way again, with no crosshair, and the Debug arc line is the Suck Cannon's alone again.
- 1.2.202 · Feature: setting "Bomb Glove aims with the aim camera" (Weapons, on in Modern, needs the UYA lock-strafe camera): in the aim camera the glove's own spinning floor marker and its bomb follow where the camera looks, up to 8.5 (11 gold), as in first person.

- 1.2.201 · Feature: setting "Modified Bomb Glove" (Weapons, on in Modern): bombs fly the Modified Suck Cannon's arc (its gravity, one speed) onto the crosshair's enemy or point, or the point ahead of Ratchet, up to 15 away, and go off on the first thing they touch with the original explosion.
- 1.2.201 · Change: the Bomb Glove shows the Blaster's crosshair, red on an enemy within 15, and the green marker with crosshair targeting.
- 1.2.201 · Change: the Debug arc line is now "Arc line (Slash)" and also shows the Bomb Glove's throw.

- 1.2.200 · Feature: Debug "Infinite Suck Cannon ammo (F9)" for testing: with F9 on, a fired enemy hits and blasts as usual, then goes back into the gun instead of bursting.

- 1.2.199 · Change: the Modified Suck Cannon always fires in a real arc at the speed it leaves the gun (the 1.2.195 arc back); setting "Suck Cannon fires in an arc" removed.
- 1.2.199 · Change: Suck Cannon shots burst only on impact; too far for the shot, it flies its furthest (45 degrees) and lands short. One that hits nothing is removed quietly once 50 below Ratchet or after 10 seconds.
- 1.2.199 · Change: the fired enemies' spin is half as fast (2 turns a second).

- 1.2.198 · Change: every Suck Cannon arc falls the same way (the game's own gravity) and peaks a sixth of the distance up, so close shots are gentle lobs instead of quick hops.
- 1.2.198 · Feature: the Slash key (/) hides and shows the Debug "Suck Cannon arc line".

- 1.2.197 · Change: the Suck Cannon's arc is steeper, the more so the closer the target, and outside the UYA lock-strafe camera it goes where Ratchet faces, not where the camera looks.
- 1.2.197 · Change: the Debug "Suck Cannon arc line" shows the arc's shadow on the ground, with thin lines down to it.

- 1.2.196 · Feature: Debug toggle "Suck Cannon arc line" draws, in half-see-through white, the arc a Suck Cannon shot fired now would fly.

- 1.2.195 · Feature: "Suck Cannon fires in an arc" (Weapons, on in Modern): shots fly in an arc at their normal speed, onto the point in the middle of the screen or the enemy your crosshair is on.

- 1.2.194 · Change: Suck Cannon enemies spin half as fast (4 turns a second).

- 1.2.193 · Feature: "Modified Suck Cannon" (Weapons, on in Modern) switches the mod's Suck Cannon on or off; off, it works as in the original game. The other Suck Cannon settings need it.
- 1.2.193 · Change: tidied the Suck Cannon code (no change in play).

- 1.2.192 · Change: Suck Cannon enemies spin twice as fast again (8 turns a second, 4x the first speed).

- 1.2.191 · Change: Suck Cannon enemies fly with the longest way of their body pointing where they go, spinning clockwise round their flight, instead of tumbling like a ball.

- 1.2.190 · Change: "Suck Cannon pulls where the camera looks" works only with the UYA lock-strafe camera (while strafing), not the normal follow camera.

- 1.2.189 · Feature: "Suck Cannon pulls where the camera looks" (Weapons, on in Modern): the pull aims up and down at the middle of the screen, so enemies above or below can be sucked in.

- 1.2.188 · Feature: Debug toggle "Suck Cannon shot ball" draws a blue ball on each Suck Cannon shot. "Hit spheres" now shows only the enemies' spheres, and its repeating log lines are gone.

- 1.2.187 · Change: Suck Cannon enemies tumble like a thrown ball, rolling one way and another, instead of spinning head first round their flight line.

- 1.2.186 · Change: Suck Cannon enemies spin twice as fast (4 turns a second).

- 1.2.185 · Change: Suck Cannon enemies spin clockwise again (as seen from behind).

- 1.2.184 · Change: Suck Cannon enemies spin anticlockwise round their flight line (as seen from behind).

- 1.2.183 · Change: Suck Cannon enemies fly head first (tipped forward 90 degrees), still spinning clockwise round their flight line.

- 1.2.182 · Fix: spinning Suck Cannon enemies whose body sits away from their middle (the floating robots) were a little off centre.

- 1.2.181 · Fix: the floating robots' Suck Cannon spin is smooth again while every enemy still spins from the moment it is fired.

- 1.2.180 · Fix: Suck Cannon enemies spin from the moment they are fired again, and the floating robots still spin smoothly.

- 1.2.179 · Fix: the Suck Cannon spin looked jagged on enemies whose body sits away from their middle (Oltanis' floating robots); the spin now starts once the enemy has settled into its flying pose.

- 1.2.178 · Feature: "Suck Cannon: fired enemies spin" (Weapons, on in Modern): a fired enemy faces the way it flies and spins clockwise round its flight line, as seen from behind, 2 turns a second.

- 1.2.177 · Change: a Suck Cannon enemy's body is now centred on its shot by one rule for every enemy: the middle of where its body is drawn, whatever its fired animation looks like (replaces the curled / not-curled guess).

- 1.2.176 · Fix: Oltanis' hovering robots fired by the Suck Cannon still flew a little above their shot; their body's middle is now taken from the robots of their kind moving about.

- 1.2.175 · Fix: Oltanis' hovering robots fired by the Suck Cannon flew above their shot; an enemy that doesn't curl up now has its body's middle (the game's own aim height for it) on the shot's line.

- 1.2.174 · Fix: an enemy fired by the Suck Cannon flew below its shot; it flies curled up around its middle, which now sits on the shot's line. The 1.2.167–1.2.172 tries (a height under the shot, the forced full-size pose, the per-tick log lines) are gone.

- 1.2.173 · Change: Debug "Hit spheres" also shows a Suck Cannon shot's enemy's place (where the mod puts its feet) as a small blue sphere.

- 1.2.172 · Fix: an enemy fired by the Suck Cannon flew at the shrunk size the gun held it at, so it sat below its shot; it now flies at its full size, upright, facing as it was.

- 1.2.171 · Fix: a Suck Cannon enemy still flew below its shot; its middle is now taken from enemies of its kind walking about (its own was measured shrunk in the gun, too high).

- 1.2.170 · Change: with Trace on, the log describes a Suck Cannon shot's enemy for its first 12 ticks (its place, size and turn), to find why it flies below its shot.

- 1.2.169 · Fix: a Suck Cannon enemy still flew below its shot; its middle is now measured as it is fired (the game stops updating it once it flies) and put on the shot's line.

- 1.2.168 · Fix: the game's body sphere of each enemy was read 1024 times too big, so the 1.2.167 fix never took effect; also fixes the Debug hit spheres (green, not yellow) and which enemies the Suck Cannon blast reaches.

- 1.2.167 · Fix: an enemy fired by the Suck Cannon flew below its shot; its body's middle now rides on the shot's line.

- 1.2.166 · Add: "Suck Cannon blast" (Weapons, on in Modern): a normal Suck Cannon shot's burst now hurts what is around it as the gold one's does in the original game (2 damage within 3); the gold one's blast is twice as big and strong (4 within 6).
- 1.2.166 · Remove: "Suck Cannon: no burst effect (non-gold)"; the normal Suck Cannon's burst looks as in the original game again.
- 1.2.165 · Change: Debug "Gold weapon switch (Comma)" (was the Gold Suck Cannon switch): the , key turns whichever weapon is in hand gold or back, if it has a gold version.
- 1.2.164 · Add: "Suck Cannon: no burst effect (non-gold)" (Weapons, on in Modern): a normal Suck Cannon shot ends without the burst's sparks, debris and sound; the gold one keeps its burst and blast.
- 1.2.164 · Add: Debug "Gold Suck Cannon switch (Comma)": the , key turns the Suck Cannon gold or back, for testing.
- 1.2.159 · Change: the Suck Cannon always fires straight; its setting "Suck Cannon fires straight" is gone.
- 1.2.159 · Remove: Debug "Ghost wrench".
- 1.2.158 · Remove: the in-game menu (put aside; most settings could only change after a restart).
- 1.2.157 · Add: Debug "In-game menu (Home)": every setting and the presets in a menu over the game (arrows, Enter, Backspace); the game is held while it is open; sliders for the R1 crouch, R1 sprint, throw catch and the crosshair's look change at once, the rest after a restart.
- 1.2.155 · Change: auto-aim on the crosshair's enemy (and the no-reticle-no-homing rule) works only with the UYA lock-strafe camera, not the classic strafe camera.
- 1.2.154 · Change: with crosshair targeting on, no weapon homes without a green target marker (Devastator missiles, Suck Cannon shots, Blaster auto-aim); hidden target reticles now mean no homing.
- 1.2.153 · Add: Debug "Suck Cannon pull cone": draws the region the Suck Cannon's pull takes enemies from, as the game decides it.

- 1.2.151 · Change: "Crosshair turns red on enemies": a weapon out of ammo (Blaster, Devastator, R.Y.N.O., Visibomb Gun, Pyrocitor, Tesla Claw) keeps a grey crosshair, as the empty Suck Cannon already did.

- 1.2.150 · Change: "Suck Cannon fires straight": the fired enemy rides on a projectile of the mod's own, which flies straight (or at the crosshair's enemy), stops at the first thing on its line and bursts there; the enemy no longer hovers, drifts or bounces off its path, and is carried by its middle.

- 1.2.149 · Change: "Auto-aim on the crosshair's enemy": the Devastator's green reticle is placed and sized as the Blaster's (own picture, still spinning), and its lock no longer holds after the crosshair leaves the enemy.
- 1.2.148 · Change: an empty Suck Cannon's crosshair doesn't turn red on enemies.
- 1.2.147 · Change: the Suck Cannon's green reticle uses the Blaster's own placement and sizing, and shows only while the cannon holds an enemy; its homing aims at the same point.
- 1.2.146 · Fix: the Suck Cannon's green reticle sits on the enemy's middle, not on the crosshair; its homing aims there too.
- 1.2.145 · Add: "Suck Cannon fires straight" with "Auto-aim on the crosshair's enemy": while L2 aims, the enemy under the red crosshair gets the Blaster's green reticle and the fired enemy homes on it.
- 1.2.144 · Change: "Suck Cannon fires straight": the shot's hit sphere is half the size again (0.1875 of the game's).
- 1.2.143 · Change: the Suck Cannon shows the Blaster's crosshair while L2 strafes.
- 1.2.143 · Fix: "Hit spheres": an enemy whose bounding sphere can't be read gets a small yellow sphere instead of none; Trace logs what was read.
- 1.2.142 · Fix: "Suck Cannon fires straight": shots fired while moving go where you aim again (Ratchet's movement is no longer added to them).
- 1.2.141 · Change: "Suck Cannon fires straight": the shot's hit sphere is a quarter smaller again (0.375 of the game's).
- 1.2.140 · Change: "Suck Cannon fires straight": the fired enemy flies 50% faster.
- 1.2.139 · Change: "Suck Cannon fires straight": a fired enemy's middle, not its feet, travels along your aim.
- 1.2.139 · Remove: "Suck Cannon fires straight" no longer lifts a fired enemy off the floor at launch.
- 1.2.138 · Change: "Suck Cannon fires straight": the shot's hit sphere is half the game's size again.
- 1.2.137 · Add: Debug toggle "Hit spheres": draws a fired Suck Cannon enemy's hit sphere and each enemy's bounding sphere.
- 1.2.137 · Change: "Suck Cannon fires straight": the shot's hit sphere is the game's size again (1.2.136's half size undone), to be judged with the new view.
- 1.2.136 · Change: "Suck Cannon fires straight": the shot's hit sphere is half the size, so it no longer bursts on things it only passes near.
- 1.2.135 · Remove: "Suck Cannon fires straight" is back to the vanilla shot with only no homing, no growing, no bouncing and a straight line: no longer takes off Ratchet's movement, turns the enemy to face its path or holds its turn; flight trace lines removed.
- 1.2.134 · Change: "Suck Cannon fires straight": a fired enemy leaves the gun at its normal size instead of growing in flight.
- 1.2.133 · Change: "Suck Cannon fires straight": the shot no longer takes Ratchet's own movement (it goes where you aim while running or strafing), and points along its path like a missile.
- 1.2.132 · Fix: "Suck Cannon fires straight": a fired flying robot (Oltanis) no longer rises toward its hover height in flight; every shot is kept on the line it was fired on.
- 1.2.131 · Remove: 1.2.130's "burst when pushed off its line" rule (every Suck Cannon shot burst at the gun); shots fly as in 1.2.129.
- 1.2.130 · Fix: "Suck Cannon fires straight": a fired enemy that grazes the ground or a wall bursts there instead of sliding up along it (the odd arc on Oltanis).
- 1.2.129 · Fix: "Suck Cannon fires straight": a level shot no longer bursts in front of Ratchet (the fired enemy started inside the floor); it is lifted clear first.
- 1.2.128 · Change: "Suck Cannon fires straight": a fired enemy keeps the velocity it was fired with (no drop), so it flies straight where you aim.
- 1.2.127 · Change: "Suck Cannon fires straight": a fired enemy bursts where it hits instead of bouncing off as a rolling ball.
- 1.2.126 · Add: setting "Suck Cannon fires straight": a fired enemy flies straight where you aim at the game's speed and range, with no target of the cannon's choosing and no tumble.
- 1.2.125 · Add: setting "Auto-aim on the crosshair's enemy": while L2 aims, the Blaster's auto-aim and the Devastator's lock-on take only the enemy under the crosshair, within the weapon's reach; the game's own target picks are off.
- 1.2.124 · Tidy: weapon exceptions (glove throw sound, Devastator lock-on, crosshair spin, demo idles) live in the weapon table; nothing plays differently.
- 1.2.123 · Change: while strafing, the Pyrocitor and Suck Cannon aim at the crosshair like the guns (point and shoot); the "aim up" setting is removed.
- 1.2.122 · Fix: the Pyrocitor's flame now tilts up too (it follows a separate forward direction).
- 1.2.121 · Add: setting "Pyrocitor and Suck Cannon aim up": with the lock-strafe camera they tilt up once you look up past a small dead zone (up to 45 degrees), never down.
- 1.2.120 · Change: the Pyrocitor, Tesla Claw and Taunter show the Suck Cannon's crosshair while strafing.
- 1.2.119 · Change: no strafing crosshair for the Bomb, Mine, Decoy and Doom gloves, Pyrocitor, Tesla Claw, Morph-o-Ray, Walloper, Taunter and Drone Device; the Suck Cannon shows its own and the Visibomb Gun the R.Y.N.O.'s.
- 1.2.118 · Change: every weapon and gadget shows a crosshair while strafing; ones without their own use the Blaster's, turning red on enemies too.
- 1.2.117 · Add: Debug toggle "Crosshair browser": , and . show each of the game's 10 crosshair pictures while strafing, named on screen.
- 1.2.116 · Fix: the strafing crosshair turns red on enemies only, never on crates or other objects (undoes 1.2.115; crates had turned it red since 1.2.112).

- 1.2.115 · Change: the strafing crosshair also turns red on crates (bolt, Nanotech, metal, explosive and ammo crates).

- 1.2.114 · Fix: while strafing with L2, Devastator missiles follow the enemy under the green lock-on marker, as with L1. With target reticles hidden they still lock on.
- 1.2.114 · Fix: the gold Blaster's red crosshair uses the gold reach (30).

- 1.2.113 · Change: the red crosshair uses each weapon's real reach from the game: Blaster 23 (gold 30), Devastator 70, R.Y.N.O. 80, wrench throw 8. Aiming is unchanged.
- 1.2.113 · Fix: changing to the R.Y.N.O. while strafing shows its crosshair at once.

- 1.2.112 · Add: "Crosshair turns red on enemies" (Strafing and camera, on in Modern): the strafing crosshair is grey and turns the Blaster's red on an enemy in reach, the Devastator's included. Green lock-on markers unchanged.

- 1.2.111 · Fix: getting hit while holding L2 no longer ends the strafe; the strafe camera and crosshairs stay on through the knockback.

- 1.2.110 · Add: "Demo browser" (Debug, off by default): [ and ] on the keyboard play each pause menu item demo on Ratchet, named on screen. Replaces the F7 test key.
- 1.2.110 · Change: the R.Y.N.O. demo idle plays nothing until its demo is found (the one tried was the Morph-o-Ray's).

- 1.2.109 · Add: "R.Y.N.O. demo idle" (Testing menu, off by default): the R.Y.N.O.'s pause menu demo as an idle.
- 1.2.109 · Remove: "Mine Glove demo idle" (its mine can't be shown in the world).
- 1.2.108 · Fix: with only a weapon demo idle on, the log no longer says every option is off. The weapon demo idles share one list.

- 1.2.107 · Add: "Mine Glove demo idle" (Testing menu, off by default): the same as the Blaster demo idle, with the Mine Glove's pause menu demo.

- 1.2.106 · Change: the Blaster demo idle now plays the Blaster's long spin from the pause menu, not its holding loop.

- 1.2.105 · Add: "Blaster demo idle" (Testing menu, off by default): standing still with the Blaster, Ratchet plays the pause menu's Blaster demo as an idle. F7 on the keyboard plays the next item demo, to find the right one.

- 1.2.104 · Change: tidy-up: repeated code in Ratchet's body poses removed; nothing looks or plays differently.

- 1.2.103 · Fix: the firing fixes, the target reticles setting and the Quick Select Time Freeze now also work when every other option is off.

- 1.2.103 · Fix: Ratchet's body poses are worked out afresh on every planet, not only with the skate arms on.

- 1.2.103 · Change: tidy-up: the game's addresses and numbers are kept in one shared place; nothing plays differently.

- 1.2.102 · Fix: changing weapons while strafing on L2, the new weapon's crosshair now shows at once, with no gap (1.2.101's fix didn't work).

- 1.2.101 · Fix: changing weapons while strafing on L2, the crosshair changes to the new weapon's at once instead of disappearing for a few frames.

- 1.2.100 · Change: removed the setting "Quick Select pause delay"; the Quick Select Time Freeze always uses the fast delay (as in Going Commando).

- 1.2.99 · Change: tidy-up: the R1 + Square throw's speeds and its animation's key numbers are kept in one place for standing and moving throws; nothing plays differently.

- 1.2.98 · Change: the R1 + Square wrench throw's wind-up, throw and catch, standing or moving, play one and a half times as fast instead of twice (catch speed slider default 150); the wait while the wrench flies is unchanged.

- 1.2.97 · Change: "Keep moving in Quick Select" and "Pause in Quick Select" are now one setting, "Quick Select Time Freeze"; off, the mod leaves the Quick Select alone so other Quick Select mods can be used. The pause delay choice stays.

- 1.2.96 · Change: the R1 + Square wrench throw's wind-up, throw and catch play twice as fast instead of three times (catch speed slider default back to 200).

- 1.2.95 · Change: Keep moving in Quick Select: the moment Triangle is let go, Ratchet follows the thumbstick again: let go, he stops at once; pushed the same way, he runs on without a stop; pushed another way, he turns that way.

- 1.2.94 · Fix: holding Triangle while the wrench is in the air (no Quick Select opens) no longer freezes Ratchet's movement and pose; the mod now waits for the Quick Select to really open.

- 1.2.93 · Change: the R1 + Square wrench throw plays its wind-up and throw three times as fast standing or moving (before, only standing, and only up to the release), and its catch three times as fast by default (catch speed slider now defaults to 300); the wait while the wrench flies is unchanged.

- 1.2.92 · Change: new setting "R1 + Square: catch speed (%)" (100–300, default 200): the catch at the end of the R1 + Square wrench throw, standing or moving, plays twice as fast; the throw itself is unchanged.

- 1.2.91 · Change: tidy-up: the sprint's arm swing, chest twist and skate arms now start and stop exactly with the sprint's speed, and every R1 movement shares one test for backpedalling on L2.

- 1.2.90 · Change: backpedalling on L2 with R1 held, Ratchet no longer leans forward and R1 + X jumps as without R1 (no pack long jump); pushing forward or sideways again brings the lean and sprint back.

- 1.2.89 · Change: strafing on L2, R1 gives no sprint while moving backwards or backwards diagonally; he backpedals at his normal speed.

- 1.2.88 · Fix: holding R1 while strafing on L2 sprints (still facing ahead), and no longer rocks Ratchet from side to side.

- 1.2.87 · Change: the Quick Select pause also pauses sound effects (the music plays on), as the game's own freeze does (PAL disc).
- 1.2.87 · Change: new setting "Quick Select pause delay" (Fast, Default, Longer): how long Triangle is held before the world stops.

- 1.2.86 · Change: "Pause in Quick Select (Triangle)" is back as its own setting; with it and "Keep moving in Quick Select" both off, the mod leaves the Quick Select exactly as the game has it.
- 1.2.86 · Fix: the strafing crosshair stays on screen while the Quick Select pause holds the world.

- 1.2.85 · Change: removed the setting "Pause in Quick Select (Triangle)"; the crosshair stays while the Quick Select is open.
- 1.2.85 · Change: with "Keep moving in Quick Select" off, the mod leaves the Quick Select exactly as the game has it, for other mods that change it.

- 1.2.84 · Fix: the Quick Select pause starts as soon as Triangle is held (no longer waiting for the stick), and never on a tap, so double tapping Triangle swaps weapons again without locking Ratchet in place.
- 1.2.84 · Fix: "Keep moving in Quick Select" also keeps his movement and L2 while the ring closes after Triangle is let go.

- 1.2.83 · Change: new setting "Pause in Quick Select (Triangle)": the world stands still while the Quick Select is open and Triangle is held.

- 1.2.82 · Change: new setting "Keep moving in Quick Select (Triangle)": with the Quick Select open, Ratchet keeps moving as he was, and holding L2 keeps the strafe, its camera and the crosshair on.

- 1.2.81 · Change: tidy-up with no change in game: the strafing crosshair's drawing has its own source file, apart from the aiming.

- 1.2.80 · Change: the setting "Crosshair grow-in" is renamed "Crosshair grow and shrink (L2)".

- 1.2.79 · Change: the crosshair grow-in follows L2 only: changing weapons while strafing no longer makes the new crosshair grow in.

- 1.2.78 · Change: with "Crosshair grow-in", the strafing crosshair also shrinks away when L2 is let go.

- 1.2.77 · Change: new setting "Crosshair grow-in": the strafing crosshair grows from small to full size when it appears (on in Modern).

- 1.2.76 · Change: the standing R1 + Square throw always plays its whole wind-up, sped up; the skip version and its Testing setting are removed.
- 1.2.76 · Change: removed the throw swing's unused key-31 limit (it always plays its whole 21-key clip).

- 1.2.75 · Change: with Trace on, the throw swing's log line names its animation, its length, and the last key played.

- 1.2.74 · Trial: Testing setting "R1 + Square standing: fast wind-up": the standing throw plays its whole wind-up, sped up, instead of skipping it (off by default).

- 1.2.73 · Fix: R1 + Square again during the catch plays the game's crouch throw every time (it alternated with the upper-body throw).
- 1.2.73 · Change: the standing R1 + Square throw animation starts at its release with a short blend, in step with the wrench.
- 1.2.73 · Change: pushing the stick during the standing R1 + Square throw starts the run at once, as from standing.

- 1.2.72 · Change: the standing R1 + Square throw is the game's own crouch throw (confirmed); the old hand-built standing-throw pose code is removed.

- 1.2.71 · Fix: standing R1 + Square no longer makes a second throw sound when the throw animation reaches its release.

- 1.2.70 · Trial: standing R1 + Square plays the game's own crouch throw (its blend, loop, catch and run-off); the wrench still leaves at once.

- 1.2.69 · Change: code clean-up (always-on switches, test-only options and unused code removed; one shared address table), no change in play.
- 1.2.69 · Change: settings and log text say "UYA" instead of the game's full name.

- 1.2.68 · Fix: the standing R1 + Square throw ends by blending into his live pose, so it no longer jumps into an idle animation already under way.
- 1.2.67 · Change: the Trace mark is now the F8 key on the keyboard (was L3 + R3).
- 1.2.66 · Revert: the 1.2.65 idle pause under the standing throw (it didn't fix the flick).
- 1.2.66 · Trial: with Trace, each tick line also shows his animation (sequence, keys) and how the throw pose was set.
- 1.2.65 · Fix: standing R1 + Square throw no longer flicks into an idle animation at its end (his idle pauses under the throw).
- 1.2.64 · Fix: legs no longer twist in the Heli-Pack long jump while strafing (no hip twist in the dive; the hips straighten at once).
- 1.2.63 · Remove: Heli-Pack sprint (Clank's blades and sound while sprinting) and the Debug Sound finder; archived in removed-features/heli_sprint.
- 1.2.62 · Fix: head rotor no longer flashes as the sprint starts (shrunk from the first tick).
- 1.2.61 · Fix: head rotor shrunk by giving it the glide's size entries for the parts it comes out of (the glide has none of its own).
- 1.2.60 · Fix: Clank's head rotor is shrunk away while sprinting (the glide's size data takes his normal pose's for that rotor, put back after).
- 1.2.59 · Fix: Clank's head rotor is held in his normal pose with the call that sets a whole joint pose on him.
- 1.2.58 · Fix: letting go of R1 while still running folds Clank's blades away (the game only did so on stopping).
- 1.2.57 · Fix: Heli-Pack sprint plays the game's own glide loop (Ratchet's sound 2), as the game does when gliding.
- 1.2.56 · Trial: with Trace, logs the game's looping-sound code once (to play the Heli-Pack sound the game's way).
- 1.2.55 · Change: Heli-Pack sprint back to sound 43; each copy finishes under the next (no gap); Sound finder - / = tune the repeat.
- 1.2.54 · Change: Heli-Pack sprint tries Ratchet's sound 46 instead of 43.
- 1.2.53 · Fix: Heli-Pack sprint sound plays one copy at a time (restarted every 0.8 s; the game won't loop it).
- 1.2.52 · Fix: Heli-Pack sprint sound logs each start and stop, and repeats the sound if a loop is refused.
- 1.2.51 · Add: Heli-Pack sprint plays the Heli-Pack sound (Ratchet's sound 43) in a loop while sprinting.
- 1.2.50 · Change: Sound finder shows the sound's number on screen; [ back, ] next, \ again (Ratchet's sounds).
- 1.2.49 · Change: Sound finder uses the keyboard ([ Clank, ] Ratchet) instead of L3 / R3.
- 1.2.48 · Fix: Sound finder works in any standing control mode and logs every press.
- 1.2.47 · Change: Clank's sprint blades become the separate "Heli-Pack sprint" (Heli-Pack unlocked); head rotor hidden.
- 1.2.47 · Add: Debug "Sound finder" (L3 / R3 play Clank's / Ratchet's sounds by number).
- 1.2.46 · Trial: Clank plays his heli glide while R1 sprinting (setting "R1 sprint: Clank's heli blades").
- 1.2.45 · Change: stopping during a moving R1 throw eases into the ready crouch; the upper body finishes the throw.
- 1.2.44 · Change: moving throw plays the vanilla throw on the whole upper body, angled as when standing; legs keep the gait.
- 1.2.43 · Fix: isolate the full standing throw from idle animation.
- 1.2.42 · Fix: restore standing throw playback and stabilize the head.
- 1.2.42 · Fix: keep locomotion posture during moving throws.
- 1.2.41 · Fix: standing throw draws vanilla pose without idle layers.
- 1.2.41 · Trial: vanilla throw and catch above the waist when moving.
- 1.2.40 · Fix: standing throw blends into R1 sprint pose.
- 1.2.40 · Change: lengthen throw exit blend.
- 1.2.39 · Fix: quick exit from standing throw.
- 1.2.39 · Fix: idle face overlay during throw.
- 1.2.38 · Fix: instant standing wrench release.
- 1.2.37 · Fix: standing throw lean when walking.
- 1.2.36 · Change: vanilla throw and catch.
- 1.2.35 · Add: full-body standing wrench swing.
- 1.2.34 · Add: whole crouch slider. Rename: Testing menu.
- 1.2.33 · Restore: original backpedal. Archive: experimental framework.
- 1.2.32 · Fix: cap backpedal playback.
- 1.2.31 · Trial: stride matching and running upper body.
- 1.2.30 · Fix: reverse the walk cycle.
- 1.2.29 · Trial: full-body walk for backpedaling.
- 1.2.28 · Trial: walk pose on legs only.
- 1.2.27 · Fix: Quick Select sprint guard.
- 1.2.26 · Fix: duplicate standing throw sound.
- 1.2.25 · Remove: Clank sprint-tuck trial.

Earlier work is recorded in [docs-archive/HANDOFF.md](docs-archive/HANDOFF.md) and [docs-archive/LESSONS.md](docs-archive/LESSONS.md).
