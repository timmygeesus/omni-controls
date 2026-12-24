// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: how a camera of the mod's own sits and moves (owner, 1.2.318). Each camera is one
// line of numbers (a CameraStyle); the code that builds the view (game_camera.inc, "The passive camera")
// reads them only through the style in use, never as loose numbers.
//
// One line today: the passive camera's (UYA's lock-strafe camera). The game's own follow camera is the
// Active Camera (Vanilla) and isn't built here. The experimental camera (1.2.320-1.2.328: this camera at
// the vanilla camera's place, its following, and the camera on a string) is put away:
// removed-features/experimental_camera/. A new line is a new constant here and one place in game.cpp
// that picks it (g_cam).
//
// Units: game units (Ratchet is about 1.5 tall), radians, and ticks; "a tick" springs are per
// sixtieth of a second where said (worked out for the tick's length in the code).
#ifndef OMNI_RAC1_CAMERA_STYLE_H
#define OMNI_RAC1_CAMERA_STYLE_H

namespace omni_controls::rac1 {

struct CameraStyle {
    // Where it sits: it looks from `distance` straight back (along the view) from a point
    // `eye_height` above his feet: he is in the middle of the screen (but see `side`, below).
    float eye_height;
    float distance;
    float wall_gap;         // kept this far off walls (a wall cuts the distance: wall_step)
    float wall_out_accel;   // ...and it eases back out after a wall: speed up by this a tick,
    float wall_out_top;     //    up to this a tick

    // Following his height: the point springs to `eye_height` over his feet; jumps under `high_hold`
    // keep it level (above that it follows smoothly).
    float high_hold;
    // "Camera follows the ground under him" (1.2.380): how far below his feet it looks for the floor in the
    // air; past that (a gap, a long fall) the floor he left counts, as before.
    float floor_reach;
    float height_accel;     // the spring, per sixtieth of a second
    float height_top;       // its top speed, per sixtieth of a second
    float ground_pull;      // the spring this much stronger while he is on the ground

    // Turning with the stick while aiming: at the same speeds as not aiming (look_turn_top / look_tilt_top, by "Aim
    // speed"; owner 1.2.531: 100% aiming and 100% not aiming turn the same), getting up to full speed in
    // `aim_turn_time` seconds (and stopping at once): quicker than not aiming. (Until 1.2.530 UYA's own, radians a
    // tick: turn 0.05, tilt 0.03, easing up 0.006 a tick.) Looking up and down within these limits.
    float aim_turn_time;
    float tilt_down;        // (negative: down)
    float tilt_up;

    // The stick's shape: nothing inside `stick_dead` of its travel, full at `stick_full`, a curve
    // (to this power) between, so small pushes turn slowly.
    float stick_dead;
    float stick_full;
    float stick_curve;

    // The stick's turn (1.2.364, Rift Apart's, measured: docs-archive/RIFT-APART-CAMERA.md): radians a second at
    // full push and 100% "Camera speed" (not aiming) or "Aim speed" (aiming), the same for every camera since
    // 1.2.531 (Modern, Passive, aiming, and the Active Camera (Vanilla)'s sideways turn); not aiming, up to full
    // speed in `look_turn_time` seconds (and stopping at once).
    float look_turn_top;
    float look_tilt_top;
    float look_turn_time;
    // Not aiming (1.2.376, Rift Apart's, the owner's recording 2026-12-18 14-02-59): it looks at most
    // `look_tilt_up` up and `look_tilt_down` down (radians; aiming keeps tilt_up / tilt_down), slowing
    // over the last `look_limit_ease` (radians) before each; outside them (as aiming ends) it comes back
    // at its tilt speed. A push mostly one way turns only that way: the other axis counts only when it is
    // at least `look_axis_snap` of the first (a slightly crooked push doesn't tilt while turning).
    float look_tilt_up;
    float look_tilt_down;
    float look_limit_ease;
    float look_axis_snap;

    // Handing over with the game's camera: ticks easing in, and back out after.
    int blend_in;
    int blend_out;

    // Over the shoulder (the setting "Aiming view", Left/Right): while aiming, the point it looks from
    // moves `side` to Ratchet's right (or left), so he stands beside the crosshair, not under it;
    // it slides there, and between the sides, easing with this time (seconds). A wall on that side
    // pulls it in.
    float side;
    float side_ease;

    // Close (the setting "Aiming distance", Close): while aiming, it comes in to `close_distance` back
    // from a point `close_height` above his feet, easing with this time (seconds); back out after.
    float close_distance;
    float close_height;
    float close_ease;

    // Distance by angle (the setting "Camera distance follows its angle"): while not aiming, its
    // distance is `distance` times the scale of this curve at its pitch (degrees, up positive; straight
    // lines between the points, ends held). Looking up it comes in and down to the ground behind him
    // instead of going into the floor; looking down it rises a little further back. Aiming, the
    // normal distance; the change between them eases over `pitch_ease` seconds.
    struct PitchPoint {
        float pitch;
        float scale;
    };
    PitchPoint pitch_curve[7];
    float pitch_ease;

    // The helpers while not aiming (docs-archive/MODERN-CAMERA.md section 4): each waits `help_wait`
    // seconds after the camera stick or mouse was last touched, then fades in over `help_fade`; when
    // what it needs stops (he stands still) it fades out over `help_drop`. A touch stops them at once.
    float help_wait;
    float help_fade;
    float help_drop;
    float help_moving;      // he counts as moving above this flat speed (units a second)
    float help_moving_for;  // the angle settles back only once he has been moving this long (seconds; 1.2.378)

    // The angle settles back (the setting "Camera angle settles back"): the pitch eases to `settle_pitch`
    // (radians, negative: looking down), about 90% of the way in `settle_time` seconds.
    float settle_pitch;
    float settle_time;
    // "Camera looks down while gliding" (1.2.385): in the pack's glide the pitch eases down to `glide_pitch`
    // (never up to it). Centred on the height he took off from (1.2.511): halfway as he passes it, each half
    // about `glide_half_time` seconds; never quicker than `glide_quick_time` seconds from start to end.
    float glide_pitch;
    float glide_quick_time;
    float glide_half_time;
    // ...and it centres him (1.2.512): the point it looks at comes down to `glide_height` over his feet with the
    // tilt, and back up over `glide_drop_out` seconds after the glide.
    float glide_height;
    float glide_drop_out;
    // ...and its height in the air goes as the original game's camera (1.2.515; ACTIVE-CAMERA-VANILLA.md): in the
    // Heli-Pack's high jump it eases up `heli_rise` over the floor he left in `heli_rise_time` seconds, in the
    // Thruster-Pack's `thruster_rise` in `thruster_rise_time`, then follows him; in the glide it follows him.
    // It goes over to following him in `air_follow_time` seconds.
    float heli_rise;
    float heli_rise_time;
    float thruster_rise;
    float thruster_rise_time;
    float air_follow_time;

    // It follows his running (the setting "Camera follows his running (%)"; 1.2.363, Rift Apart's, measured
    // from the owner's clip: docs-archive/RIFT-APART-CAMERA.md). While he runs (the movement stick pushed at
    // least `follow_push`, 0..1) with the camera stick left alone for `follow_wait` seconds, it turns the way
    // he runs across the view, building up by `follow_ramp` (radians a second, each second) to `follow_top`
    // (radians a second) times the setting; less wanted, or none, eases down to it, from full in `follow_stop`
    // seconds (1.2.364: it drifts on a moment, as there; aiming stops it at once). By the stick's angle
    // from the camera's way: nothing under `follow_from`, faded in to `follow_full`, then by how much of
    // his running is across the view (the sine) up to straight across, full on to `follow_fade`, fading
    // out to nothing at `follow_none` (toward the camera). Radians. He runs in circles while it turns.
    float follow_top;
    float follow_ramp;
    float follow_push;
    float follow_wait;
    float follow_stop;
    float follow_from;
    float follow_full;
    float follow_fade;
    float follow_none;

    // Its distance stretches with his running (the setting "Camera distance stretches with his running";
    // 1.2.368, Rift Apart's, from the owner's clips: RIFT-APART-CAMERA.md "Distance"). While not aiming,
    // the extra distance eases (90% in about `stretch_ease` x 2.3 seconds) toward the distance times his
    // speed along the view (units a second) times `stretch_away` (running away it falls behind) or
    // `stretch_toward` (running at it, it backs off a little late: shorter), and back to none when he
    // stops (1.2.372: a share of the distance, so it stays Rift Apart's at any distance). Never under
    // `stretch_least` of the distance.
    float stretch_away;
    float stretch_toward;
    float stretch_ease;
    float stretch_least;

    // Where it sits while exploring (the setting "Camera sits closer when not aiming"; 1.2.372, Rift Apart's
    // framing: the owner's replay at rest, Ratchet 1.3 times as tall on screen there, at the same place
    // on screen): not aiming, `explore_distance` back from a point `explore_height` over his feet instead
    // of `distance` / `eye_height` (the same angle to his feet, so he stays where he was on screen,
    // only bigger); the change eases over `explore_ease` seconds (90% in about 2.3 times it).
    float explore_distance;
    float explore_height;
    float explore_ease;

    // Smooth height (the setting "Camera height moves smoothly"; 1.2.387, owner: jumping up stairs moved it
    // in little jolts): the eye's height follows its target on a critically damped spring instead of UYA's
    // (which reaches its speed within a tick and stops dead on arrival): 90% of a change in `smooth_air`
    // seconds in the air, `smooth_ground` on the ground.
    float smooth_air;
    float smooth_ground;

    // Soft walls (the setting "Camera eases round walls"; 1.2.389, owner: it pinged near walls and corners):
    // the wall test is five lines fanned out to `wall_ball` round the camera's place (a ball's width, so a
    // corner's edge is met gradually), not one; after being pushed in it stays in for `wall_hold` seconds,
    // then eases back out smoothly, 90% in `wall_out_time` seconds (UYA's: out at once from zero speed, per tick).
    float wall_ball;
    float wall_hold;
    float wall_out_time;
    // On a swing point of the Swingshot (1.2.401, owner: the camera bobbed up and down with each swing): the
    // height's smooth spring takes `swing_height_time` seconds to 90% instead of smooth_ground's, so a swing's
    // quick rise and dip mostly don't move it. The grapple keeps smooth_ground.
    float swing_height_time;
    // ...and there the camera sits `swing_back` times further back, so the swing's arc fits on screen, eased in
    // and out over `swing_back_ease` seconds (1.2.405; replaces 1.2.402-1.2.404's tilt toward him, which rocked
    // the view up and down).
    float swing_back;
    float swing_back_ease;
    float swing_back_out;  // ...and out over this (1.2.444: in became slower, out stayed)
    // ...and grabbing the first swing point the height's spring starts at `swing_catch_time` seconds, tightening to
    // swing_height_time as swing_back eases in (1.2.408: it jolted up from the jump's held height).
    float swing_catch_time;
    // ...and there the camera's distance stays `swing_rope_gap` shorter than the rope (1.2.440, owner: the camera
    // clipped into the swing point at the far end of a swing, where the point lies the rope's length straight
    // back from him toward the camera): worked out from the rope, so the point can never reach the camera.
    float swing_rope_gap;

    // A shot he steers in its own view (the Visibomb Gun's missile; "Smooth missile camera", 1.2.575): the view glides
    // from the mod's camera straight into the shot's over `shot_in` seconds, he and what he holds not drawn while it is
    // within `shot_clear` of his body (as in first person; it goes through where he stands), and back over `shot_out`
    // when the shot ended within `shot_near` units of him (the game's own distance for easing back) with its view turned
    // less than `shot_turn` (radians) from the mod's; else it cuts back.
    float shot_in;
    float shot_in_turned;  // ...as long as this when the shot goes back past the camera (between the two by the angle)
    float shot_out;
    float shot_clear;
    float shot_near;
    float shot_turn;
    // Back from a camera of the game's that blends or hands the view back (first person, a bolt crank, a scene, a
    // fixed camera, a rail; "Smooth return from the game's cameras", 1.2.601): the picture glides from the game's
    // last one to the mod's view over `game_back` seconds.
    float game_back;
};

// The passive camera (UYA's lock-strafe camera, rac3-decomp hero_eye_update / hero_camera_set;
// KNOWLEDGE.md section 6): 6 back from a point 2 over his feet, 70 degrees down / 60 up.
inline constexpr CameraStyle k_passive_camera{
    2.0f,      // eye_height
    6.0f,      // distance
    0.3f,      // wall_gap
    0.00556f,  // wall_out_accel (UYA's)
    0.333f,    // wall_out_top
    7.0f,      // high_hold (single and double jumps stay level; the packs' high jumps have their own rule: k_camera_moves)
    8.0f,      // floor_reach (1.2.380, chosen: a ledge or drop up to about four times his height)
    0.00444f,  // height_accel (UYA's)
    0.533f,    // height_top
    4.0f,      // ground_pull (1.2.316)
    0.14f,     // aim_turn_time: UYA's turn got to full speed in 8 ticks (0.05 by 0.006), 0.14 s at 60 a second
    -1.2217f,  // tilt_down: 70 degrees
    1.0472f,   // tilt_up: 60 degrees
    0.15f,     // stick_dead
    0.95f,     // stick_full
    1.5f,      // stick_curve
    // Exploring (1.2.364): Rift Apart's, measured from the owner's clip with the controller shown.
    3.31612558f,   // look_turn_top: 190 degrees a second sideways (Rift Apart 180-200)
    1.39626340f,   // look_tilt_top: 80 degrees a second up and down (1.2.377; 75 in 1.2.376, 50 before)
    0.3f,      // look_turn_time: full speed in about 0.3 s
    0.52359878f,   // look_tilt_up: 30 degrees (1.2.376; Rift Apart stops at about 30)
    -0.87266463f,  // look_tilt_down: 50 degrees (1.2.376; Rift Apart about 45-50)
    0.13962634f,   // look_limit_ease: 8 degrees (Rift Apart slows into its ends over about 0.2 s)
    0.25f,     // look_axis_snap (the owner's pushes were 12-13% crooked)
    12,        // blend_in
    30,        // blend_out
    0.7f,      // side (owner's picture, 1.2.330: Ratchet about half his height left of the crosshair)
    0.12f,     // side_ease
    4.0f,      // close_distance (1.2.532, owner: a bit closer, now Normal is 4.67; 4.5 in 1.2.383, after 1.2.331's
               // 3.5 put his feet off screen)
    1.5f,      // close_height (1.2.383, owner: a little lower; 1.7 before. His feet ~18 degrees under the middle, were ~26)
    0.2f,      // close_ease
    // pitch_curve (1.2.357, first numbers): distance at 6, and the eye's height over his feet
    // from the point 2 over them: 70 down 7.0 (8.6 up); 30 down 6.3 (5.2); level 6 (2.0); 15 up 5.0
    // (0.7); 30 up 3.2 (0.4); 45 up 2.5 (0.2); 60 up 2.0 (0.3).
    {{-70.0f, 1.167f}, {-30.0f, 1.05f}, {0.0f, 1.0f}, {15.0f, 0.833f},
     {30.0f, 0.533f}, {45.0f, 0.417f}, {60.0f, 0.333f}},
    0.25f,     // pitch_ease
    1.2f,      // help_wait (1.2.378, the owner's 14-28-13 recording: Rift Apart levelled 1.2 s after the camera
               // stick was let go; 1.5 before, the first number)
    0.15f,     // help_fade (1.2.374; was 1: Rift Apart's settle starts at once, owner's replay 2026-12-18 05-48)
    0.3f,      // help_drop
    1.0f,      // help_moving (a full run is about 5-6 units a second)
    0.9f,      // help_moving_for (1.2.378: Rift Apart, left looking down, levelled about 1 s after he began running;
               // 0.9 s after in the second case)
    -0.17453293f,  // settle_pitch: 10 degrees down
    0.6f,      // settle_time (1.2.379, owner's pick: the 14-28-13 recording took ~0.7-0.8 s, the 05-47-22 one
               // ~0.4-0.5 s; 0.45 in 1.2.374, 1 before)
    -0.52359878f,  // glide_pitch (1.2.385, chosen: 30 degrees down; Rift Apart's look-down limit is ~50)
    0.75f,     // glide_quick_time (1.2.510, owner: opened low, quick but smooth, never a snap; glide_time 2 s,
               // a spring's 90%, before)
    2.0f,      // glide_half_time (1.2.511, owner: all the way where 1.2.390-1.2.509's spring got there, 90% in 2 s
               // after he passed the take-off height; 1.2.510's glide_end_above 0.5 removed)
    0.8f,      // glide_height (1.2.512, owner: in the full glide he sat too low on the screen; about his chest,
               // from explore_height 1.5)
    0.6f,      // glide_drop_out (1.2.512, chosen)
    3.0f,      // heli_rise (1.2.515: the original's, mode 3: +3.0 over 85 ticks)
    1.4167f,   // heli_rise_time (85 sixtieths)
    3.5f,      // thruster_rise (the original's, mode 5: +3.5 over 45 ticks)
    0.75f,     // thruster_rise_time (45 sixtieths)
    0.5f,      // air_follow_time (chosen; the original: at once, on its slower spring, or a 20-tick blend)
    // The follow (1.2.363): Rift Apart's, from the owner's clip with the controller shown.
    1.65806279f,   // follow_top: 95 degrees a second (sideways, full run)
    1.22173048f,   // follow_ramp: 70 degrees a second each second (full in about 1.4 s)
    0.67f,     // follow_push (as the game reads it): 1.2.377, the owner's 14-15-38 recording: Rift Apart began
               // ~0.3 s after ours, at about 72-75% of the stick's travel; 0.67 = 72% with "Movement stick:
               // modern response". Was 0.6 (66%, 1.2.371), 0.4 (49%) before.
    0.0f,      // follow_wait (none seen: it followed 1.5 s after the camera stick, at once)
    0.15f,     // follow_stop: from full to none in 0.15 s on letting go (1.2.364; Rift Apart stops within about 0.1-0.2 s)
    // 1.2.377 (the owner's recordings, measured from the picture's sideways shift): away from the camera
    // Rift Apart turns by the sine of the angle (24 deg ~37/s, 28 ~50, 43 ~65, across ~95-100); full at
    // 136-144; none at 156-165 (diagonally toward the camera).
    0.17453293f,   // follow_from: 10 degrees (none at about 14 there)
    0.26179939f,   // follow_full: 15 (the sine from here)
    2.53072742f,   // follow_fade: 145 (was 155)
    2.70526034f,   // follow_none: 155 (was 175)
    // The stretch (1.2.368): Rift Apart's, at a full run (about 6 units a second).
    0.0566f,   // stretch_away (1.2.386, owner: as the classic camera): 6.03 back running away at Eudora's full run
               // (5.15 a second; the classic camera's 1.2.322 log); 0.0486 (Rift Apart's 1.3 times) before
    0.027f,    // stretch_toward: he grows about 1.2 times running at it (1 - 1/1.2, at 6.17 a second)
    0.25f,     // stretch_ease: there in about 0.6-0.7 s, closes in within about 0.5 s when he stops
    0.6f,      // stretch_least
    4.67f,     // explore_distance (1.2.386, owner: Ratchet the classic camera's size at rest: its 4.64 on Eudora at
               // 6.1 degrees down, 1.2.320's log; 5.75 before) (1.2.373, with OpenRAC's field of view at 100%: 1.2.372's 4.6 had been measured at
               // 120%; at 100% he was 1.25 times Rift Apart's size, feet 85% down against 77%)
    1.5f,      // explore_height: a little under the aiming 2, so his feet sit 77% down the screen as there
    0.25f,     // explore_ease
    0.5f,      // smooth_air (1.2.387, chosen: UYA's spring took ~0.3-0.6 s for a step or a ledge in the air)
    0.3f,      // smooth_ground (1.2.387: UYA's with the ground pull took ~0.3 s for 3 units)
    0.35f,     // wall_ball (1.2.389, chosen: common third-person cameras use a ball of 0.3-0.5)
    0.25f,     // wall_hold (1.2.389, chosen)
    0.6f,      // wall_out_time (1.2.389, chosen: UYA's took about a second to come out)
    0.2f,      // swing_height_time (1.2.407, owner: follow him on the swing, steadily, as the original camera; was 0.8)
    1.35f,     // swing_back (1.2.405, chosen)
    1.2f,      // swing_back_ease (1.2.444, owner: the first grab moved in too quickly; 0.6 from 1.2.405)
    0.6f,      // swing_back_out (1.2.444: the old 0.6 kept for easing out)
    0.8f,      // swing_catch_time (1.2.408, chosen)
    2.0f,      // swing_rope_gap (1.2.440, chosen: the pivot over him, the point's size, the near plane)
    0.5f,      // shot_in (1.2.575, chosen)
    0.9f,      // shot_in_turned (1.2.577, chosen)
    0.5f,      // shot_out (chosen)
    1.0f,      // shot_clear (1.2.577, chosen; 1.2 in 1.2.576: nearer, he fills the picture; 1.2.575 passed round him by 0.9)
    8.0f,      // shot_near (the game's, L00 select_camera_mode_by_hero_alignment_and_distance)
    1.57079633f,  // shot_turn: 90 degrees (chosen)
    0.75f,     // game_back (1.2.601, chosen: the game's own blend takes about a second, the vendor's glide 0.5)
};

}  // namespace omni_controls::rac1

#endif  // OMNI_RAC1_CAMERA_STYLE_H
