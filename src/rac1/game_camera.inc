// The mod's camera: the point looked from and its height, the stick and the helpers that turn the view, walls,
// the handovers to and from the game's own cameras, the missile's view, and the follow camera's hook.
//
// A part of game.cpp, which includes this file once, inside its namespace, where this code used to stand
// (1.2.619). It is compiled as game.cpp's own text and uses that file's state (hk, opt, g_cam), tables
// (k_camera_moves, k_replaced_cameras) and helpers directly. It is not a header: nothing else includes it.

// ---- His up ("Camera tilts on Magneboots walls", camera_on_magnet_walls, 1.2.729; move/up_frame.h) ----
//
// On the Magneboots' metal down is into the metal, and the game's own camera leans over with him there. The mod's works in
// axes of its own whose z is his up (hk.up): its angles, its heights, where it is and what it tests are all in them, so on
// a wall it does what it does on a floor, with nothing of its rules told about walls. What it reads of the world comes in
// through the helpers here, and what it shows goes out through camera_out. Everywhere else they are the world's own axes,
// and every helper gives back the very numbers it was given.

// Where he is, how high, and his velocity (a tick's), in the camera's axes.
void his_place(float out[3]) {
    game::peek3(hero_at(OMNI_HERO_POS), out);
    omni_up_in(&hk.up, out, out);
}
float his_height() {
    float at[3];
    his_place(at);
    return at[2];
}
void his_velocity(float out[3]) {
    game::peek3(hero_at(OMNI_HERO_VELOCITY), out);
    omni_up_in(&hk.up, out, out);
}

// OpenRAC's line test between two places in the camera's axes, the hit's place in them too.
bool camera_line(const float from[3], const float to[3], openrac_line_hit& hit, std::uint32_t what = OPENRAC_LINE_LEVEL,
                 int skip = -1) {
    float a[3], b[3];
    omni_up_out(&hk.up, from, a);
    omni_up_out(&hk.up, to, b);
    const bool answered = g_mod->collision_line(a, b, hit, what, skip);
    omni_up_in(&hk.up, hit.point, hit.point);
    return answered;
}

// A picture of the world's in the camera's axes, and one of its own out in the world.
omni_view view_in(const omni_view& v) {
    if (!hk.up.tilted) {
        return v;
    }
    float eye[3], f[3], l[3], u[3];
    omni_view_rows(&v, f, l, u);
    omni_up_in(&hk.up, v.eye, eye);
    omni_up_in(&hk.up, f, f);
    omni_up_in(&hk.up, l, l);
    return omni_view_of(eye, f, l);
}
openrac_camera camera_out(const openrac_camera& c) {
    openrac_camera w = c;
    omni_up_out(&hk.up, c.eye, w.eye);
    omni_up_out(&hk.up, c.forward, w.forward);
    omni_up_out(&hk.up, c.left, w.left);
    omni_up_out(&hk.up, c.up, w.up);
    return w;
}

float spring_step(float x, float& v, float time, float dt);  // (below)
bool in_the_air();  // (below)

// Its axes changed: everything it remembers in the old ones goes on in the new, so nothing of the picture jumps.
void up_changes_to(const omni_up& up) {
    const omni_up old = hk.up;
    const float was = his_height();
    hk.up = up;
    const float moved = his_height() - was;  // (heights: as far over his feet as they were)
    for (float* height : {&hk.look_z, &hk.took_off_at, &hk.pack_rise_from, &hk.glide_prev_z}) {
        *height += moved;  // (none of them: NAN stays NAN)
    }
    const auto carry = [&old](float at[3]) {
        omni_up_out(&old, at, at);
        omni_up_in(&hk.up, at, at);
    };
    for (float* place : {hk.wall_pivot, hk.wall_from_last, hk.fall_eye, hk.fall_v}) {
        carry(place);
    }
}

// Once a camera update, before anything is worked out in them: the axes toward his up now, eased as the game's own camera's
// up (update_camera_tracking_state: a spring of stiffness 0.015 and damping 0.2 a tick, about half a second); `at_once`:
// there now (a start, a cut). `ahead`: the way the view looks, for a turn right over (omni_up_off).
void up_step(bool at_once, const float ahead[3]) {
    constexpr float kTime = 0.53f;
    constexpr float kThere = 0.0005f, kStill = 0.005f;  // radians, a second's
    const bool metal = opt.magnet_walls && peek<std::uint8_t>(hero_at(OMNI_HERO_GRAVITY_MODE)) == G1_GRAVITY_METAL;
    float up[3] = {0.0f, 0.0f, 1.0f};
    if (metal) {
        float down[3];
        game::peek3(hero_at(OMNI_HERO_GRAVITY_DIR), down);
        const float length = std::sqrt(down[0] * down[0] + down[1] * down[1] + down[2] * down[2]);
        if (std::fabs(length - 1.0f) < 0.05f) {
            for (int i = 0; i < 3; ++i) {
                up[i] = -down[i];
            }
        }
    }
    float off[3];
    omni_up_off(&hk.up, up, ahead, off);
    const bool level = !(up[2] < 0.999999f);
    if (!hk.up.tilted && level) {
        return;
    }
    if (opt.trace && level == hk.up_leans) {
        trace_event(level ? "camera: off the metal, coming upright" : "camera: on the metal, tilting with him");
    }
    hk.up_leans = !level;
    // Fallen off a wall or a ceiling: the height goes down with him to the landing (move_follow_step), not held at the metal.
    constexpr double kSteep = 0.8;  // (his up still more than about 37 degrees off the world's: not a step off its foot)
    if (level && hk.up.axis[2][2] < kSteep && in_the_air()) {
        hk.move_following = true;
    }
    const float dt = tick_seconds();
    float far = 0.0f, speed = 0.0f;
    for (int i = 0; i < 3; ++i) {
        const float left = at_once ? 0.0f : spring_step(-off[i], hk.up_v[i], kTime, dt);  // (0 is his up)
        hk.up_v[i] = at_once ? 0.0f : hk.up_v[i];
        off[i] += left;
        far = std::fmax(far, std::fabs(left));
        speed = std::fmax(speed, std::fabs(hk.up_v[i]));
    }
    omni_up to = hk.up;
    omni_up_turn(&to, off);
    if (level && far < kThere && speed < kStill) {
        // Upright: the world's own axes again, the way the view looks the same in them.
        hk.view_yaw = std::remainder(hk.view_yaw + omni_up_level(&to), OMNI_TURN);
        hk.up_v[0] = hk.up_v[1] = hk.up_v[2] = 0.0f;
    }
    up_changes_to(to);
}

// ---- The passive camera (UYA style lock strafe) ----
//
// While the mod's camera is on (in_passive_camera()), the view is a camera of the mod's own, as UYA builds its
// own: a point looked from over Ratchet (his x and y; a height that springs to g_cam->eye_height over him, held
// through jumps: look_z_held), the stick turning and tilting the aim directly, and the view g_cam->distance
// straight back from that point along the aim, cut short by walls (eased in, held, eased back out: wall_step).
// The game's Active Camera (Vanilla) goes on under it (the stick taken from it by its turn flags 1 and 2),
// and the view eases from it when the mod's camera comes on and back to it after, so it feels like one camera
// changing its settings. The view is shown with camera_set (mods_cam_view); when the level's tick ends it is also
// written into the game's own camera and picture (write_pending_view: write_games_record, copy_to_games_picture).
// Its numbers (how far back, how high, how fast it turns, its springs) are one line of
// camera_style.h, the passive camera's; g_cam is the line in use, the one place a later choice of
// camera would set (the experimental camera did, 1.2.320-1.2.328: removed-features/experimental_camera/).
// (g_cam and g_tuned_cam are declared above set_camera_turn_speed, which reads the turn speed too, 1.2.531.)

// The aim stick: a radial dead zone, as modern third-person shooters read it. How far the stick is
// pushed in any direction counts, not each axis on its own (a dead zone per axis snapped small
// pushes onto the axes: a cross), and the direction is kept exactly. Nothing inside 0.15 of its
// travel, full at 0.95, and between them a gentle curve (to the power 1.5) so that small pushes
// turn slowly, for fine aim.

void aim_shape_radial(float& x, float& y) {
    const float r = std::sqrt(x * x + y * y);
    if (r <= g_cam->stick_dead) {
        x = y = 0.0f;
        return;
    }
    const float t = std::fmin((r - g_cam->stick_dead) / (g_cam->stick_full - g_cam->stick_dead), 1.0f);
    const float m = std::pow(t, g_cam->stick_curve);
    x = x / r * m;
    y = y / r * m;
}

// The camera stick as the mod's camera takes it (the dead zone and the curve on it), before the invert options.
void camera_stick(float& x, float& y) {
    x = peek<float>(pad_at(OMNI_PAD_ANALOG));
    y = peek<float>(pad_at(OMNI_PAD_ANALOG + 4));
    aim_shape_radial(x, y);
}

// The turn's speed eases up toward the stick's by `step` a tick and drops to it at once (a turn stops when
// the stick does). Rates and step are a tick's.
float turn_rate_step(float rate, float want, float step) {
    if (std::fabs(want) < std::fabs(rate) || want * rate < 0.0f) {
        return want;
    }
    return rate + std::fmax(-step, std::fmin(step, want - rate));
}

float smoothstep01(float w) {
    w = std::fmax(0.0f, std::fmin(1.0f, w));
    return w * w * (3.0f - 2.0f * w);
}

// A value easing toward `want` (`time`: its time constant, seconds): the value after this tick.
float eased_toward(float now, float want, float time) {
    return now + (want - now) * (1.0f - std::exp(-tick_seconds() / time));
}

// A critically damped spring's step, worked out exactly for the tick's length (no kick at the start, no dead stop
// on arrival): `x` is how far it is off its goal, `v` its speed (a second's), 90% of the way in `time` seconds.
// Returns how far off it is after `dt` seconds.
float spring_step(float x, float& v, float time, float dt) {
    const float w = 3.89f / time;
    const float ex = std::exp(-w * dt);
    const float tmp = (v + w * x) * dt;
    v = (v - w * tmp) * ex;
    return (x + tmp) * ex;
}

// `now` toward `goal` as the game's camera goes: slow at both ends, 90% in `time` seconds; `at_once`: there now.
constexpr float kGamesEase = 1.2f;  // seconds: the game's own springs (stiffness 0.003, 71 ticks of 60 a second)
void games_ease(float& now, float& v, float goal, float time, bool at_once) {
    if (at_once) {
        now = goal;
        v = 0.0f;
    }
    if (now == goal && v == 0.0f) {
        return;
    }
    now = goal + spring_step(now - goal, v, time, tick_seconds());
    if (std::fabs(now - goal) < 0.0005f && std::fabs(v) < 0.005f) {
        now = goal;
        v = 0.0f;
    }
}

// A view's pitch from its forward row's z.
float pitch_of(float forward_z) {
    return std::asin(std::fmax(-1.0f, std::fmin(1.0f, forward_z)));
}

bool in_pack_rise() {  // (in a pack's high jump: his move's height is a rise, k_camera_moves)
    return camera_move().height == MoveHeight::Rise;
}

// Is he swimming, on the surface or under it?
bool swimming() {
    const int mode = control_mode();
    return mode == G1_MODE_SWIM || mode == G1_MODE_SWIM_UNDER;
}

// Is he in the air, for the camera's height? The game counts its air frames on through the water, till he next stands on
// ground (L00 0x212E70), so in the water they alone say he never landed: a glide into it, or a pack's high jump, was
// carried on into every jump out of it, and the camera went up with him (1.2.581).
bool in_the_air() {
    return peek<int16_t>(hero_at(OMNI_HERO_AIR_FRAMES)) > 0 && !swimming();
}

// The height he took off from, for every height the camera holds or measures in the air: the floor he last stood
// on, or, out of the water, the height he swam at (1.2.574, owner: the camera went up with his jump out of the water.
// The game remembers only floors, so it was the floor he had walked or jumped in from, often higher than the water).
// Nor does it know a floor he jumped from the tick after landing on it (quick_landing).
float took_off_z() {
    return std::isfinite(hk.took_off_at) ? hk.took_off_at : peek<float>(hero_at(OMNI_HERO_LAST_GROUND_Z));
}

// A landing the game's air frames miss (1.2.620, owner: a pack long jump, a split second's glide, and the camera
// followed him all through the next long jump). A move in the air ends in standing, running or crouching a little
// above the floor, before the game's ground test clears the air frames; Jump pressed by then takes him off again on the
// next tick, so they run on from one jump into the next (the 1.2.611 log, frames 497-499). He did land: his mode says so.
bool quick_landing(int mode_before) {
    const int mode = control_mode();
    const bool flew = mode_before == G1_MODE_JUMP || mode_before == G1_MODE_FALL || mode_before == G1_MODE_LAND;
    const bool stands = mode == G1_MODE_IDLE || mode == G1_MODE_RUN || mode == G1_MODE_CROUCH;
    return flew && stands && in_the_air();
}

void pack_rise_reset();  // (below)

// Once a tick, the level's tick done.
void took_off_step() {
    if (swimming()) {
        hk.took_off_at = his_height();
    } else if (!in_the_air()) {
        hk.took_off_at = hk.up.tilted ? his_height() : NAN;  // (the game's own is a height of the world's)
    } else if (quick_landing(hk.took_off_mode)) {
        // Whatever the height was doing for the last jump ends here, and the next one is held over this floor.
        hk.took_off_at = his_height();
        pack_rise_reset();
        hk.move_follow = 0.0f;
        hk.move_following = false;
        if (opt.trace) {
            trace_event("camera: he landed, the game's air frames still counting: a new take-off height");
        }
    }
    hk.took_off_mode = control_mode();
}

// The packs' high jumps as the original game's camera (1.2.515, owner; docs-archive/ACTIVE-CAMERA-VANILLA.md,
// "Its height in the air"): the height eases up `rise` over the floor he took off from in `time` seconds,
// then follows him. One line per pack's high jump (its state); nullptr: not one.
// (k_camera_moves, 1.2.602: the lines whose height is a rise; their own table k_pack_rises until then.)
const CameraMove* pack_rise_line(int st) {
    for (const CameraMove& line : k_camera_moves) {
        if (line.mode == kAnyMove && line.state == st && line.height == MoveHeight::Rise) {
            return &line;
        }
    }
    return nullptr;
}

// Is the camera's height in the air as the original game's (with "Camera looks down while gliding")?
bool air_height_vanilla() {
    return opt.glide_look && in_the_air();
}

// Once a camera update (look_z_step), in the air: the pack's high jump in hand (hk.pack_rise_state, its
// take-off floor and seconds), and how far the height has gone over to following him (hk.air_follow, 0..1,
// in g_cam->air_follow_time). It goes over once the high jump's rise is done or he has left that jump (a glide,
// a fall), and as the glide opens (the original follows him in the glide: 1.2.384's hold left), and stays
// over till he lands, in the water too (in_the_air). Nothing of it on the ground or with the setting off.
void pack_rise_reset() {
    hk.pack_rise_state = 0;
    hk.pack_rise_for = 0.0f;
    hk.air_follow = 0.0f;
}

void air_height_step() {
    if (!air_height_vanilla()) {
        pack_rise_reset();
        return;
    }
    const float dt = tick_seconds();
    const int st = state();
    if (hk.pack_rise_state == 0 && pack_rise_line(st) != nullptr) {
        hk.pack_rise_state = st;
        hk.pack_rise_for = 0.0f;
        hk.pack_rise_from = took_off_z();
    } else if (hk.pack_rise_state != 0) {
        hk.pack_rise_for = std::fmin(100.0f, hk.pack_rise_for + dt);
    }
    bool follow = st == G1_STATE_PACK_GLIDE;
    const CameraMove* rise = pack_rise_line(hk.pack_rise_state);
    if (rise != nullptr) {
        follow = follow || st != hk.pack_rise_state || hk.pack_rise_for >= g_cam->*rise->rise_time;
    }
    if (follow) {
        hk.air_follow = g_cam->air_follow_time > 0.0f ? std::fmin(1.0f, hk.air_follow + dt / g_cam->air_follow_time)
                                                       : 1.0f;
    }
}

// The moves the camera's height follows him through till he lands, as vanilla's camera does in the wall jump (1.2.600;
// L00 0x2E65B0: the take-off height's hold ends at the first kick, eased in over 10 ticks): the lines of
// k_camera_moves with to_landing (their own table k_height_follow_moves until 1.2.602).
constexpr float kMoveFollowTime = 10.0f / 60.0f;  // vanilla's 10 ticks
// A line with its own setting (`on`: the ledge, 1.2.669) is in the table only while that is on; the others go by
// "Camera follows wall jumps".
const CameraMove* height_follow_move() {  // (its own setting: asked of the table itself)
    const CameraMove& move = camera_move_for(control_mode(), state());
    return move.to_landing && (move.on != nullptr || opt.wall_jump_follow) ? &move : nullptr;
}

// Trace: his move's line, each time it changes (which helpers the camera has now).
void move_trace() {
    const CameraMove& move = camera_move();
    if (move.name == hk.move_name) {
        return;
    }
    hk.move_name = move.name;
    if (opt.trace) {
        char text[200];
        std::snprintf(text, sizeof text, "camera: his move is %s (state 0x%X, mode 0x%X): turn %s, height %s%s, stretch %s, settle %s",
                      move.name, state(), control_mode(),
                      move.turn == MoveTurn::Stick ? "by the stick" : move.turn == MoveTurn::Flight ? "by his flight" : "none",
                      move.height == MoveHeight::Hold ? "held" : move.height == MoveHeight::Rise ? "a rise" : "follows him",
                      move.to_landing ? ", then follows him to the landing" : "", move.stretch ? "yes" : "no",
                      move.settle ? "yes" : "no");
        trace_event(text);
    }
}

// Once a camera update (look_z_step): how far the height has gone over to following him for such a move
// (hk.move_follow). It begins in the move and stays till he lands (the fall after the last kick too).
void move_follow_step() {
    move_trace();
    const CameraMove* move = height_follow_move();
    if (move != nullptr) {
        if (!hk.move_following && opt.trace) {
            trace_event(std::string("camera: its height follows him, ") + move->name);
        }
        hk.move_following = true;
    } else if (!in_the_air()) {
        hk.move_following = false;
    }
    if (!hk.move_following) {
        hk.move_follow = 0.0f;
        return;
    }
    hk.move_follow = std::fmin(1.0f, hk.move_follow + tick_seconds() / kMoveFollowTime);
}

// "Camera follows the ground under him" (1.2.380, owner: Rift Apart's camera starts up before he lands on
// a ledge, and down as he walks off one): in the air the held height is the floor straight below him (level
// and objects, within g_cam->floor_reach under his feet), not the floor he left. Nothing found (a gap, a
// long fall), or water, which is no floor (1.2.574): the floor he left, as before. Ratchet himself is skipped.
float floor_under(float hz, float left) {
    if (!opt.floor_follow || !g_mod->has_collision_line()) {
        return left;
    }
    float from[3];
    his_place(from);
    from[2] = hz + 0.5f;
    const float to[3] = {from[0], from[1], hz - g_cam->floor_reach};
    const int self = g_mod->moby_slot_of(peek<std::uint32_t>(hero_at(OMNI_HERO_MOBY)));
    openrac_line_hit hit{};
    if (camera_line(from, to, hit, OPENRAC_LINE_LEVEL | OPENRAC_LINE_MOBYS, self) && hit.hit
        && std::isfinite(hit.point[2]) && !(hit.moby < 0 && (hit.surface & G1_SURFACE_TYPE) == G1_SURFACE_WATER)) {
        // Only a higher floor counts (1.2.381, owner: jumping off a ledge Rift Apart holds the height until
        // he falls past where he took off, then follows him down: look_z_held, below, already does).
        return std::fmax(left, hit.point[2]);
    }
    return left;
}

// The eye's height: his own plus 2.0, held through small jumps, sprung. Not held in the packs' high jumps
// (owner, 1.2.339: up with him in the Heli-Pack's; 1.2.514, owner: the Thruster-Pack's too; a single or
// double jump still level). The pack's glide was not held either (1.2.337-1.2.383); since 1.2.384 (owner) it
// is held as a jump: the take-off height, up with a higher floor (floor_under), down with him once he glides
// below it, up with him past high_hold. With "Camera looks down while gliding" the packs' high jumps and the
// glide go as the original game's camera (1.2.515: pack_rise_line, air_height_step).
// In a camera of the game's the mod replaces whose line says so (k_replaced_cameras: the Swingshot's, 1.2.400),
// the height follows him straight; swimming too (1.2.574).
// The held height over a floor: level up to the hold, then up with him from there (no step at the hold).
float held_over(float hz, float base) {
    return base + g_cam->eye_height + std::fmax(0.0f, hz - (base + g_cam->high_hold));
}

float look_z_held(float hz) {
    const ReplacedCamera* replaced = replaced_now();
    const float follow = hz + g_cam->eye_height;
    const CameraMove& move = camera_move();
    // His move's height follows him (k_camera_moves: swimming, a move with no line).
    if ((replaced != nullptr && replaced->height_follows) || move.height == MoveHeight::Follow) {
        return follow;
    }
    if (air_height_vanilla()) {
        // The original game's (1.2.515): the held height (a pack's high jump: its rise, eased; else a jump's
        // hold, below) going over to following him by hk.air_follow, eased.
        float held = follow;
        const CameraMove* rise = pack_rise_line(hk.pack_rise_state);
        if (rise != nullptr) {
            const float time = g_cam->*rise->rise_time;
            const float w = time > 0.0f ? smoothstep01(hk.pack_rise_for / time) : 1.0f;
            held = hk.pack_rise_from + g_cam->eye_height + g_cam->*rise->rise * w;
        } else {
            const float base = floor_under(hz, took_off_z());
            if (std::isfinite(base) && hz >= base) {
                held = held_over(hz, base);
            }
        }
        return held + (follow - held) * smoothstep01(hk.air_follow);
    }
    if (in_the_air() && !in_pack_rise()) {
        const float base = floor_under(hz, took_off_z());
        if (std::isfinite(base) && hz >= base) {
            return held_over(hz, base);
        }
    }
    return follow;
}

// The height the eye goes to: the held one above, going over to following him in a move the height follows him
// through (move_follow_step).
float look_z_target(float hz) {
    const float held = look_z_held(hz);
    if (hk.move_follow <= 0.0f) {
        return held;
    }
    return held + (hz + g_cam->eye_height - held) * smoothstep01(hk.move_follow);
}

// Swinging (1.2.401): in a camera the mod replaces, in one of its line's swing states (k_replaced_cameras: the
// Swingshot's swing points).
bool on_swing_point() {
    const ReplacedCamera* replaced = replaced_now();
    if (replaced == nullptr) {
        return false;
    }
    const int st = state();
    return st == replaced->swing_states[0] || st == replaced->swing_states[1];
}

// The height's step, once a camera update. Its older spring (used without "Camera height moves smoothly", at the
// end below): The spring per sixtieth of a second (UYA's numbers), worked out for the tick's length (fs: a PAL
// tick is 1.2 sixtieths), so it feels the same on both discs. On the ground it is
// g_cam->ground_pull times as strong (owner 1.2.316: landing on a higher platform caught up
// sluggishly, ~0.75 s for 3 units; now ~0.3 s, a step of stairs ~0.15 s); in the air it stays UYA's, and
// the target itself is held through jumps (look_z_held), so jumps and dodges look as before.
void look_z_step(float hz) {
    air_height_step();
    move_follow_step();
    const float dz = look_z_target(hz) - hk.look_z;
    // A warp: there at once (not on a swing point, where the slow spring may trail him further).
    if (std::fabs(dz) > 8.0f && !on_swing_point()) {
        hk.look_z += dz;
        hk.look_vz = 0.0f;
        return;
    }
    const float fs = read_tick().fs;
    // The stronger pull: on the ground, in the water, in a pack's high jump (in_pack_rise()), and, with the vanilla
    // height in the air (1.2.515), once the height follows him (the glide: it has to catch up to him, then follow him down).
    // (And where the height follows him in a camera the mod replaces: the Swingshot's, 1.2.400.)
    const ReplacedCamera* replaced = replaced_now();
    // With the original game's height in the air (1.2.515): in a pack's high jump and once it follows him (the
    // glide; 1.2.512 had it below the take-off height only).
    const CameraMove& move = camera_move();
    const bool pulled = !in_the_air() || in_pack_rise()
                        || move.height == MoveHeight::Follow
                        || (replaced != nullptr && replaced->height_follows)
                        || (air_height_vanilla() && (hk.pack_rise_state != 0 || hk.air_follow > 0.0f))
                        || hk.move_follow > 0.0f;  // a move the height follows him through (the wall jump)
    if (opt.smooth_height) {
        // "Camera height moves smoothly" (1.2.387): a critically damped spring (no kick at the start, no
        // dead stop on arrival), worked out exactly for the tick's length. look_vz is then a second's.
        // On a swing point its own (swing_height_time, 1.2.401/1.2.407). Grabbing the first one (1.2.408, owner:
        // the camera jolted upward): the jump had held the height at his take-off, so the swing's quick spring
        // pulled it up at once; it starts at swing_catch_time and tightens to swing_height_time as hk.swing_back
        // eases in (swing_back_ease). Between swing points (0x2D) swing_back stays in, so no catch-up there.
        float time = pulled ? g_cam->smooth_ground : g_cam->smooth_air;
        if (on_swing_point()) {
            const float in = smoothstep01(hk.swing_back);
            time = g_cam->swing_catch_time + (g_cam->swing_height_time - g_cam->swing_catch_time) * in;
        }
        if (time > 0.0f && fs > 0.0f) {
            const float off = spring_step(-dz, hk.look_vz, time, fs / 60.0f);
            hk.look_z = look_z_target(hz) + off;
            return;
        }
    }
    const float accel = g_cam->height_accel * fs * fs * (pulled ? g_cam->ground_pull : 1.0f);
    const float top = g_cam->height_top * fs;
    const float want = std::copysign(std::fmin(top, std::sqrt(2.0f * accel * std::fabs(dz))), dz);
    hk.look_vz += std::fmax(-accel * 4.0f, std::fmin(accel * 4.0f, want - hk.look_vz));
    if (std::fabs(hk.look_vz) > std::fabs(dz) && hk.look_vz * dz > 0.0f) {
        hk.look_vz = dz;
    }
    hk.look_z += hk.look_vz;
}

// "Camera eases round walls" (1.2.389, owner: the camera pinged near walls and corners; the usual way of
// third-person cameras): the room behind him, tested with five lines from the point it looks from, one to
// the camera's place and four fanned out g_cam->wall_ball round it (a ball's width there), the nearest hit
// along the view. One thin line met a corner's edge one tick and missed it the next.
// (1.2.610: the lines start at `from`, a point on him or the point looked from: wall_from. The room is the hit's
// share of its line, of the way along the view; from the point looked from that is the same number as before.)
// The room a hit `hit_at` along the view leaves: wall_gap short of it, never under the closest distance.
float room_before(float distance, float hit_at) {
    return std::fmin(distance, std::fmax(opt.least_distance, hit_at - g_cam->wall_gap));
}

float soft_wall_room(const float from[3], const float pivot[3], const float f[3], float distance, bool& walled) {
    const float reach = distance + g_cam->wall_gap;
    float r[3] = {-f[1], f[0], 0.0f};
    const float rl = std::hypot(r[0], r[1]);
    if (rl < 0.001f) {
        r[0] = 1.0f;
        r[1] = 0.0f;
    } else {
        r[0] /= rl;
        r[1] /= rl;
    }
    const float u[3] = {r[1] * f[2] - r[2] * f[1], r[2] * f[0] - r[0] * f[2], r[0] * f[1] - r[1] * f[0]};
    const float rad = g_cam->wall_ball;
    constexpr float kFan[5][2] = {{0.0f, 0.0f}, {1.0f, 0.0f}, {-1.0f, 0.0f}, {0.0f, 1.0f}, {0.0f, -1.0f}};
    float best = reach;
    walled = false;
    for (const auto& o : kFan) {
        float to[3];
        for (int i = 0; i < 3; ++i) {
            to[i] = pivot[i] - f[i] * reach + (r[i] * o[0] + u[i] * o[1]) * rad;
        }
        openrac_line_hit hit{};
        if (camera_line(from, to, hit) && hit.hit && std::isfinite(hit.point[0])) {
            const float dx = hit.point[0] - from[0], dy = hit.point[1] - from[1], dz = hit.point[2] - from[2];
            const float lx = to[0] - from[0], ly = to[1] - from[1], lz = to[2] - from[2];
            const float line = std::sqrt(lx * lx + ly * ly + lz * lz);
            // Its share of the way along the view (the fanned lines are a little longer).
            const float along = line > 1e-4f ? std::sqrt(dx * dx + dy * dy + dz * dz) * reach / line : reach;
            if (along < best) {
                best = along;
            }
            walled = true;
        }
    }
    return walled ? room_before(distance, best) : distance;
}

// ...and how the distance used follows that room: in quickly (opt.wall_in, below; at once at 0); after being pushed in
// it stays in for g_cam->wall_hold seconds (a corner flickering in and out of the way no longer pings it),
// then eases back out on a critically damped spring, 90% in g_cam->wall_out_time (a second's numbers, the
// same on both discs; hk.wall_distance_v then a second's).
// (1.2.608, "Wall pull-in time": in at once was a jump of the whole picture when a wall cut the view suddenly: the
// owner's 1.2.607 log, 4.88 to 1.60 in one tick as he rose past an overhang. It goes in 90% of the way in
// opt.wall_in seconds; walking at a wall it trails the room by about a tenth of a unit, inside wall_gap.)
void soft_wall_step(float room, bool walled, bool free_follow) {
    const float dt = tick_seconds();
    if (room < hk.wall_distance) {
        float next = room;
        if (opt.wall_in > 0.0f && dt > 0.0f) {
            next = room + (hk.wall_distance - room) * std::exp(-3.89f * dt / opt.wall_in);
            if (next - room < 0.02f) {
                next = room;
            }
        }
        hk.wall_distance = next;
        hk.wall_distance_v = 0.0f;
        hk.wall_hold = g_cam->wall_hold;
        return;
    }
    if (walled && room <= hk.wall_distance + 0.05f) {
        hk.wall_hold = g_cam->wall_hold;  // still held in by the same wall
    }
    if (free_follow) {
        hk.wall_distance = room;
        hk.wall_distance_v = 0.0f;
        hk.wall_hold = 0.0f;
        return;
    }
    if (hk.wall_hold > 0.0f) {
        hk.wall_hold -= dt;
        hk.wall_distance_v = 0.0f;
        return;
    }
    if (g_cam->wall_out_time <= 0.0f || dt <= 0.0f) {
        hk.wall_distance = room;
        hk.wall_distance_v = 0.0f;
        return;
    }
    hk.wall_distance = std::fmin(room, room + spring_step(hk.wall_distance - room, hk.wall_distance_v, g_cam->wall_out_time, dt));
}

// "Wall look-ahead" (camera_wall_look_ahead, 1.2.608): the room there will be behind the point looked from in
// opt.wall_ahead seconds, if it goes on as it moved this tick (no further than what is in its way: he stops at a
// wall). The camera starts in toward it now, so it is there before a wall cuts the view, not after. No answer (the
// distance) standing still, after a warp, or the first tick.
float wall_room_ahead(const float from[3], const float pivot[3], const float f[3], float distance, bool& walled) {
    // (1.2.611, the owner's 1.2.610 log, both marks and f 603: at a double jump up onto a ledge the camera came
    // half way in for a second. The point on him was moved on by the look point's step, which is held level in a
    // jump, so a quarter second on it was still at his feet's height now, over the ledge he was about to clear, and
    // its lines ran into the ledge's top. Each point now goes on by its own step: he by his, rising with him.)
    const bool next_tick = hk.wall_pivot_frame + 1 == hk.frame;
    float v[3], vh[3];
    for (int i = 0; i < 3; ++i) {
        v[i] = pivot[i] - hk.wall_pivot[i];
        vh[i] = from[i] - hk.wall_from_last[i];
        hk.wall_pivot[i] = pivot[i];
        hk.wall_from_last[i] = from[i];
    }
    hk.wall_pivot_frame = hk.frame;
    const float last = hk.wall_ahead_last;
    hk.wall_ahead_last = distance;  // (no answer this tick, unless one is made below)
    const float dt = tick_seconds();
    const float step = std::sqrt(vh[0] * vh[0] + vh[1] * vh[1] + vh[2] * vh[2]);
    const float pivot_step = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
    if (!(opt.wall_ahead > 0.0f) || !next_tick || !(dt > 0.0f) || !(step >= 0.01f) || !(step <= 1.0f)
        || !(pivot_step <= 1.0f)) {
        return distance;
    }
    float ticks = opt.wall_ahead / dt;
    openrac_line_hit hit{};
    // His own way there, from the point on him (wall_from): no further than what is in it.
    const float him_far[3] = {from[0] + vh[0] * ticks, from[1] + vh[1] * ticks, from[2] + vh[2] * ticks};
    if (camera_line(from, him_far, hit) && hit.hit && std::isfinite(hit.point[0])) {
        const float dx = hit.point[0] - from[0], dy = hit.point[1] - from[1], dz = hit.point[2] - from[2];
        const float clear = std::sqrt(dx * dx + dy * dy + dz * dz) - g_cam->wall_gap;
        if (!(clear > 0.1f)) {
            return distance;
        }
        ticks = std::fmin(ticks, clear / step);
    }
    float to[3], from_then[3];
    for (int i = 0; i < 3; ++i) {
        to[i] = pivot[i] + v[i] * ticks;
        from_then[i] = from[i] + vh[i] * ticks;
    }
    bool ahead_walled = false;
    const float room = soft_wall_room(from_then, to, f, distance, ahead_walled);
    hk.wall_ahead_last = room;
    // A wall that is coming shows tick after tick: one tick's answer alone moves nothing (the less of the last two).
    const float used = std::fmax(room, last);
    walled = walled || (ahead_walled && used < distance);
    return used;
}

// "Wall test from Ratchet" (camera_wall_from_him, 1.2.610): where the wall lines start. The question is whether the
// camera sees HIM, so they start on him: the point looked from, or, where a jump's held height has left that under
// his feet, kOnHim over his feet. (The owner's 1.2.608 log, mark 1: a double jump up onto a ledge 2 higher: the point
// looked from, held at the take-off height, was half a unit under the ledge's top once he was over it, every line
// began inside the ledge, and the camera came in to its closest, under his feet, till he landed.)
void wall_from(const float pivot[3], float out[3]) {
    constexpr float kOnHim = 0.5f;  // over his feet (he is about 1.4 tall)
    out[0] = pivot[0];
    out[1] = pivot[1];
    out[2] = pivot[2];
    const float low = his_height() + kOnHim;
    const bool lifted = opt.wall_from_him && std::isfinite(low) && pivot[2] < low;
    if (lifted) {
        out[2] = low;
    }
    if (opt.trace) {
        static bool was = false;
        if (lifted != was) {
            trace_event(lifted ? "camera wall: tested from him (the point looked from is under his feet)"
                               : "camera wall: tested from the point looked from again");
            was = lifted;
        }
    }
}

// Walls cut the distance, eased in; it eases back out (soft walls: soft_wall_room / soft_wall_step). Sets
// hk.wall_distance, the distance shown. pivot: the point looked from; f: the view's way; distance: before walls.
void wall_step(const float pivot[3], const float f[3], float distance) {
    float room = distance;
    bool walled = false;
    float room_now = distance;
    if (opt.soft_walls) {
        float from[3];
        wall_from(pivot, from);
        room = soft_wall_room(from, pivot, f, distance, walled);
        room_now = room;
        room = std::fmin(room, wall_room_ahead(from, pivot, f, distance, walled));
        // (Trace) A wall cut the view suddenly: where the camera was then says whether it was seen coming.
        if (opt.trace && hk.wall_room - room_now > 1.0f) {
            char text[160];
            std::snprintf(text, sizeof text,
                          "camera wall: the room behind him cut from %.2f to %.2f in one tick; the camera is at %.2f",
                          hk.wall_room, room_now, hk.wall_distance);
            trace_event(text);
        }
    } else {  // (the older test, without "Camera eases round walls": one line)
        const float far[3] = {pivot[0] - f[0] * (distance + g_cam->wall_gap),
                              pivot[1] - f[1] * (distance + g_cam->wall_gap),
                              pivot[2] - f[2] * (distance + g_cam->wall_gap)};
        openrac_line_hit hit{};
        if (camera_line(pivot, far, hit) && hit.hit) {
            const float dx = hit.point[0] - pivot[0], dy = hit.point[1] - pivot[1], dz = hit.point[2] - pivot[2];
            room = room_before(distance, std::sqrt(dx * dx + dy * dy + dz * dz));
            walled = true;
        }
    }
    // Distance by angle: with no wall in the way and none last tick, the view follows the curve at
    // once (the walls' ease out would make it lag behind the stick when looking back down).
    const bool free_follow = opt.pitch_distance && !walled && hk.wall_distance >= hk.free_distance - 0.001f;
    hk.free_distance = distance;
    hk.wall_room = opt.soft_walls ? room_now : room;
    hk.wall_hit = walled;
    if (hk.cut_now) {  // he was warped (mods_cam_cut): the room there, at once
        hk.wall_distance = room;
        hk.wall_distance_v = 0.0f;
        hk.wall_hold = 0.0f;
    } else if (opt.soft_walls) {
        soft_wall_step(room, walled, free_follow);
    } else if (room < hk.wall_distance || free_follow) {
        hk.wall_distance = room;
        hk.wall_distance_v = 0.0f;
    } else {
        hk.wall_distance_v = std::fmin(g_cam->wall_out_top, hk.wall_distance_v + g_cam->wall_out_accel);
        hk.wall_distance = std::fmin(room, hk.wall_distance + hk.wall_distance_v);
    }
}

// Is he moving (flat speed over g_cam->help_moving units a second)? For the camera's helpers.
bool hero_moving() {
    float v[3];
    his_velocity(v);
    const float per_second = std::sqrt(v[0] * v[0] + v[1] * v[1]) * 60.0f / read_tick().fs;  // velocity is a tick's
    return std::isfinite(per_second) && per_second > g_cam->help_moving;
}

// The rule written for every helper (MODERN-CAMERA.md section 4): its level after this tick, from its
// level now and whether what it needs is there (`wants`). (Today only the settle, below, goes through it: the
// follow, the glide's look-down and games_way_turn have tests of their own.)
float helper_next(bool on, float level, bool touched, bool mouse_now, bool wants) {
    if (!on || touched || in_aiming() || hk.cam_mouse || mouse_now) {
        return 0.0f;
    }
    const float dt = tick_seconds();
    if (hk.cam_idle + dt >= g_cam->help_wait && wants) {
        return std::fmin(1.0f, level + dt / g_cam->help_fade);
    }
    return std::fmax(0.0f, level - dt / g_cam->help_drop);
}

// "Camera angle settles back" (1.2.360, MODERN-CAMERA.md step C): the helper's level this tick. Nothing
// while aiming, when the camera was touched this tick, or when the mouse was the last to turn it (mouse
// players get no helpers); fades in once g_cam->help_wait has passed since the last touch while he moves,
// and out over g_cam->help_drop when he stops.
float settle_help_next(bool touched, bool mouse_now) {
    // 1.2.378: only once he has been moving g_cam->help_moving_for (Rift Apart's: about a second's running).
    const float dt = tick_seconds();
    const bool moving = hero_moving() && hk.moving_for + dt >= g_cam->help_moving_for;
    // Not in the glide while it looks down there (1.2.385): the two would pull against each other.
    const bool glide_look = opt.glide_look && state() == G1_STATE_PACK_GLIDE;
    // Where the level asks for another tilt (level_hints_step): there, standing still too, whatever that setting is.
    const bool level = hk.level_tilt != 0.0f;
    return helper_next(opt.settle || level, hk.settle_help, touched, mouse_now,
                       ((opt.settle && moving && camera_move().settle) || level) && !glide_look);
}

// The tilt the camera rests at: its own, and what the level adds to it here (level_hints_step).
float rest_pitch() {
    const float pitch = g_cam->settle_pitch - hk.level_tilt;
    return hk.level_tilt == 0.0f ? pitch : std::fmax(g_cam->look_tilt_down, std::fmin(g_cam->look_tilt_up, pitch));
}

// "Camera looks down while gliding" (1.2.385, owner: in Rift Apart, once the Heli-Pack is on the camera
// slowly angles down over about 2 seconds and rests there; nobody glides looking straight ahead). In the
// pack's glide, not aiming, the camera stick and mouse not touching it: the pitch eases down to
// g_cam->glide_pitch, never lifting one already lower. Touching the camera stops it for that glide.
// A pure step (view_after_input runs twice a tick); mods_cam_before_update keeps hk.glide_blend / glide_prev_z /
// glide_stopped.
bool glide_looking() {
    return opt.glide_look && state() == G1_STATE_PACK_GLIDE && !in_aiming() && !opt.passive_look;
}

// ...centred on the height he took off from (1.2.511, owner: halfway as he passes that height, all the way
// where 1.2.390-1.2.509's move got there, about g_cam->glide_half_time after it; 1.2.390-1.2.509 it only
// started there, 1.2.510 was all the way there). How far it has come after this tick, 0..1 (eased, so
// halfway is half the tilt). The first half, above the last ground he stood on: it starts once he would reach
// that height within glide_half_time at the speed he sinks, and each tick he falls the rest of that half is
// shared out over the height still to fall, so it is halfway there exactly (opened late: a little quicker);
// going up (a Thruster-Pack lift) holds it. The second half, below that height: all the way glide_half_time
// after he went below it (hk.glide_below_for; opened already below: glide_half_time after opening), the rest
// shared over the time left. Never quicker than g_cam->glide_quick_time from start to end (no snap).
float glide_blend_next() {
    const float now = hk.glide_blend;
    if (!glide_looking() || now >= 1.0f) {
        return now;
    }
    const float hz = his_height();
    const float ground = took_off_z();
    const float dt = tick_seconds();
    const float half = g_cam->glide_half_time;
    if (!std::isfinite(hz) || !std::isfinite(ground) || dt <= 0.0f || half <= 0.0f) {
        return now;
    }
    float want = now;
    if (hz <= ground) {
        const float left = half - hk.glide_below_for;  // seconds until it is all the way there
        want = left <= dt ? 1.0f : now + (1.0f - now) * dt / left;
    } else if (now < 0.5f && std::isfinite(hk.glide_prev_z) && hz < hk.glide_prev_z) {
        const float drop = hk.glide_prev_z - hz;
        const bool started = now > 0.0f || hz - ground <= drop / dt * half;
        if (started) {
            want = now + (0.5f - now) * drop / (hk.glide_prev_z - ground);
        }
    }
    if (g_cam->glide_quick_time > 0.0f && dt > 0.0f) {
        want = std::fmin(want, now + dt / g_cam->glide_quick_time);
    }
    return std::fmax(now, std::fmin(1.0f, want));
}

// The move: the pitch goes the eased share of the way (smoothstep: a gentle start and arrival) that the blend
// came this tick, of what is left to g_cam->glide_pitch; at blend 1 it is there. Never lifts a pitch already
// lower. `blend` is the blend after this tick.
float glide_look_pitch(float pitch, bool touched, bool mouse_now, float& blend) {
    blend = glide_blend_next();
    const float target = g_cam->glide_pitch;
    if (!glide_looking() || hk.glide_stopped || touched || mouse_now || hk.cam_mouse || pitch <= target) {
        return pitch;
    }
    const float before = smoothstep01(hk.glide_blend), after = smoothstep01(blend);
    if (after <= before || before >= 1.0f) {
        return pitch;
    }
    return pitch + (target - pitch) * (after - before) / (1.0f - before);
}

// "Camera follows his running" (follow_rate_next, below): the angle weight (1.2.377, the owner's recordings 14-02-59 and 14-15-38): running away from the camera, by
// how much of his running is across the view (the sine of the angle: 24 degrees ~0.4, 45 ~0.7, across 1),
// faded in from follow_from to follow_full; full from across to follow_fade; none by follow_none.
float follow_weight(float off) {
    if (off >= g_cam->follow_none || off <= g_cam->follow_from) {
        return 0.0f;
    }
    if (off < 1.5707963f) {
        const float in = off < g_cam->follow_full
            ? smoothstep01((off - g_cam->follow_from) / (g_cam->follow_full - g_cam->follow_from)) : 1.0f;
        return in * std::sin(off);
    }
    if (off <= g_cam->follow_fade) {
        return 1.0f;
    }
    return smoothstep01((g_cam->follow_none - off) / (g_cam->follow_none - g_cam->follow_fade));
}

// How the camera turns with him now (k_camera_moves' turn): by the stick where he goes where it points, by the way he
// flies in the packs' long jumps (owner, 1.2.577; steered or not, 1.2.582; 1.2.382: flying straight, the movement stick
// must not turn the camera), not at all in a move whose line says so or that has no line. Never in a camera of the
// game's the mod replaces (the Swingshot's: the stick swings him).
MoveTurn move_turn() {
    return replaced_now() != nullptr ? MoveTurn::None : camera_move().turn;
}
bool camera_follows_him() { return move_turn() != MoveTurn::None; }

// How far off the camera's way he goes, + to the left; 0: nothing to follow. Running, he goes where the stick points at
// once: the stick's angle, pushed at least g_cam->follow_push. In a pack's long jump he turns slower than the stick,
// only so far, and flies on with it let go: the way he really flies, so the camera comes round behind him and stops there.
float follow_off() {
    if (move_turn() == MoveTurn::Flight) {
        float v[3];
        his_velocity(v);
        return std::isfinite(v[0]) && std::isfinite(v[1]) ? std::remainder(std::atan2(v[1], v[0]) - hk.view_yaw, OMNI_TURN) : 0.0f;
    }
    const float sx = peek<float>(pad_at(OMNI_PAD_MOVE_STICK)), sy = peek<float>(pad_at(OMNI_PAD_MOVE_STICK + 4));
    if (!std::isfinite(sx) || !std::isfinite(sy) || sx * sx + sy * sy < g_cam->follow_push * g_cam->follow_push) {
        return 0.0f;
    }
    return std::atan2(-sx, -sy);  // (stick up = y below 0, right = x above 0): 0 away, pi toward
}

// "Camera follows his running" (1.2.361; 1.2.363 Rift Apart's, measured from the owner's clip with the
// controller shown: docs-archive/RIFT-APART-CAMERA.md). The follow's turn rate after this tick (radians a
// second, + = left), from the rate now. While he runs (the movement stick pushed at least g_cam->follow_push
// and he moves) with the camera left alone (not touched this tick or for g_cam->follow_wait, not the mouse
// last, not aiming), it builds up by g_cam->follow_ramp each second toward g_cam->follow_top x the stick's
// angle weight x the setting, the way the stick points across the view (right turns it right); to a smaller
// want, none, or the other way it eases down, from full to none in g_cam->follow_stop (1.2.364: it drifts on a
// moment after letting go, as there; aiming stops it at once), and a new push builds up from 0 again. The
// stick keeps its meaning against the turning camera, so he runs in circles while it turns, as there.
float follow_rate_next(float rate, bool touched, bool mouse_now) {
    float want = 0.0f;
    const bool may = !touched && !mouse_now && !hk.cam_mouse && !in_aiming() && !in_strafing_mode();
    if (hk.level_way) {
        // The level has a way of its own to look here (level_hints_step, 1.2.725): it turns there, moving or not, in place
        // of following him (the two would pull against each other). A touch stops it for the helpers' wait.
        if (may && hk.cam_idle >= g_cam->help_wait) {
            want = std::fmax(-g_cam->follow_top, std::fmin(g_cam->follow_top, hk.level_turn));
        }
    } else if (opt.follow > 0.0f && may && hk.cam_idle >= g_cam->follow_wait && hero_moving() && camera_follows_him()) {
        const float off = follow_off();
        want = (off < 0.0f ? -1.0f : 1.0f) * g_cam->follow_top * follow_weight(std::fabs(off)) * opt.follow;
    }
    const float dt = tick_seconds();
    if (in_aiming()) {  // aiming: it stops at once
        rate = 0.0f;
    }
    const float goal = want * rate < 0.0f ? 0.0f : want;  // the other way: down to none first
    if (std::fabs(goal) < std::fabs(rate)) {  // easing down
        const float down = g_cam->follow_stop > 0.0f ? g_cam->follow_top / g_cam->follow_stop * dt : std::fabs(rate);
        return rate > goal ? std::fmax(goal, rate - down) : std::fmin(goal, rate + down);
    }
    const float step = g_cam->follow_ramp * dt;
    return want > 0.0f ? std::fmin(want, rate + step) : want < 0.0f ? std::fmax(want, rate - step) : 0.0f;
}

// "Camera turns with turning platforms" (camera_turns_with_platforms, 1.2.726), as vanilla: standing on something that
// turns, he turns with it, and the camera with him, while the camera is left alone (follow_camera_turn_and_pitch: its
// offset turns by carry_yaw while the stick is at rest). Its turn after this tick (radians a tick), eased in and out,
// where vanilla begins and stops at once. As the other turns the camera makes by itself: never aiming or strafing (at
// once), for the mouse, or in Passive.
float platform_rate_next(bool touched, bool mouse_now) {
    constexpr float kTime = 0.15f;  // seconds, its time constant (chosen)
    if (in_aiming() || in_strafing_mode()) {
        return 0.0f;
    }
    const float want = opt.platform_turn && !touched && !mouse_now && !hk.cam_mouse ? hk.platform_carry : 0.0f;
    const float rate = eased_toward(hk.platform_rate, want, kTime);
    return want == 0.0f && std::fabs(rate) < 1e-5f ? 0.0f : rate;
}

// What view_after_input (below) gives back.
struct ViewStep {
    float yaw, pitch, yaw_rate, pitch_rate;
    float players_turn; // the part of its yaw's turn the stick and the mouse made
    bool touched;       // the camera stick (past its dead zone) or the mouse turned it this tick
    bool mouse;         // ...the mouse did
    float settle_help;  // the angle-settles-back helper's level, 0..1 (settle_help_next)
    float follow_rate;  // the follow's turn after this tick, radians a second (follow_rate_next)
    float platform_rate; // the turn it makes with what he stands on, radians a tick (platform_rate_next)
    bool games_way;     // it turned toward a fixed view of the game's this tick (games_way_turn)
    float glide_blend;  // how far the glide's look-down has come after this tick, 0..1 (glide_blend_next)
};

// "Camera turns to the game's fixed views" (camera_takes_fixed_way, 1.2.609): while the game's camera is one whose
// line says so (k_replaced_cameras' `way`), the mod's camera eases its yaw and pitch to the way that camera looks
// (its record's forward row; its update runs, it is the game's current camera), 90% in kTime, its yaw no faster than kTop.
// As the other helpers: not while aiming, not for mouse players, and it waits kWait after the camera was touched.
// Leaving the box, the camera stays where it is. True when it turned.
bool games_way_turn(ViewStep& s) {
    constexpr float kWait = 0.3f, kTime = 0.6f, kTop = 3.1416f;  // seconds, seconds, radians a second (chosen)
    const ReplacedCamera* r = replaced_camera(game_camera_kind());
    if (!opt.fixed_way || r == nullptr || !r->way || s.touched || hk.cam_mouse || in_aiming() || hk.cam_idle < kWait) {
        return false;
    }
    const gaddr cam = peek<std::uint32_t>(level_at(g_disc->follow_cam));
    if (!valid(cam)) {
        return false;
    }
    float way[3];
    game::peek3(cam, way);
    omni_up_in(&hk.up, way, way);
    const auto [fx, fy, fz] = way;
    if (!std::isfinite(fx) || !std::isfinite(fy) || !std::isfinite(fz) || !(fx * fx + fy * fy > 1e-4f)) {
        return false;
    }
    const float dt = tick_seconds();
    const float k = 1.0f - std::exp(-dt / (kTime / 2.3f));
    const float round = std::remainder(std::atan2(fy, fx) - s.yaw, OMNI_TURN);
    s.yaw = std::remainder(s.yaw + std::fmax(-kTop * dt, std::fmin(kTop * dt, round * k)), OMNI_TURN);
    const float pitch = std::fmax(g_cam->tilt_down, std::fmin(g_cam->tilt_up, pitch_of(fz)));
    s.pitch += (pitch - s.pitch) * k;
    return true;
}

// The held aim after this tick's stick and mouse: what the camera's update below makes of it. A pure
// step, so the guns can be aimed with it earlier in the same tick (mods_view_this_tick). The stick
// turns at an eased rate; the mouse's turn (mouse_aim.cpp) is added straight on.
ViewStep view_after_input() {
    float x, y;
    camera_stick(x, y);
    // Where the level locks the stick (level_hints_step), it doesn't turn the camera: not aiming or strafing, and never the
    // mouse, which vanilla never had.
    if (hk.level_locks != 0 && !in_aiming() && !in_strafing_mode() && !hk.cam_mouse) {
        x = (hk.level_locks & 1) != 0 ? 0.0f : x;
        y = (hk.level_locks & 2) != 0 ? 0.0f : y;
    }
    // The same ways round as the Active Camera (Vanilla) reads them (follow_camera.c, its stick read).
    const float a = peek<int32_t>(g_mod->relocate(g_disc->cam_invert_x)) == 0 ? -x : x;
    const float b = peek<int32_t>(g_mod->relocate(g_disc->cam_invert_y)) == 0 ? y : -y;
    ViewStep s;
    const bool exploring = !in_aiming() && !opt.passive_look;
    float ax = a, by = b;
    if (exploring) {  // a push mostly one way turns only that way (1.2.376)
        if (std::fabs(ax) < g_cam->look_axis_snap * std::fabs(by)) ax = 0.0f;
        if (std::fabs(by) < g_cam->look_axis_snap * std::fabs(ax)) by = 0.0f;
    }
    // One speed for every camera (owner 1.2.531): Rift Apart's (1.2.364), a second's made a tick's, by "Camera speed"
    // while not aiming and "Aim speed" while aiming, so 100% of each turns the same (step B of MODERN-CAMERA.md).
    // Aiming gets up to full speed sooner (g_cam->aim_turn_time). The mouse has its own sensitivity. (Until 1.2.530
    // aiming, and Camera Passive all the time, turned at UYA's numbers, a tick's, by "Aim speed".)
    {
        const bool aiming = in_aiming();
        const float speed = aiming ? opt.aim_speed : opt.look_speed;
        const float dt = tick_seconds();
        const float ticks = std::fmax(1.0f, (aiming ? g_cam->aim_turn_time : g_cam->look_turn_time) / dt);  // to full
        const float yaw_top = g_cam->look_turn_top * speed * dt, pitch_top = g_cam->look_tilt_top * speed * dt;
        // Aim assist's slowdown (aim_assist.h): his own turn is slower with the crosshair on or near an enemy.
        const float assist = aiming ? aim_assist::turn_scale() : 1.0f;
        s.yaw_rate = turn_rate_step(hk.view_yaw_rate, ax * yaw_top * assist, yaw_top / ticks);
        s.pitch_rate = turn_rate_step(hk.view_pitch_rate, -by * pitch_top * assist, pitch_top / ticks);
    }
    float mouse_yaw = 0.0f, mouse_pitch = 0.0f;
    if (opt.mouse_aim) {
        mouse_aim::turn(mouse_yaw, mouse_pitch);
    }
    s.players_turn = s.yaw_rate + mouse_yaw;
    s.yaw = std::remainder(hk.view_yaw + s.players_turn, OMNI_TURN);
    float turn = s.pitch_rate + mouse_pitch;
    if (exploring) {
        // Rift Apart's ends (1.2.376): slows over the last look_limit_ease, and from outside them (aiming
        // just ended) comes back at the tilt's speed.
        const float hi = g_cam->look_tilt_up, lo = g_cam->look_tilt_down, ease = g_cam->look_limit_ease;
        const float back = g_cam->look_tilt_top * opt.look_speed * read_tick().fs / 60.0f;
        const float p = hk.view_pitch;
        if (turn > 0.0f && ease > 0.0f) turn *= std::fmax(0.0f, std::fmin(1.0f, (hi - p) / ease));
        if (turn < 0.0f && ease > 0.0f) turn *= std::fmax(0.0f, std::fmin(1.0f, (p - lo) / ease));
        if (p > hi) turn = std::fmax(hi - p, std::fmin(turn, -back));
        if (p < lo) turn = std::fmin(lo - p, std::fmax(turn, back));
    }
    s.pitch = std::fmax(g_cam->tilt_down, std::fmin(g_cam->tilt_up, hk.view_pitch + turn));
    s.mouse = mouse_yaw != 0.0f || mouse_pitch != 0.0f;
    s.touched = x != 0.0f || y != 0.0f || s.mouse;
    // Aim assist's pull (aim_assist.h): while he pushes either stick, the view turns a share of the way the enemy by
    // the crosshair moved across it. Not his own turn (players_turn), and never with both sticks at rest.
    if (in_aiming()) {
        constexpr float kPushed = 0.2f;
        const float mx = peek<float>(pad_at(OMNI_PAD_MOVE_STICK)), my = peek<float>(pad_at(OMNI_PAD_MOVE_STICK + 4));
        float pull_yaw = 0.0f, pull_pitch = 0.0f;
        if ((x != 0.0f || y != 0.0f || mx * mx + my * my > kPushed * kPushed) && aim_assist::pull(pull_yaw, pull_pitch)) {
            s.yaw = std::remainder(s.yaw + pull_yaw, OMNI_TURN);
            s.pitch = std::fmax(g_cam->tilt_down, std::fmin(g_cam->tilt_up, s.pitch + pull_pitch));
        }
    }
    // The angle settles back: the pitch eases toward rest_pitch() by the helper's level.
    s.settle_help = settle_help_next(s.touched, s.mouse);
    if (s.settle_help > 0.0f) {
        const float k = 1.0f - std::exp(-tick_seconds() / (g_cam->settle_time / 2.3f));  // 90% at 2.3 tau
        s.pitch += (rest_pitch() - s.pitch) * k * s.settle_help;
    }
    s.pitch = glide_look_pitch(s.pitch, s.touched, s.mouse, s.glide_blend);
    // It follows his running: the yaw turns the way he runs across the view.
    s.follow_rate = follow_rate_next(hk.follow_rate, s.touched, s.mouse);
    const float follow_turn = s.follow_rate * read_tick().fs / 60.0f;  // the yaw it turns the camera by this tick
    if (follow_turn != 0.0f) {
        s.yaw = std::remainder(s.yaw + follow_turn, OMNI_TURN);
    }
    // What he stands on turns: the camera with it.
    s.platform_rate = platform_rate_next(s.touched, s.mouse);
    if (s.platform_rate != 0.0f) {
        s.yaw = std::remainder(s.yaw + s.platform_rate, OMNI_TURN);
    }
    s.games_way = games_way_turn(s);
    return s;
}

// "Aiming distance" Close (owner, 1.2.331): while aiming, the passive camera comes in to
// g_cam->close_distance back from a point g_cam->close_height over his feet, easing in, and back out after.
// Lowers the point here; the caller brings its distance in by hk.close_now (1.2.369: from the distance in
// use, so it caps nothing while not aiming; it was from g_cam->distance, which held the distance by angle
// and the running stretch to 6 with Close on).
void close_step(float p[3]) {
    if (!opt.aim_close) {
        return;
    }
    const float want = in_aiming() ? 1.0f : 0.0f;
    hk.close_now = eased_toward(hk.close_now, want, g_cam->close_ease);
    if (want == 0.0f && hk.close_now < 0.001f) {
        hk.close_now = 0.0f;
    }
    hk.close_drop = hk.close_now * (g_cam->eye_height - g_cam->close_height);
    p[2] -= hk.close_drop;
}

// The distance-by-angle curve's scale at a pitch (g_cam->pitch_curve: straight lines between its points,
// its ends held).
float pitch_scale(float pitch) {
    const auto& c = g_cam->pitch_curve;
    const int n = static_cast<int>(std::size(c));
    const float deg = pitch * OMNI_DEG_PER_RAD;
    if (deg <= c[0].pitch) {
        return c[0].scale;
    }
    for (int i = 1; i < n; ++i) {
        if (deg <= c[i].pitch) {
            const float t = (deg - c[i - 1].pitch) / (c[i].pitch - c[i - 1].pitch);
            return c[i - 1].scale + (c[i].scale - c[i - 1].scale) * t;
        }
    }
    return c[n - 1].scale;
}

// "Camera distance follows its angle" (1.2.357, step 1 of the modern camera plan): while not aiming, the
// passive camera's distance before walls follows its pitch (pitch_scale): looking up it comes in and down
// to the ground behind him instead of the floor cutting it short; looking down it sits a little further
// back. Aiming, the normal distance; between them it eases over g_cam->pitch_ease.
float pitch_distance_step(float pitch, float base) {
    if (!opt.pitch_distance) {
        return base;
    }
    const float want = in_aiming() ? 0.0f : 1.0f;
    hk.pitch_now = eased_toward(hk.pitch_now, want, g_cam->pitch_ease);
    if (std::fabs(want - hk.pitch_now) < 0.001f) {
        hk.pitch_now = want;
    }
    return base * (1.0f + (pitch_scale(pitch) - 1.0f) * hk.pitch_now);
}

// Whether the passive camera sits at the closer framing ("Camera sits closer when not aiming") now: not aiming, and
// aiming with "Aim distance" Normal (owner 1.2.532: aiming as far as the Modern camera at rest); UYA and Close
// aim from distance / eye_height (Close then comes in further, close_step).
bool explore_wanted() {
    return opt.explore_framing && (!in_aiming() || opt.aim_normal);
}

// "Camera sits closer when not aiming" (1.2.372, Rift Apart's framing): while explore_wanted() the passive
// camera sits g_cam->explore_distance back from a point g_cam->explore_height over his feet (the same angle
// to his feet: he stays where he was on screen, only bigger); otherwise distance / eye_height as before;
// between them it eases over explore_ease. Lowers the point (hk.explore_drop, which mods_view_this_tick
// uses too); returns the distance to start from. Once a camera update.
float explore_step(float p[3]) {
    if (!opt.explore_framing) {
        return g_cam->distance;
    }
    const float want = explore_wanted() ? 1.0f : 0.0f;
    hk.explore_now = eased_toward(hk.explore_now, want, g_cam->explore_ease);
    if (std::fabs(want - hk.explore_now) < 0.001f) {
        hk.explore_now = want;
    }
    hk.explore_drop = hk.explore_now * (g_cam->eye_height - g_cam->explore_height);
    p[2] -= hk.explore_drop;
    return g_cam->distance + hk.explore_now * (g_cam->explore_distance - g_cam->distance);
}

// "Level camera hints" (1.2.725): the distance and the height looked from that the level asks for (level_hints_step), while
// not aiming: `base` as long as it asks, and the point moved (hk.level_drop, which mods_view_this_tick uses too). Once a
// camera update, after explore_step.
float level_frame_step(float p[3], float base) {
    const float want = in_aiming() ? 0.0f : 1.0f;
    hk.level_now = eased_toward(hk.level_now, want, g_cam->explore_ease);
    if (std::fabs(want - hk.level_now) < 0.001f) {
        hk.level_now = want;
    }
    hk.level_drop = -hk.level_look * hk.level_now;
    p[2] -= hk.level_drop;
    return base * (1.0f + (hk.level_length - 1.0f) * hk.level_now);
}

// "Camera looks down while gliding" centres him (1.2.512, owner: in the full glide he sat too low on the
// screen): the point the camera looks at comes down to g_cam->glide_height over his feet on the glide's
// blend (hk.glide_blend, eased as the tilt is: halfway at the take-off height), and goes back up over
// g_cam->glide_drop_out after the glide (or on aiming). The camera comes down with it, so the angle is
// unchanged. Lowers the point (hk.glide_drop, which mods_view_this_tick uses too). Once a camera update,
// after close_step and explore_step.
void glide_drop_step(float p[3]) {
    const float dt = tick_seconds();
    if (glide_looking()) {
        hk.glide_frame = std::fmax(hk.glide_frame, hk.glide_blend);
    } else if (g_cam->glide_drop_out > 0.0f && dt > 0.0f) {
        hk.glide_frame = std::fmax(0.0f, hk.glide_frame - dt / g_cam->glide_drop_out);
    } else {
        hk.glide_frame = 0.0f;
    }
    const float over = g_cam->eye_height - hk.close_drop - hk.explore_drop - hk.level_drop;  // the point over his feet now
    hk.glide_drop = smoothstep01(hk.glide_frame) * std::fmax(0.0f, over - g_cam->glide_height);
    p[2] -= hk.glide_drop;
}

// "Camera lowers under low ceilings" (camera_low_ceilings, 1.2.726), as vanilla (follow_camera_springs, its two lines up and
// down from him): with a ceiling within kGap over the point looked from, that point comes down to kGap under it, or to half
// way between floor and ceiling where there isn't that much room; eased as vanilla's, back up after. The camera behind him,
// a little higher than that point, was pushed in close by the ceiling. Water is no ceiling. Lowers the point
// (hk.ceiling_drop, which mods_view_this_tick uses too). Once a camera update, after every other change of the point's height.
void ceiling_step(float p[3], float hz) {
    constexpr float kGap = 0.95f;   // vanilla's (its probes: 0.95 of a sphere's reach)
    constexpr float kOnHim = 0.5f;  // the lines start this far over his feet (vanilla's)
    float goal = 0.0f;
    if (opt.low_ceilings && g_mod->has_collision_line() && replaced_now() == nullptr) {
        const float from[3] = {p[0], p[1], hz + kOnHim};
        const float up[3] = {p[0], p[1], std::fmax(p[2], from[2]) + kGap};
        const auto level_at_z = [&](const float to[3], float& z) {
            openrac_line_hit hit{};
            const bool found = camera_line(from, to, hit) && hit.hit
                               && std::isfinite(hit.point[2]) && (hit.surface & G1_SURFACE_TYPE) != G1_SURFACE_WATER;
            z = found ? hit.point[2] : z;
            return found;
        };
        float ceiling = 0.0f, floor = -INFINITY;
        if (level_at_z(up, ceiling)) {
            const float down[3] = {p[0], p[1], ceiling - 2.0f * kGap};
            if (down[2] < from[2]) {
                level_at_z(down, floor);
            }
            goal = std::fmax(0.0f, p[2] - omni_under_ceiling(p[2], floor, ceiling, kGap));
        }
    }
    const bool was = hk.ceiling_drop != 0.0f;
    games_ease(hk.ceiling_drop, hk.ceiling_v, goal, kGamesEase, hk.ceiling_snap);
    hk.ceiling_snap = false;
    if (opt.trace && was != (hk.ceiling_drop != 0.0f)) {
        char text[100];
        std::snprintf(text, sizeof text, was ? "camera: the low ceiling left" : "camera: coming down %.2f under a low ceiling",
                      goal);
        trace_event(text);
    }
    p[2] -= hk.ceiling_drop;
}

// "Camera distance stretches with his running" (1.2.368, Rift Apart's): while not aiming, the distance
// eases toward the distance x his speed along the view's way x g_cam->stretch_away (running away it falls behind)
// or stretch_toward (running at it, it lets him come a little closer), and back when he stops or the
// camera aims. Returns `distance` with it added, never under stretch_least of it. Once a camera update.
float stretch_step(float distance, float yaw) {
    if (!opt.stretch) {
        return distance;
    }
    float want = 0.0f;
    const ReplacedCamera* replaced = replaced_now();  // none where its line says so (the Swingshot's, 1.2.400)
    if (!in_aiming() && (replaced == nullptr || replaced->stretch) && camera_move().stretch) {
        const float fs = read_tick().fs;
        float v[3];
        his_velocity(v);
        const float away = (v[0] * std::cos(yaw) + v[1] * std::sin(yaw)) * 60.0f / fs;  // a second's, + = away
        if (std::isfinite(away)) {
            want = distance * away * (away > 0.0f ? g_cam->stretch_away : g_cam->stretch_toward);
        }
    }
    hk.stretch = eased_toward(hk.stretch, want, g_cam->stretch_ease);
    if (want == 0.0f && std::fabs(hk.stretch) < 0.001f) {
        hk.stretch = 0.0f;
    }
    return std::fmax(distance * g_cam->stretch_least, distance + hk.stretch);
}

// "Aiming view" Left/Right (owner, 1.2.330): while aiming, the point the passive camera looks from slides
// g_cam->side to Ratchet's right (Swap side: his left), so he stands beside the crosshair, not under it;
// out of aiming it slides back to him. A wall on that side pulls it in at once. Once a camera update,
// with the view's yaw; mods_view_this_tick uses the same distance.
void side_step(float p[3], float yaw) {
    if (!opt.side_view) {
        return;
    }
    const float want = in_aiming() ? hk.side_sign * g_cam->side : 0.0f;
    hk.side_now = eased_toward(hk.side_now, want, g_cam->side_ease);
    if (want == 0.0f && std::fabs(hk.side_now) < 0.001f) {
        hk.side_now = 0.0f;
    }
    float used = hk.side_now;
    if (used != 0.0f) {
        const float rx = std::sin(yaw), ry = -std::cos(yaw);  // his right, as the view sees it
        const float way = used > 0.0f ? 1.0f : -1.0f;
        const float reach = std::fabs(used) + g_cam->wall_gap;
        const float to[3] = {p[0] + rx * way * reach, p[1] + ry * way * reach, p[2]};
        openrac_line_hit hit{};
        if (camera_line(p, to, hit) && hit.hit) {
            const float dx = hit.point[0] - p[0], dy = hit.point[1] - p[1];
            const float room = std::fmax(0.0f, std::sqrt(dx * dx + dy * dy) - g_cam->wall_gap);
            used = way * std::fmin(std::fabs(used), room);
        }
        p[0] += rx * used;
        p[1] += ry * used;
    }
    hk.side_used = used;
}

// The weapons are aimed during Ratchet's update, but the camera (and with it the crosshair) only
// moves after it, so they were aimed with last tick's view: one tick behind when turning. With the
// passive camera's view fully in, this works out this tick's view ahead of the camera (the same stick
// step it is about to take, from where he is now) and gives it to the aiming. The camera itself is
// untouched.
void mods_view_this_tick() {
    if (!in_passive_camera() || !hk.mods_cam_on || !hk.mods_view_shown || hk.blend_w < 0.999f) {
        return;
    }
    const ViewStep next = view_after_input();
    const float cp = std::cos(next.pitch), sp = std::sin(next.pitch);
    const float cy = std::cos(next.yaw), sy = std::sin(next.yaw);
    openrac_camera v{};
    v.size = sizeof v;
    v.forward[0] = cy * cp;
    v.forward[1] = sy * cp;
    v.forward[2] = sp;
    v.left[0] = -sy;
    v.left[1] = cy;
    v.left[2] = 0.0f;
    v.up[0] = -sp * cy;
    v.up[1] = -sp * sy;
    v.up[2] = cp;
    float pivot[3];
    his_place(pivot);
    pivot[2] = hk.look_z;
    const float length = opt.aim_close ? hk.view_len : hk.wall_distance;  // close: as the view last was (close_step)
    pivot[2] -= hk.close_drop + hk.explore_drop + hk.level_drop + hk.glide_drop + hk.ceiling_drop;
    if (hk.side_used != 0.0f) {  // over the shoulder: as far to his side as the view last was (side_step)
        pivot[0] += std::sin(next.yaw) * hk.side_used;
        pivot[1] -= std::cos(next.yaw) * hk.side_used;
    }
    for (int i = 0; i < 3; ++i) {
        v.eye[i] = pivot[i] - v.forward[i] * length;
    }
    v = camera_out(v);
    lock_cam::set_view(&v);
}

// ======== Pictures: the port's, the game's own, the mod's (what the handover sections below share) ========

void restore_game_distance();  // (below)
// The one way out (mods_cam_off, below): where the picture goes.
enum class WayOut {
    AtOnce,      // to a camera of the game's own, a scene, a menu: its picture from the next one on, with its own blend or cut
    Eased,       // to the game's follow camera, at work under it: over blend_out (view_between)
    ToHeldView,  // to a view the level holds: at once, the game's camera left where the level has just put it
    IntoShot,    // to a shot he steers: the mod's camera stops, its view goes on, into the shot's (shot_camera_tick)
};
void mods_cam_off(WayOut way);

omni_view view_of(const openrac_camera& c) { return omni_view_of(c.eye, c.forward, c.left); }

// The picture on screen now (the port's last one), if there is one.
bool shown_view(openrac_camera& view) {
    view.size = sizeof view;
    return g_mod->camera_view(view);
}

openrac_camera camera_of(const omni_view& v) {
    openrac_camera c{};
    c.size = sizeof c;
    for (int i = 0; i < 3; ++i) {
        c.eye[i] = v.eye[i];
    }
    omni_view_rows(&v, c.forward, c.left, c.up);
    return c;
}

// The game's own view as its camera left it this tick, read after the level's tick. Not the port's camera_view: that is
// the view of the last picture, and the picture is built after the level's tick (run_level_main_loop L00 0x2465F8:
// handle_pause_input, then render_level_frame's BuildViewMatrices), so there it is still last tick's. On the tick he
// fires, that was the follow camera he fired from, not the shot's: the glide began from the wrong place (1.2.580). From
// the running camera's own record, so the game's easing between two cameras isn't in it.
bool games_view_now(omni_view& out) {
    const gaddr cam = peek<std::uint32_t>(level_at(g_disc->game_camera) + OMNI_GAME_CAMERA_ACTIVE);
    if (!valid(cam)) {
        return false;
    }
    float eye[3], f[3], u[3];
    for (std::uint32_t i = 0; i < 3; ++i) {
        eye[i] = peek<float>(cam + OMNI_CAMERA_EYE + 4 * i);
        f[i] = peek<float>(cam + 4 * i);
        u[i] = peek<float>(cam + OMNI_VIEW_UP + 4 * i);
    }
    const float ff = f[0] * f[0] + f[1] * f[1] + f[2] * f[2], uu = u[0] * u[0] + u[1] * u[1] + u[2] * u[2];
    if (!(std::fabs(ff - 1.0f) < 0.05f) || !(std::fabs(uu - 1.0f) < 0.05f) || !std::isfinite(eye[0] + eye[1] + eye[2])) {
        return false;
    }
    const float left[3] = {u[1] * f[2] - u[2] * f[1], u[2] * f[0] - u[0] * f[2], u[0] * f[1] - u[1] * f[0]};
    out = omni_view_of(eye, f, left);
    return true;
}

// ======== The game's own views that only interrupt play ("Camera back after the vendor", 1.2.592) ========
// A vendor: the game's mode word leaves play (playing() is false), so the mod's camera lets go and the game shows the
// vendor in its own view. Nothing has moved when the menu closes, but the mod's camera began anew there: from the way
// the game's camera looked, not the way he had been looking, easing in from the game's place while the game eased its
// own camera back as well. Instead it comes back as he left it (its angles and all it had worked out are untouched
// while it is let go), the picture gliding there from the game's last one (k_ways_in), as after a shot he steers.
// 1.2.723: the game stopped with the level still on the screen (a message, or another mod pausing the game that way):
// there is no other view, so the mod's stays up untouched (`holds`). It was let go like a vendor's: the picture jumped to
// the game's camera, and play going on, the mod's camera began anew (owner: "reorients itself jarringly").
// One line a view: the game's mode word while it is up.
struct InterruptingView {
    int mode;
    const char* name;
    // Back from it, the picture glides from the game's last one. False: that view was no picture of his play (the
    // pause menu's): the mod's camera carries on from the very picture it had, a glide under way included (1.2.604,
    // owner: pausing in a glide, it snapped).
    bool glide;
    // The level stays on the screen, stopped: the mod's view is never let go for it (picture_held).
    bool holds;
};
constexpr InterruptingView k_interrupting_views[] = {
    {G1_GAME_MODE_VENDOR, "the vendor's", true, false},
    {G1_GAME_MODE_MENU, "the pause menu's", false, false},
    {G1_GAME_MODE_MESSAGE, "a message's", false, true},
};

const InterruptingView* interrupting_view_now() {
    if (!game::hero_in_level()) {
        return nullptr;
    }
    const int mode = game::scene_mode();
    for (const InterruptingView& v : k_interrupting_views) {
        if (v.mode == mode) {
            return &v;
        }
    }
    return nullptr;
}

// Whether the game is stopped with the level still on the screen: the mod's camera neither lets go nor steps, and play
// going on, it is where it was.
bool picture_held() {
    const InterruptingView* v = opt.away_back ? interrupting_view_now() : nullptr;
    return v != nullptr && v->holds;
}

// How long after such a view the mod's camera still comes back as he left it (his ticks): past that it was let go for
// some other reason too (the game's own camera, the camera not asked for) and it begins anew.
constexpr std::uint32_t kAwayTicks = 30;

// Each pad poll (camera_out_of_play): whether such a view has the picture, and whether the mod's camera was his when it took it.
void away_watch() {
    const InterruptingView* v = opt.away_back ? interrupting_view_now() : nullptr;
    if (v != nullptr) {
        // (A held picture was never let go; one over the pause menu keeps the menu's line for the way back.)
        if (!v->holds && hk.away == nullptr && hk.ours_seen && hk.frame - hk.ours_frame <= 3) {
            hk.away = v;
            if (opt.trace) {
                trace_event(std::string("camera: ") + v->name + " view, the mod's camera kept as he left it");
            }
        }
        hk.away_frame = hk.frame;
    } else if (hk.away != nullptr && (!playing() || hk.frame - hk.away_frame > kAwayTicks)) {
        hk.away = nullptr;  // another view of the game's came after it, or the camera wasn't asked for in time
    }
}

// Such a view has just ended and the mod's camera was his when it began (asked in the camera's update).
bool away_just_over() {
    return opt.away_back && hk.away != nullptr && playing() && hk.frame - hk.away_frame <= kAwayTicks;
}

// ======== Back from any camera of the game's ("Smooth return from the game's cameras", 1.2.601) ========
// The game gives the view back to its follow camera in five ways (docs-archive/GAME-CAMERAS.md): a cut, a reset
// behind him, a blend from the last camera's picture (about a second), a hand-off (the follow camera starts where the
// last camera was) or both. The mod's camera began anew the tick after, from the follow camera's own record, in 12
// ticks: the game's blend was skipped (a snap after first person, a bolt crank, a scene, a fixed camera, a rail).
// One rule: where the game itself doesn't cut, the picture glides from the game's last one to the mod's view. The
// mod's camera still begins anew (the way the game's camera looks); a view that comes back as he left it is the
// vendor's (k_interrupting_views).
// 1.2.603 (the owner's 1.2.602 log): asked of the game's own easing, it also said yes on unpausing within a second of
// leaving first person, and the glide began from the pause menu's picture, 116 away. Now by what the mod saw itself:
// a camera of the game's was the one shown, in play, within the last few ticks (note_game_camera, each tick).
constexpr std::uint32_t kSwitchTicks = 4;  // the mod's camera is on a tick or two after the game's switch
constexpr float kBackReach = 40.0f;        // a picture further than this from him is no picture of his play: a cut

// A camera of the game's the mod doesn't replace is the one shown, in play (or a view the level holds its follow
// camera at, 1.2.724).
bool games_own_camera_shown() {
    const int kind = game_camera_kind();
    return playing() && (hk.level_view || (kind > 0 && replaced_camera(kind) == nullptr));
}

void games_pace_step();  // (below)

// After each tick: note it, and that a picture of his play has been shown.
void note_game_camera() {
    if (games_own_camera_shown()) {
        hk.game_cam_tick = hk.frame;
        hk.game_cam_seen = true;
    }
    if (!playing()) {
        return;
    }
    hk.no_picture = false;
    hk.him_shown_frame = hk.frame;
    for (std::uint32_t i = 0; i < 2; ++i) {
        hk.him_shown[i] = peek<float>(hero_at(OMNI_HERO_POS + 4 * i));
    }
    if (!hk.mods_view_shown) {
        games_pace_step();
    }
}

// ...as it was when the game's camera last had the picture, just now; else none.
float games_pace() { return hk.frame - hk.pace_frame <= kSwitchTicks ? hk.games_along : 0.0f; }

// Has the game just handed the view to this camera from another of its own, and was that a cut (or a reset behind him)?
// (The record's mark of a cut stays up as long as its camera is on, so it is only read right after the switch.)
bool game_switched_back() { return hk.game_cam_seen && hk.frame - hk.game_cam_tick <= kSwitchTicks; }
bool game_cut(gaddr cam) { return peek<std::int16_t>(cam + OMNI_CAMERA_HARD_CUT) != 0; }

// "Camera glides along with him" (camera_glides_along, 1.2.727): how much of his way over the ground the game's own camera
// goes with him, 0..1, from its last few ticks: about 1 on a grind rail, 0 for a camera that stands still (or while he
// does). A glide out of it starts with that pace. From a place that stood still, the picture stopped dead as he left a rail
// at full speed, and then caught him up. After each tick with the game's picture shown.
void games_pace_step() {
    constexpr float kSlowest = 0.02f, kJump = 2.0f;  // units a tick: he stands still / the camera cut
    constexpr float kTake = 0.25f;                   // each tick's share of the answer
    if (hk.pace_frame == hk.frame) {
        return;
    }
    const bool next = hk.pace_frame + 1 == hk.frame;
    const gaddr eye = level_at(g_disc->game_camera) + OMNI_GAME_CAMERA_EYE;
    float went = 0.0f, his = 0.0f, both = 0.0f;
    for (std::uint32_t i = 0; i < 2; ++i) {
        const float e = peek<float>(eye + 4 * i), h = peek<float>(hero_at(OMNI_HERO_POS + 4 * i));
        const float de = e - hk.pace_eye[i], dh = h - hk.pace_him[i];
        went += de * de;
        his += dh * dh;
        both += de * dh;
        hk.pace_eye[i] = e;
        hk.pace_him[i] = h;
    }
    hk.pace_frame = hk.frame;
    if (!next) {
        hk.games_along = 0.0f;
    } else if (went < kJump * kJump && his < kJump * kJump) {
        const float share = his > kSlowest * kSlowest ? std::fmax(0.0f, std::fmin(1.0f, both / his)) : 0.0f;
        hk.games_along += (share - hk.games_along) * kTake;
    }
}

// Is this picture one of his play (near him)? A glide never starts from any other.
bool view_of_his_play(const openrac_camera& v) {
    float d2 = 0.0f;
    for (std::uint32_t i = 0; i < 3; ++i) {
        const float d = v.eye[i] - peek<float>(hero_at(OMNI_HERO_POS + 4 * i));
        d2 += d * d;
    }
    return std::isfinite(d2) && d2 <= kBackReach * kBackReach;
}

// ======== The views the level holds the game's camera at ("Landing views", 1.2.724) ========
// Landing on a planet, vanilla opens on a chosen view of the place, from low down, Ratchet in front of it: no scene, but a
// small box round the spot he starts at in which the level holds the follow camera at a place until he walks out
// (docs-archive/CAMERA-ARCHITECTURE.md: 16 of the 19 levels). The follow camera is the one the game says it runs, so the
// mod's camera came on over it and eased away in 12 ticks, and the view was never seen. Now such a view has the picture as
// any camera of the game's own has, and the mod's camera glides in from it when it ends:
//   - the level lets go of it (he walks out of the box);
//   - he turns the camera, or starts to strafe or aim (vanilla ends most of them on that as well).
// Over, it stays over, whatever interrupts play in between, until he comes into a level again (camera_out_of_play).
// It is an opening view: with the mod's camera his already in this level when it takes hold, there is none (vanilla cuts
// to it).
// One line a kind of the level's camera that holds the follow camera at a place. The others (kinds 17, 18, 22) only lean
// it one way: not here.
struct LevelHeldView {
    int kind;  // the camera's kind (OMNI_CAMERA_KIND)
    int type;  // ...a swing volume's type (OMNI_SWING_VOLUME_TYPE), or -1: any
    const char* name;
};
constexpr LevelHeldView k_level_held_views[] = {
    {G1_CAMERA_AIM_VOLUME, -1, "the level's own place"},
    {G1_CAMERA_SWING_VOLUME, G1_SWING_VOLUME_CUT, "the level's own distance and way"},
};
constexpr std::uint32_t kHisAlready = 30;  // ticks the mod's camera was his in this level: past them it is no opening view
constexpr float kMouseTurned = 0.05f;      // radians of mouse turning that end it (a nudge doesn't)

// The level's volume camera that has the follow camera now.
struct LevelVolume {
    gaddr by = 0;    // 0: none
    int kind = -1;   // its kind (OMNI_CAMERA_KIND)
    int type = -1;   // a swing volume's type (-1: not one)...
    bool turns = false;  // ...and whether it turns the camera its way
};
LevelVolume level_volume(gaddr vars) {
    LevelVolume v;
    const gaddr by = peek<std::uint32_t>(vars + OMNI_CAMERA_VOLUME);
    if (!valid(by)) {
        return v;
    }
    v.by = by;
    v.kind = peek<std::int16_t>(by + OMNI_CAMERA_KIND);
    if (v.kind == G1_CAMERA_SWING_VOLUME) {
        const gaddr defs = peek<std::uint32_t>(level_at(g_disc->camera_defs));
        const int def = peek<std::int16_t>(by + OMNI_CAMERA_DEF);
        const gaddr line = defs + static_cast<gaddr>(def) * OMNI_CAMERA_DEF_SIZE;
        const gaddr params = valid(defs) && def >= 0 && valid(line) ? peek<std::uint32_t>(line + OMNI_CAMERA_DEF_PARAMS) : 0;
        if (valid(params)) {
            v.type = peek<std::int16_t>(params + OMNI_SWING_VOLUME_TYPE);
            v.turns = peek<float>(params + OMNI_SWING_VOLUME_TURN) != 0.0f;
        }
    }
    return v;
}

const LevelHeldView* level_held_view(const LevelVolume& volume) {
    for (const LevelHeldView& v : k_level_held_views) {
        if (volume.by != 0 && v.kind == volume.kind && (v.type == -1 || v.type == volume.type)) {
            return &v;
        }
    }
    return nullptr;
}

// Has he turned the camera since such a view began?
bool level_view_turned() {
    float x, y, yaw = 0.0f, pitch = 0.0f;
    camera_stick(x, y);
    if (opt.mouse_aim) {
        mouse_aim::turn(yaw, pitch);
    }
    hk.level_view_mouse += std::fabs(yaw) + std::fabs(pitch);
    return x != 0.0f || y != 0.0f || hk.level_view_mouse > kMouseTurned;
}

// In the follow camera's update, before the mod's camera looks whether it may work (the level's cameras have asked by
// then): does such a view have the picture? Returns whether the answer changed.
bool level_view_step(gaddr vars) {
    const bool was = hk.level_view;
    hk.level_view_over = false;
    if (!playing()) {
        return false;  // interrupted (a scene): as it was, when play goes on
    }
    const int kind = game_camera_kind();
    const LevelVolume volume = opt.level_views && kind == 0 && valid(vars) ? level_volume(vars) : LevelVolume{};
    const LevelHeldView* v = level_held_view(volume);
    const gaddr by = volume.by;
    const bool strafe = strafe_held();
    const char* why = "";
    if (kind != 0) {
        hk.level_view = false;  // another camera of the game's is on
        why = "another camera of the game's";
    } else if (v == nullptr) {
        hk.level_view = false;
        hk.level_view_by = 0;
        why = "the level let go of it";
    } else if (by != hk.level_view_by) {
        hk.level_view_by = by;
        hk.level_view_mouse = 0.0f;
        const bool his = hk.ours_here > kHisAlready;
        hk.level_view = !his;
        why = "the mod's camera was his already";
        if (opt.trace) {
            trace_event(std::string("camera: the level holds the view at ") + v->name
                        + (his ? ": not shown, the mod's camera was his already" : ": shown"));
        }
    } else if (hk.level_view) {
        const bool turned = level_view_turned();
        const bool strafes = strafe && !hk.level_view_strafe;
        hk.level_view = !turned && !strafes;
        why = turned ? "he turned the camera" : "he strafes";
    }
    hk.level_view_strafe = strafe;
    hk.level_view_over = was && !hk.level_view;
    if (hk.level_view_over && opt.trace) {
        trace_event(std::string("camera: the level's held view is over: ") + why);
    }
    return was != hk.level_view;
}

// ======== What the level asks of the game's camera ("Level camera hints", 1.2.725) ========
// Boxes in a level, and its scripts, ask the follow camera each tick for a distance, a height, a height to look at, a tilt,
// a turn, or its stick locked: Kerwan's ledges want it 8 back and 4 up, looking their way, its train tracks low and looking
// up at the city; Orxon's caves 4 up (docs-archive/level-cameras/cameras.txt). The game's camera rests at 4.64 back and
// 2.0 up, looking at 1.5 (G1_CAMERA_REST_*), and the mod's stands the same way off the same point. So the mod's camera
// takes the difference (move/camera.h omni_level_lean_of), added to its own framing:
//   - the distance and the point looked at ease in and out as the game's do (level_frame_step);
//   - the tilt is added to the one it rests at (rest_pitch), and the turn takes the place of following him
//     (follow_rate_next): both are helpers, so a touch of the camera stops them for a while, and never with the mouse,
//     aiming or strafing;
//   - the stick is locked where the level locks it (view_after_input).
// Only on the planets picked here, or on every one.
constexpr int k_hint_levels[] = {G1_LEVEL_KERWAN, G1_LEVEL_ORXON};

// All that is asked of the follow camera this tick. Read before its update: it clears it at the end.
struct LevelAsks {
    LevelVolume volume;
    bool distance_asked = false, height_asked = false, look_asked = false;
    omni_follow_place place = {G1_CAMERA_REST_DISTANCE, G1_CAMERA_REST_HEIGHT, G1_CAMERA_REST_LOOK, 0.0f};
    float turn = 0.0f;  // -1..1 of...
    float turn_speed = 0.0f;  // ...this, radians a tick
    int locks = 0;  // 1 the stick's turn, 2 its tilt
};
LevelAsks read_level_asks(gaddr vars) {
    LevelAsks a;
    a.volume = level_volume(vars);
    const auto goal = [&](std::uint32_t asked, std::uint32_t at, bool& flag, float& value) {
        flag = peek<std::int16_t>(vars + asked) != 0;
        value = flag ? peek<float>(vars + at) : value;
    };
    goal(OMNI_CAMERA_DISTANCE_ASKED, OMNI_CAMERA_DISTANCE_GOAL, a.distance_asked, a.place.distance);
    goal(OMNI_CAMERA_HEIGHT_ASKED, OMNI_CAMERA_HEIGHT_GOAL, a.height_asked, a.place.height);
    goal(OMNI_CAMERA_LOOK_ASKED, OMNI_CAMERA_LOOK_GOAL, a.look_asked, a.place.look);
    const float tilt = peek<float>(vars + OMNI_CAMERA_AUTO_PITCH);
    a.place.tilt = std::isfinite(tilt) ? tilt : 0.0f;
    a.turn = peek<float>(vars + OMNI_CAMERA_AUTO_YAW);
    a.turn_speed = peek<float>(vars + OMNI_CAMERA_AUTO_SPEED);
    a.locks = peek<std::int32_t>(vars + OMNI_CAMERA_TURN_FLAGS) & 3;
    return a;
}

bool level_hints_here() {
    const int level = g_mod->loaded_level();
    return opt.level_everywhere ? level >= 0
                                : std::find(std::begin(k_hint_levels), std::end(k_hint_levels), level) != std::end(k_hint_levels);
}

// Once a camera update, before the mod's camera takes its input.
void level_hints_step(gaddr vars) {
    constexpr float kTicks = 60.0f;  // the game's turn is so much a tick, the same on both discs
    constexpr std::uint32_t kTakenTicks = 10;
    const bool on = (opt.level_framing || opt.level_turn || opt.level_locks) && game_camera_kind() == 0 && !hk.up.tilted
                    && level_hints_here();  // (a level frames its floors)
    LevelAsks a = on ? read_level_asks(vars) : LevelAsks{};
    if (level_held_view(a.volume) != nullptr) {
        a = LevelAsks{};  // a landing's view, over: no hint for a camera he moves
    }
    omni_level_lean lean = omni_level_lean_of(&a.place);
    if (!opt.level_framing) {
        lean = {1.0f, 0.0f, 0.0f};
    }
    if (opt.passive_look || hk.cam_mouse) {
        lean.down = 0.0f;  // Passive never turns by itself, and no camera does for the mouse
    }
    games_ease(hk.level_length, hk.level_length_v, lean.length, kGamesEase, hk.level_snap);
    games_ease(hk.level_look, hk.level_look_v, lean.look, kGamesEase, hk.level_snap);
    games_ease(hk.level_tilt, hk.level_tilt_v, lean.down, kGamesEase, hk.level_snap);
    hk.level_snap = false;
    const float turn = a.turn * a.turn_speed * kTicks;
    hk.level_turn = opt.level_turn && std::isfinite(turn) ? turn : 0.0f;
    hk.level_way = opt.level_turn && (a.volume.turns || hk.level_turn != 0.0f);
    hk.level_locks = opt.level_locks ? a.locks : 0;
    if (!opt.trace) {
        return;
    }
    std::string taken;
    if (lean.length != 1.0f || lean.down != 0.0f || lean.look != 0.0f) {
        char b[120];
        std::snprintf(b, sizeof b, ", distance x%.2f, looking %.0f degrees further down at %+.1f", lean.length,
                      lean.down * OMNI_DEG_PER_RAD, lean.look);
        taken += b;
    }
    taken += hk.level_way ? ", its way" : "";
    taken += (hk.level_locks & 1) != 0 ? ", the stick's turn locked" : "";
    taken += (hk.level_locks & 2) != 0 ? ", the stick's tilt locked" : "";
    if (taken != hk.level_taken && hk.frame - hk.level_taken_frame >= kTakenTicks) {
        hk.level_taken = taken;
        hk.level_taken_frame = hk.frame;
        trace_event("camera: it takes the level's hints" + (taken.empty() ? std::string(": none") : taken));
    }
}

// Trace: what the level, its scripts and his state ask of the follow camera (what the mod's camera takes of it: above).
// One line when it changes, at most one each kAsksTicks.
void level_asks_trace(gaddr cam) {
    constexpr std::uint32_t kAsksTicks = 10;
    if (!opt.trace || !playing() || game_camera_kind() != 0) {
        return;
    }
    const gaddr vars = peek<std::uint32_t>(cam + OMNI_CAMERA_VARS);
    if (!valid(vars)) {
        return;
    }
    const LevelAsks a = read_level_asks(vars);
    std::string asks;
    char b[80];
    const auto number = [&](bool asked, const char* format, float value) {
        if (asked) {
            std::snprintf(b, sizeof b, format, value);
            asks += b;
        }
    };
    number(a.distance_asked, ", distance %.1f", a.place.distance);
    number(a.height_asked, ", height %.1f", a.place.height);
    number(a.look_asked, ", look height %.1f", a.place.look);
    asks += a.turn != 0.0f ? ", turning it" : "";
    number(a.place.tilt != 0.0f, ", tilt %.0f degrees", a.place.tilt * OMNI_DEG_PER_RAD);
    asks += (a.locks & 1) != 0 ? ", the stick's turn locked" : "";
    asks += (a.locks & 2) != 0 ? ", the stick's tilt locked" : "";
    std::string line = "nobody";
    if (a.volume.by != 0) {
        std::snprintf(b, sizeof b, "the level's camera %d, kind %d", peek<std::int16_t>(a.volume.by + OMNI_CAMERA_DEF),
                      a.volume.kind);
        line = b;
        if (a.volume.type >= 0) {
            line += " type " + std::to_string(a.volume.type);
        }
    }
    line += asks.empty() ? ", nothing" : asks;
    if (line == hk.level_asks || hk.frame - hk.level_asks_frame < kAsksTicks) {
        return;
    }
    hk.level_asks = line;
    hk.level_asks_frame = hk.frame;
    trace_event("camera asks: " + line);
}

// ======== The game's camera shake ("Camera shake", 1.2.724) ========
// Blasts, hard landings and heavy steps shake the game's camera: apply_camera_shake moves its picture along its own up row
// (the first shake) and forward row (the second), after everything else. The mod's view is given to OpenRAC over that
// picture, so with the mod's camera nothing ever shook. Now the view shown is moved by the same amounts, along its own rows
// (the game's sample of a tick ago: it works this tick's out after this camera's update). Only the picture: what he aims
// by, and what the mod's camera goes on from, never shakes.
int show_view(const openrac_camera& v) {
    openrac_camera shown = v;
    const gaddr shakes = level_at(g_disc->game_camera) + OMNI_GAME_CAMERA_SHAKE;
    for (std::uint32_t s = 0; opt.shake && s < 2; ++s) {
        const gaddr shake = shakes + s * OMNI_SHAKE_SIZE;
        const float off = peek<float>(shake + OMNI_SHAKE_OFFSET);
        if (peek<std::int32_t>(shake + OMNI_SHAKE_LENGTH) <= 0 || !std::isfinite(off)) {
            continue;
        }
        const float* row = s == 0 ? shown.up : shown.forward;
        for (std::uint32_t i = 0; i < 3; ++i) {
            shown.eye[i] += row[i] * off;
        }
    }
    return g_mod->api().camera_set(g_mod->handle(), &shown);
}

// ======== The handover check (Trace; owner, 1.2.605) ========
// Every camera problem the owner found sat at a handover between the mod's camera and one of the game's: the game's
// blend starting from a picture that wasn't the mod's (the mirrored row, 1.2.604), the mod's camera starting from one
// that wasn't shown (the pause menu's, 1.2.603). The check measures both at every handover and writes one line,
// "camera handover check: ...", with PROBLEM in it when the two pictures are further apart than a picture's step
// (kCheckFar, kCheckRound) and the game didn't mean a cut. It changes nothing in play.
constexpr float kCheckFar = 0.3f;     // units between the two eyes
constexpr float kCheckRound = 5.0f;   // degrees between the two ways they look

void handover_check_line(const char* what, const float eye_a[3], const float fwd_a[3], const float eye_b[3],
                         const float fwd_b[3], bool meant_cut) {
    float d2 = 0.0f, dot = 0.0f, la = 0.0f, lb = 0.0f;
    for (std::uint32_t i = 0; i < 3; ++i) {
        d2 += (eye_a[i] - eye_b[i]) * (eye_a[i] - eye_b[i]);
        dot += fwd_a[i] * fwd_b[i];
        la += fwd_a[i] * fwd_a[i];
        lb += fwd_b[i] * fwd_b[i];
    }
    const float away = std::sqrt(d2);
    const float len = std::sqrt(la * lb);
    const float round = len > 1e-6f ? std::acos(std::fmax(-1.0f, std::fmin(1.0f, dot / len))) * OMNI_DEG_PER_RAD : 0.0f;
    const bool apart = !(away <= kCheckFar) || !(round <= kCheckRound);
    char text[320];
    std::snprintf(text, sizeof text,
                  "camera handover check: %s: %.2f away, %.1f degrees round (up %+.2f; state 0x%X, mode 0x%X, game camera %d)%s",
                  what, away, round, eye_b[2] - eye_a[2], state(), control_mode(), game_camera_kind(),
                  !apart ? ": ok" : meant_cut ? ": a cut, as the game's" : ": PROBLEM");
    trace_event(text);
}

// After each tick: the first tick a camera of the game's is his after the mod's was. Does the game's picture start
// from the mod's last one?
void handover_check_out() {
    const int kind = game_camera_kind();
    const bool game_has_it = games_own_camera_shown();
    const bool first = game_has_it && !hk.check_game_was;
    hk.check_game_was = game_has_it;
    if (!opt.trace || !first || !hk.ours_seen || hk.frame - hk.ours_frame > 2) {
        return;
    }
    const gaddr game = level_at(g_disc->game_camera);
    float eye[3], fwd[3];
    for (std::uint32_t i = 0; i < 3; ++i) {
        eye[i] = peek<float>(game + OMNI_GAME_CAMERA_EYE + 4 * i);
        fwd[i] = peek<float>(game + OMNI_GAME_CAMERA_ROWS + 4 * i);
    }
    const bool blending = peek<std::int16_t>(game + OMNI_GAME_CAMERA_BLEND) != 0;
    char what[96];
    std::snprintf(what, sizeof what, "into the game's camera %d, its first picture from the mod's last", kind);
    handover_check_line(what, hk.mods_view.eye, hk.mods_view.forward, eye, fwd, !blending);
}

// In the camera's update, the mod's camera beginning: the picture on screen now, for handover_check_in.
void handover_check_begin() {
    hk.check_in = false;
    openrac_camera last{};
    if (!opt.trace || !shown_view(last)) {
        return;
    }
    hk.check_in = true;
    for (std::uint32_t i = 0; i < 3; ++i) {
        hk.check_last_eye[i] = last.eye[i];
        hk.check_last_fwd[i] = last.forward[i];
    }
}

// ...and the mod's first picture: does it start from that one? (After a cut or a reset of the game's it needn't.)
void handover_check_in(const openrac_camera& shown) {
    if (!hk.check_in) {
        return;
    }
    hk.check_in = false;
    const bool cut = hk.cut_now || (valid(hk.follow_cam) && game_cut(hk.follow_cam));
    handover_check_line("back to the mod's camera, its first picture from the last one shown", hk.check_last_eye,
                        hk.check_last_fwd, shown.eye, shown.forward, cut);
}

// ======== A shot he steers in its own view ("Smooth missile camera", 1.2.575) ========
// The Visibomb Gun (k_g1_launched_shots, data/weapons.h): firing it, the game cuts to an orbit camera sitting on the
// missile and skips its follow camera's update, which the mod's camera rides; the shot over, it cuts back to its follow
// camera, made anew. So with the mod's camera the picture stood still a tick, jumped to the missile, and afterwards
// showed the game's own place for a tick (the follow camera is back only after his update has asked for it) and slid
// from there to the mod's, the way he aimed forgotten. Instead:
//   - going in, the view glides from where it was into the missile's (shot_camera_tick), straight: the missile stays
//     where it is on the picture and only comes nearer (move/view_ease.h). The way goes through where he stands, so he
//     isn't drawn while it does, as in first person (1.2.575 went round him: "it moves briefly to the left"). The stick
//     steers the missile as the view gets there, not from the first tick, so a push he was running with doesn't lean it.
//     The gun is below the crosshair's line and beside it, so the way to its missile led down and aside ("moves briefly
//     to the left and then follows"): aimed by the crosshair, the missile leaves along the view (lock_cam) and is slid
//     onto its line while the view goes in, so that goes straight ahead and nowhere else (1.2.577). Outside the aim
//     camera the game sends it the way he faces, and the view had to turn to that first ("as soon as I fire it, it turns
//     to the right and then moves to the missile"): now it leaves level the way the camera looks (1.2.579);
//   - coming back, the mod's camera is as he left it, at once (mods_cam_before_update: nothing of it moved while he stood
//     steering), gliding there from the missile's last view when that was close by (k_ways_in, glide_out_of_shot), else a cut.

// He and what he holds not drawn while the glide's view is at his body: the game's own flag, which first person sets.
// Drawn again once it is past him, or whatever ends the glide (asked every tick, after the level's).
void shot_hide_him(bool hide) {
    if (hide) {
        poke<std::uint8_t>(hero_at(OMNI_HERO_HIDDEN), 1);
    } else if (hk.shot_hides_him) {
        poke<std::uint8_t>(hero_at(OMNI_HERO_HIDDEN), 0);
    }
    hk.shot_hides_him = hide;
}

bool shot_at_his_body(const omni_view& v) {
    constexpr float kTall = 1.4f;  // to the top of his head
    const float feet[3] = {peek<float>(hero_at(OMNI_HERO_POS)), peek<float>(hero_at(OMNI_HERO_POS + 4)),
                           peek<float>(hero_at(OMNI_HERO_POS + 8))};
    return omni_view_near(v.eye, feet, kTall) < g_cam->shot_clear;
}

// Whether the shot's view has just ended and the mod's camera was his when he fired (asked in the camera's update, the
// tick after the last he steered).
bool shot_just_over() {
    return opt.shot_glide && hk.shot_from_mods && hk.shot_frame != 0 && hk.frame - hk.shot_frame <= 2;
}

// Leaving along the view: how far off the view's own line (from its eye, the way the shot flies: its own angles, since
// its camera looks 15 degrees below them) the shot begins. Not aimed (outside the aim camera) it flies level, below the
// view's line: only how far to the side.
void shot_off_the_line(const omni_view& game) {
    const gaddr shot = peek<std::uint32_t>(hero_at(OMNI_HERO_STEERED_SHOT));
    omni_view way = game;
    way.roll = 0.0;
    if (valid(shot)) {
        way.yaw = peek<float>(shot + OMNI_MOBY_ANGLES + 8);
        way.pitch = -peek<float>(shot + OMNI_MOBY_PITCH);
    }
    float f[3], l[3], u[3], ahead = 0.0f;
    omni_view_rows(&way, f, l, u);
    for (int i = 0; i < 3; ++i) {
        ahead += (game.eye[i] - hk.shot_from.eye[i]) * f[i];
    }
    const bool along = lock_cam::shot_goes_along_view(), level = lock_cam::shot_goes_level();
    const float aside = (game.eye[0] - hk.shot_from.eye[0]) * l[0] + (game.eye[1] - hk.shot_from.eye[1]) * l[1];
    for (int i = 0; i < 3; ++i) {
        hk.shot_off[i] = !along ? 0.0f : level ? l[i] * aside : game.eye[i] - hk.shot_from.eye[i] - f[i] * ahead;
        hk.shot_at[i] = game.eye[i] - hk.shot_off[i];
    }
}

// The shot slid onto the view's line as far as the view has come (`w`). False: it has gone off (or is gone).
bool slide_shot(float w) {
    const G1LaunchedShot* line = g1_steered_shot(state());
    const gaddr shot = peek<std::uint32_t>(hero_at(OMNI_HERO_STEERED_SHOT));
    const gaddr vars = line != nullptr && valid(shot) ? peek<std::uint32_t>(shot + OMNI_MOBY_DATA) : 0;
    if (!valid(vars) || peek<int32_t>(vars + line->left) < 0) {
        return false;
    }
    for (std::uint32_t i = 0; i < 3; ++i) {
        poke<float>(shot + OMNI_MOBY_POS + 4 * i, peek<float>(shot + OMNI_MOBY_POS + 4 * i) - hk.shot_off[i] * (w - hk.shot_slid));
    }
    hk.shot_slid = w;
    return true;
}

// Trace: the first two seconds of a shot, a line a tick, glide or not: the view shown, the game's own, the shot and him.
void shot_trace(const omni_view& shown, const omni_view& game, float w) {
    if (!opt.trace || hk.shot_ticks > 120) {
        return;
    }
    const gaddr shot = peek<std::uint32_t>(hero_at(OMNI_HERO_STEERED_SHOT));
    float at[3] = {}, pitch = 0.0f, yaw = 0.0f;
    int left = 0;
    if (valid(shot)) {
        game::peek3(shot + OMNI_MOBY_POS, at);
        pitch = peek<float>(shot + OMNI_MOBY_PITCH);
        yaw = peek<float>(shot + OMNI_MOBY_ANGLES + 8);
        const G1LaunchedShot* line = g1_steered_shot(state());
        const gaddr vars = peek<std::uint32_t>(shot + OMNI_MOBY_DATA);
        left = line != nullptr && valid(vars) ? peek<int32_t>(vars + line->left) : 0;
    }
    char text[420];
    std::snprintf(text, sizeof text, "missile camera: tick %d, %s %.2f, eye %.2f %.2f %.2f yaw %.1f pitch %.1f roll %.1f | "
                  "the game's %.2f %.2f %.2f yaw %.1f pitch %.1f roll %.1f | missile %.2f %.2f %.2f yaw %.1f pitch %.1f left %d | "
                  "him %.2f %.2f %.2f hidden %d stick %.2f %.2f",
                  hk.shot_ticks, hk.shot_in ? "gliding" : "the game's view", w, shown.eye[0], shown.eye[1], shown.eye[2],
                  shown.yaw * 57.29578, shown.pitch * 57.29578, shown.roll * 57.29578, game.eye[0], game.eye[1], game.eye[2],
                  game.yaw * 57.29578, game.pitch * 57.29578, game.roll * 57.29578, at[0], at[1], at[2], yaw * 57.29578,
                  pitch * 57.29578, left, peek<float>(hero_at(OMNI_HERO_POS)), peek<float>(hero_at(OMNI_HERO_POS + 4)),
                  peek<float>(hero_at(OMNI_HERO_POS + 8)), peek<std::uint8_t>(hero_at(OMNI_HERO_HIDDEN)),
                  peek<float>(hero_at(OMNI_HERO_STICK_X)), peek<float>(hero_at(OMNI_HERO_STICK_Y)));
    trace_event(text);
}

// After the level's tick, while he steers the shot: the game's view of it is made; the mod's is held over it, gliding
// into it. This tick's picture is built after this, so the view given is the one for where the shot is now.
void shot_camera_tick() {
    const bool steers = opt.shot_glide && playing() && g1_steers_shot(state());
    shot_hide_him((hk.glide.on || (steers && hk.shot_in)) && playing()
                  && shot_at_his_body(hk.glide.on ? hk.glide.shown : hk.shot_shown));
    if (!steers) {
        hk.shot_in = false;
        return;
    }
    omni_view game{};
    if (!g_mod->has_camera() || !games_view_now(game)) {
        if (hk.shot_in) {
            mods_cam_off(WayOut::AtOnce);
        }
        return;
    }
    const bool first = hk.shot_frame == 0 || hk.frame - hk.shot_frame > 1;
    hk.shot_frame = hk.frame;
    hk.games_eye_dirty = false;  // (the game's camera's place is its own: it makes it afresh each tick here)
    hk.shot_ticks = first ? 0 : hk.shot_ticks + 1;
    if (first) {
        if (opt.trace && !hk.mods_view_shown) {
            trace_event(std::string("missile camera: no glide, the mod's view wasn't shown (its camera ")
                        + (hk.mods_cam_on ? "on)" : "off)"));
        }
        hk.shot_from_mods = hk.mods_cam_on;
        hk.shot_in = hk.mods_view_shown;
        mods_cam_off(WayOut::IntoShot);
        hk.shot_for = 0.0f;
        if (hk.shot_in) {
            hk.shot_from = view_of(hk.mods_view);
            hk.shot_slid = 0.0f;
            shot_off_the_line(game);
            // The game's own easing into the shot's camera, if it started one, ended here: the glide is instead of it.
            const gaddr blend = level_at(g_disc->game_camera) + OMNI_GAME_CAMERA_BLEND;
            const int easing = peek<std::int16_t>(blend);
            poke<std::int16_t>(blend, 0);
            const double turn = std::fabs(std::remainder(game.yaw - hk.shot_from.yaw, 6.283185307179586));
            hk.shot_time = g_cam->shot_in + (g_cam->shot_in_turned - g_cam->shot_in) * static_cast<float>(turn / 3.141592653589793);
            if (opt.trace) {
                char text[200];
                std::snprintf(text, sizeof text, "missile camera: gliding %sinto the shot's view, %.1f degrees round, slid %.2f %.2f %.2f, the game's easing %d",
                              lock_cam::shot_goes_along_view() ? "straight " : "", turn * 57.29578, -hk.shot_off[0],
                              -hk.shot_off[1], -hk.shot_off[2], easing);
                trace_event(text);
            }
        }
    }
    hk.shot_shown = game;
    if (!hk.shot_in) {
        shot_trace(game, game, 1.0f);
        return;
    }
    const omni_view games_own = game;
    // Its view on the view's line already: the slide so far taken out, then all of it put in.
    for (int i = 0; i < 3; ++i) {
        game.eye[i] += hk.shot_off[i] * (hk.shot_slid - 1.0f);
    }
    hk.shot_for += tick_seconds();
    const float w = smoothstep01(hk.shot_for / std::fmax(0.01f, hk.shot_time));
    if (!slide_shot(w)) {
        if (opt.trace) {
            trace_event("missile camera: the glide ends, the missile went off");
        }
        mods_cam_off(WayOut::AtOnce);  // it hit something already: the shot's own view
        return;
    }
    const omni_view shown = omni_view_into(&hk.shot_from, hk.shot_at, &game, w);
    const openrac_camera out = camera_of(shown);
    if (w >= 1.0f || show_view(out) != OPENRAC_HOOK_OK) {
        if (opt.trace) {
            trace_event(w >= 1.0f ? "missile camera: the glide is there" : "missile camera: the glide ends, OpenRAC refused the view");
        }
        mods_cam_off(WayOut::AtOnce);  // the shot's own view from here
        return;
    }
    shot_trace(shown, games_own, w);
    hk.shot_shown = shown;
    hk.mods_view = out;
    shot_hide_him(shot_at_his_body(shown));
    // The missile reads the stick in its next update, before the game reads the pad again: his push grows with the view.
    for (const gaddr stick : {hero_at(OMNI_HERO_STICK_X), hero_at(OMNI_HERO_STICK_Y)}) {
        poke<float>(stick, peek<float>(stick) * w);
    }
}

// ======== The one glide into the mod's camera's view ========
// The mod's camera is at work already; the picture comes over to it from another one.

// It begins, from `from` over `time` seconds; `into`: back out of a shot he steered; `along`: how much of his way the place
// it starts from goes with him; `to`: the trace's words.
void glide_begin(const omni_view& from, float time, bool into, float along, const char* to) {
    hk.shot_from_mods = false;
    hk.shot_in = false;
    hk.glide = {};
    hk.glide.on = true;
    hk.glide.into = into;
    hk.glide.from = hk.glide.shown = from;
    hk.glide.along = opt.glide_along ? along : 0.0f;
    // (The picture is the last tick's, and so is his place in it.)
    const bool last = hk.frame - hk.him_shown_frame <= 1;
    for (std::uint32_t i = 0; i < 2; ++i) {
        hk.glide.him[i] = last ? hk.him_shown[i] : peek<float>(hero_at(OMNI_HERO_POS + 4 * i));
    }
    hk.glide.time = time;
    hk.glide.to = to;
}

// Back out of a shot: gliding only from near him, not much turned and with nothing between; else a cut.
bool glide_out_of_shot(const omni_view& to) {
    const omni_view& from = hk.glide.from;
    const float d[3] = {from.eye[0] - peek<float>(hero_at(OMNI_HERO_POS)),
                        from.eye[1] - peek<float>(hero_at(OMNI_HERO_POS + 4)),
                        from.eye[2] - peek<float>(hero_at(OMNI_HERO_POS + 8))};
    const double turn = std::fabs(std::remainder(to.yaw - from.yaw, 6.283185307179586));
    openrac_line_hit hit{};
    const bool close = d[0] * d[0] + d[1] * d[1] + d[2] * d[2] < g_cam->shot_near * g_cam->shot_near
                       && turn < g_cam->shot_turn;
    const bool walled = close && g_mod->collision_line(to.eye, from.eye, hit, OPENRAC_LINE_LEVEL, -1) && hit.hit;
    if (opt.trace) {
        trace_event(close && !walled ? "missile camera: gliding back to the camera as he left it"
                                     : "missile camera: back to the camera as he left it");
    }
    return close && !walled;
}

// The view to show, from the camera's own (mods_cam_view, once a camera update), both in the camera's axes. Where it comes
// from is a picture of the world's.
openrac_camera glide_step(const openrac_camera& mods) {
    if (!hk.glide.on) {
        return mods;
    }
    const omni_view to = view_of(mods);
    omni_view from = view_in(hk.glide.from);
    if (hk.glide.done == 0.0f && hk.glide.into) {
        if (!glide_out_of_shot(view_of(camera_out(mods)))) {
            hk.glide.on = false;
            return mods;
        }
    } else if (hk.glide.done == 0.0f && opt.trace) {
        char text[200];
        std::snprintf(text, sizeof text, "camera: gliding back to %s, from %.2f away, %.1f degrees round", hk.glide.to,
                      std::sqrt((to.eye[0] - from.eye[0]) * (to.eye[0] - from.eye[0])
                                + (to.eye[1] - from.eye[1]) * (to.eye[1] - from.eye[1])
                                + (to.eye[2] - from.eye[2]) * (to.eye[2] - from.eye[2])),
                      std::fabs(std::remainder(to.yaw - from.yaw, 6.283185307179586)) * 57.29578);
        trace_event(text);
    }
    hk.glide.done += tick_seconds();
    const float w = smoothstep01(hk.glide.done / std::fmax(0.01f, hk.glide.time));
    if (w >= 1.0f) {
        hk.glide.on = false;
        return mods;
    }
    if (hk.glide.along > 0.0f) {
        omni_view with_him = hk.glide.from;
        for (std::uint32_t i = 0; i < 2; ++i) {
            with_him.eye[i] += (peek<float>(hero_at(OMNI_HERO_POS + 4 * i)) - hk.glide.him[i]) * hk.glide.along;
        }
        from = view_in(with_him);
    }
    const omni_view shown = hk.glide.into ? omni_view_into(&to, from.eye, &from, 1.0f - w)  // (the way in, backward)
                                          : omni_view_ease(&from, &to, w);
    const openrac_camera picture = camera_of(shown);
    hk.glide.shown = hk.up.tilted ? view_of(camera_out(picture)) : shown;
    return picture;
}

// ======== One way in: the mod's camera comes on (1.2.727, docs-archive/CAMERA-ARCHITECTURE.md step 5) ========
// Every time the mod's camera gets the picture, from whatever had it, goes through this table: the first line that is so
// now says which way the camera looks and how the picture comes over. Each case had its own flags and tests before, and
// what no one had thought of jumped. A new case is a new line.
enum class Look {
    AsLeft,   // as he left it: nothing of it moved meanwhile
    Shown,    // as the picture does (the mod's own view)
    Games,    // as the game's camera does; every eased value begins anew
    Resting,  // ...but at the tilt the mod's camera rests at
};
enum class Come {
    GoOn,   // the very picture it had, a glide under way included
    Cut,    // there at once
    Ease,   // from the game's follow camera, at work under it (view_between), over blend_in
    Glide,  // from the picture on the screen (glide_step), over `time`
    Into,   // ...as the way into a shot, backward
};
struct WayIn {
    const char* from;           // what had the picture
    bool (*now)(gaddr cam);
    Look look;
    Come come;
    Come aiming;                // ...while he aims
    float CameraStyle::*time;   // a glide's; none: as short as blend_in
    const char* to;             // the glide's words for the trace
};
bool from_pause(gaddr) { return away_just_over() && !hk.away->glide; }
bool from_vendor(gaddr) { return away_just_over(); }
bool from_shot(gaddr) { return shot_just_over(); }
bool from_own_view(gaddr) { return hk.mods_view_shown; }  // (easing out)
bool from_own_view_kept(gaddr) { return hk.mods_view_shown && opt.picture_in; }
bool from_level_view(gaddr) { return hk.level_view_over; }
bool from_cut(gaddr cam) { return opt.cuts && (hk.no_picture || (game_switched_back() && game_cut(cam))); }
bool from_games_camera(gaddr cam) { return opt.game_back && game_switched_back() && !game_cut(cam); }
bool from_games_easing(gaddr) {  // the game's follow camera, the game still easing to it from another
    return opt.picture_in && peek<std::int16_t>(level_at(g_disc->game_camera) + OMNI_GAME_CAMERA_BLEND) != 0;
}
bool from_follow_camera(gaddr) { return true; }
constexpr WayIn k_ways_in[] = {
    {"a shot he steered", from_shot, Look::AsLeft, Come::Into, Come::Into, &CameraStyle::shot_out, ""},
    {"the pause menu", from_pause, Look::AsLeft, Come::GoOn, Come::GoOn, nullptr, ""},
    {"the vendor", from_vendor, Look::AsLeft, Come::Glide, Come::Glide, &CameraStyle::shot_out, "the camera as he left it"},
    {"the mod's own view, easing out", from_own_view_kept, Look::Shown, Come::Glide, Come::Glide, nullptr,
     "the mod's camera again"},
    {"the mod's own view, easing out", from_own_view, Look::Shown, Come::Ease, Come::Ease, nullptr, ""},
    {"a view the level held", from_level_view, Look::Resting, Come::Glide, Come::Ease, &CameraStyle::game_back,
     "the mod's camera from the game's"},
    {"a cut of the game's", from_cut, Look::Resting, Come::Cut, Come::Cut, nullptr, ""},
    {"another camera of the game's", from_games_camera, Look::Games, Come::Glide, Come::Glide, &CameraStyle::game_back,
     "the mod's camera from the game's"},
    {"the game's follow camera, still easing", from_games_easing, Look::Games, Come::Glide, Come::Glide, nullptr,
     "the mod's camera from the game's"},
    {"the game's follow camera", from_follow_camera, Look::Games, Come::Ease, Come::Ease, nullptr, ""},
};

// The view's angles from a way of the world's, in the camera's axes.
void look_the_way(const float world[3]) {
    float way[3];
    omni_up_in(&hk.up, world, way);
    hk.view_yaw = std::atan2(way[1], way[0]);
    hk.view_pitch = pitch_of(way[2]);
}

// Where he is now, the camera at rest there: what eases by what he did before begins anew (a start, a cut).
void eased_values_anew() {
    pack_rise_reset();
    hk.move_follow = 0.0f;
    hk.move_following = false;
    hk.look_z = look_z_target(his_height());
    hk.look_vz = 0.0f;
    hk.settle_help = 0.0f;
    hk.follow_rate = 0.0f;
    hk.stretch = 0.0f;
    hk.glide_frame = 0.0f;
    hk.level_snap = true;
    hk.ceiling_snap = true;
}
// ...and the framing.
void framing_anew() {
    const bool aims = in_aiming(), there = hk.cut_now;  // (a cut: over his shoulder and close already, if he aims)
    hk.wall_distance = g_cam->distance;
    hk.wall_distance_v = 0.0f;
    hk.wall_hold = 0.0f;
    hk.side_now = there && aims && opt.side_view ? hk.side_sign * g_cam->side : 0.0f;
    hk.side_used = 0.0f;
    hk.close_now = there && aims && opt.aim_close ? 1.0f : 0.0f;
    hk.close_drop = 0.0f;
    hk.pitch_now = aims ? 0.0f : 1.0f;
    hk.free_distance = g_cam->distance;
    hk.cam_idle = 0.0f;
    hk.explore_now = explore_wanted() ? 1.0f : 0.0f;
    hk.explore_drop = hk.explore_now * (g_cam->eye_height - g_cam->explore_height);
    hk.level_now = aims ? 0.0f : 1.0f;
    hk.glide_drop = 0.0f;
}

// The mod's camera comes on (mods_cam_before_update): the one way in, by the table above.
void mods_cam_begin(gaddr cam) {
    const WayIn* way = std::find_if(std::begin(k_ways_in), std::end(k_ways_in), [cam](const WayIn& w) { return w.now(cam); });
    Come come = in_aiming() ? way->aiming : way->come;
    // The picture a glide starts from: the shot's last, else the one on the screen; never one that isn't of his play.
    omni_view from{};
    if (come == Come::Into) {
        from = hk.shot_shown;
    } else if (way->look == Look::Shown) {
        from = view_of(hk.mods_view);
    } else if (come == Come::Glide) {
        openrac_camera last{};
        if (shown_view(last) && view_of_his_play(last)) {
            from = view_of(last);
        } else {
            come = way->look == Look::AsLeft || opt.cuts ? Come::Cut : Come::Ease;
        }
    }
    if (opt.trace) {
        constexpr const char* kCome[] = {"goes on", "a cut", "eased in", "a glide", "a glide out of it"};
        trace_event(std::string("camera: the mod's comes on from ") + way->from + ": " + kCome[static_cast<int>(come)]);
    }
    if (!hk.mods_view_shown && come != Come::GoOn) {
        handover_check_begin();
    }
    float games_way[3];
    hk.cut_now = come == Come::Cut && way->look != Look::AsLeft;  // (all of it there at once: wall_step, the rest's tilt)
    switch (way->look) {
        case Look::AsLeft:
            break;
        case Look::Shown:
            look_the_way(hk.mods_view.forward);
            break;
        case Look::Games:
        case Look::Resting:
            game::peek3(cam, games_way);
            up_step(true, games_way);
            look_the_way(games_way);
            eased_values_anew();
            framing_anew();
            break;
    }
    if (hk.level_view_over && way->now == from_level_view) {
        // The view the level held looked up from low down: the tilt is the rest's; and the game's camera is given its own
        // distance, not that view's, when it is next his.
        hk.view_pitch = g_cam->settle_pitch;
        const gaddr vars = peek<std::uint32_t>(cam + OMNI_CAMERA_VARS);
        hk.saved_distance = peek<float>(vars + OMNI_CAMERA_DISTANCE_DEFAULT);
        hk.saved_orbit[0] = hk.saved_distance;
        hk.saved_orbit[1] = hk.saved_orbit[2] = 0.0f;
    }
    if (come == Come::GoOn) {
        hk.glide.on = hk.kept_glide;  // (no tick of his passed: as it was, to the number)
    } else if (come == Come::Ease) {
        hk.blend_ticks = way->look == Look::Shown ? hk.blend_ticks : 0;
        hk.blend_w = way->look == Look::Shown ? hk.blend_w : 0.0f;
    } else {
        hk.blend_ticks = g_cam->blend_in;  // the mod's view alone, under the glide or at once
        hk.blend_w = 1.0f;
        if (way->look == Look::AsLeft) {
            hk.look_z = look_z_target(his_height());
            hk.look_vz = 0.0f;
        }
        hk.glide.on = false;
        if (come != Come::Cut) {
            const float time = way->time != nullptr ? g_cam->*way->time : static_cast<float>(g_cam->blend_in) * tick_seconds();
            // The mod's own view went with him; the game's as its camera did; a view that interrupted play stood still.
            const float along = way->look == Look::Shown ? 1.0f : way->look == Look::AsLeft ? 0.0f : games_pace();
            glide_begin(from, time, come == Come::Into, along, way->to);
        }
    }
    if (way->look == Look::AsLeft) {
        hk.away = nullptr;
    }
    hk.view_pitch = std::fmax(g_cam->tilt_down, std::fmin(g_cam->tilt_up, hk.view_pitch));
    hk.view_yaw_rate = hk.view_pitch_rate = 0.0f;
    hk.players_turn = 0.0f;
    hk.platform_rate = 0.0f;
    hk.fall_on = false;
}

// ======== A warp ("Camera faces his way after a warp", camera_faces_warps, 1.2.726) ========
// A teleporter, a respawn, a taxi: the game puts him somewhere else (place_hero) and, where it means a new start, its
// camera straight behind him in a cut (init_camera_system). The mod's camera went on from the way it had looked before:
// out of a teleporter it could look him in the face. Now it makes the same cut.
//
// Whether that has just happened: the game wrote its follow camera's record since the mod did when the last tick ended
// (nothing else does before the camera's update; what carries him moves its place, never its way), marked it a cut, and he is
// further off than he could have gone in a tick. A warp that leaves the game's camera alone leaves the mod's too.
bool warp_seen(gaddr cam) {
    constexpr float kFar = 2.0f;       // his top speed is 52 a second, about 1 a tick
    constexpr float kTurned = 0.002f;  // the record's way, one of its three numbers
    const gaddr written = hk.record_cam;
    hk.record_cam = 0;
    float gone = 0.0f, turned = 0.0f, length = 0.0f;
    for (std::uint32_t i = 0; i < 3; ++i) {
        const float at = peek<float>(hero_at(OMNI_HERO_POS + 4 * i));
        gone += (at - hk.warp_from[i]) * (at - hk.warp_from[i]);
        hk.warp_from[i] = at;
        const float f = peek<float>(cam + 4 * i);
        turned = std::fmax(turned, std::fabs(f - hk.record_fwd[i]));
        length += f * f;
    }
    return opt.warp_cut && hk.mods_cam_on && written == cam && gone > kFar * kFar && turned > kTurned
           && std::fabs(length - 1.0f) < 0.05f && peek<std::int16_t>(cam + OMNI_CAMERA_HARD_CUT) != 0;
}

// The cut: the way the game's camera looks (his), and every eased value at rest where he is now. The tilt is given once
// the level's hints there are known (mods_cam_before_update); in Passive it stays the player's.
void mods_cam_cut(gaddr cam, gaddr vars) {
    float games_way[3];
    game::peek3(cam, games_way);
    up_step(true, games_way);
    const float pitch = hk.view_pitch;
    look_the_way(games_way);
    hk.view_pitch = pitch;
    hk.view_yaw_rate = hk.view_pitch_rate = 0.0f;
    hk.platform_rate = 0.0f;
    hk.swing_back = 0.0f;
    hk.fall_on = false;
    hk.glide.on = false;
    hk.blend_ticks = g_cam->blend_in;
    hk.blend_w = 1.0f;
    hk.took_off_at = his_height();  // (the game counts him in the air for a tick or two, over the floor he came from)
    eased_values_anew();
    // The game's camera begins afresh too: this is what it gets back when it is next his.
    hk.saved_distance = peek<float>(vars + OMNI_CAMERA_DISTANCE);
    game::peek3(vars + OMNI_CAMERA_ORBIT, hk.saved_orbit);
    hk.distance_saved = true;
    if (opt.trace) {
        char text[120];
        std::snprintf(text, sizeof text, "camera: he was warped, a cut to behind him (looking %.1f degrees)",
                      hk.view_yaw * OMNI_DEG_PER_RAD);
        trace_event(text);
    }
}

// This tick's stick, mouse and helpers into the view's angles, and the timers that go by them (how long the camera
// has been left alone, how long he has moved, the glide's look down).
void mods_cam_take_input() {
    const ViewStep next = view_after_input();
    hk.view_yaw_rate = next.yaw_rate;
    hk.view_pitch_rate = next.pitch_rate;
    hk.view_yaw = next.yaw;
    hk.view_pitch = next.pitch;
    hk.settle_help = next.settle_help;
    hk.follow_rate = next.follow_rate;
    if (opt.trace && (next.platform_rate != 0.0f) != (hk.platform_rate != 0.0f)) {
        trace_event(next.platform_rate != 0.0f ? "camera: turning with what he stands on" : "camera: no longer turning with it");
    }
    hk.platform_rate = next.platform_rate;
    hk.players_turn = next.players_turn;
    hk.glide_blend = next.glide_blend;
    if (opt.trace) {
        static bool was_way = false;
        if (next.games_way != was_way) {
            trace_event(next.games_way ? "camera: turning to the game's fixed view" : "camera: the game's fixed view let go");
            was_way = next.games_way;
        }
    }
    if (next.touched) {
        hk.cam_idle = 0.0f;
        hk.cam_mouse = next.mouse;
    } else {
        hk.cam_idle = std::fmin(100.0f, hk.cam_idle + tick_seconds());
    }
    hk.moving_for = hero_moving() ? std::fmin(100.0f, hk.moving_for + tick_seconds()) : 0.0f;
    if (glide_looking()) {  // "Camera looks down while gliding": his height, and whether the camera was touched
        hk.glide_prev_z = his_height();
        if (hk.glide_prev_z <= took_off_z()) {
            hk.glide_below_for = std::fmin(100.0f, hk.glide_below_for + tick_seconds());
        }
        hk.glide_stopped = hk.glide_stopped || next.touched;
    } else {
        hk.glide_blend = 0.0f;
        hk.glide_prev_z = NAN;
        hk.glide_below_for = 0.0f;
        hk.glide_stopped = false;
    }
}

// In the Active Camera (Vanilla)'s update, before it reads the stick: while the mod's camera is on (aiming or not), the
// stick steps the held aim and the camera is told to leave the stick (its turn flags 1 and 2).
void mods_cam_before_update(gaddr cam) {
    // The game's camera has its own place back (the mod's view was shown last frame, even if it
    // was let go or refused since).
    if (hk.games_eye_dirty) {
        hk.games_eye_dirty = false;
        const gaddr eye = level_at(g_disc->game_camera) + OMNI_GAME_CAMERA_EYE;
        for (std::uint32_t i = 0; i < 3; ++i) {
            poke<float>(eye + 4 * i, hk.games_eye[i]);
        }
    }
    const gaddr vars = peek<std::uint32_t>(cam + OMNI_CAMERA_VARS);
    // The game's follow camera is back, or the level has taken or let go of it, only since his update looked (hk's views).
    if (level_view_step(vars) || shot_just_over()) {
        hk.camera_view = passive_camera_active();
        hk.blocks_view = modes_can_work();
    }
    const bool on = in_passive_camera() && playing() && valid(vars);
    hk.follow_cam = cam;
    hk.follow_cam_frame = hk.frame;
    if (!on && picture_held()) {
        return;  // the game stopped within this tick: the view stays (mods_cam_view)
    }
    if (!on) {
        if (hk.mods_cam_on) {
            mods_cam_off(hk.level_view ? WayOut::ToHeldView : WayOut::Eased);
        }
        return;
    }
    if (!hk.mods_cam_on && !hk.distance_saved) {
        hk.saved_distance = peek<float>(vars + OMNI_CAMERA_DISTANCE);
        game::peek3(vars + OMNI_CAMERA_ORBIT, hk.saved_orbit);
        hk.distance_saved = true;
    }
    hk.cut_now = warp_seen(cam);
    if (!hk.mods_cam_on) {
        mods_cam_begin(cam);
    } else if (hk.cut_now) {
        mods_cam_cut(cam, vars);
    } else {
        up_step(false, hk.mods_view.forward);
    }
    hk.mods_cam_on = true;
    hk.mods_cam_release = 0;
    hk.no_picture = false;
    hk.ours_seen = true;  // (away_watch)
    hk.ours_frame = hk.frame;
    ++hk.ours_here;

    level_hints_step(vars);
    if (hk.cut_now && !opt.passive_look) {
        hk.view_pitch = rest_pitch();
    }
    const float carry = game_camera_kind() == 0 && !hk.up.tilted ? peek<float>(vars + OMNI_CAMERA_CARRY_YAW) : 0.0f;
    hk.platform_carry = std::fabs(carry) < 0.5f ? carry : 0.0f;  // (platform_rate_next)
    mods_cam_take_input();

    hk.turn_flags = peek<int32_t>(vars + OMNI_CAMERA_TURN_FLAGS);
    poke<int32_t>(vars + OMNI_CAMERA_TURN_FLAGS, hk.turn_flags | 3);
    hk.turn_flags_set = true;
}

// Letting go of the mod's camera: the game camera's distance setting back as the game had it before it came on (one
// camera kept it in step with the mod's view, and a last write while the game's follow point
// trailed far behind left the camera stuck far out).
void restore_game_distance() {
    if (!hk.distance_saved) {
        return;
    }
    hk.distance_saved = false;
    if (!valid(hk.follow_cam)) {
        return;
    }
    const gaddr vars = peek<std::uint32_t>(hk.follow_cam + OMNI_CAMERA_VARS);
    if (valid(vars) && std::isfinite(hk.saved_distance)) {
        poke<float>(vars + OMNI_CAMERA_DISTANCE, hk.saved_distance);
    }
}

// ======== One way out: the mod's camera gives the picture up (1.2.727) ========
// Every time, for whatever takes it, goes through mods_cam_off. The game's next picture is made by the game; so that it
// starts from the last one shown, the mod's view is in the game's own camera when each tick ends (games_camera_gets).
void mods_cam_off(WayOut way) {
    if (way == WayOut::Eased) {
        hk.mods_cam_release = g_cam->blend_out;
        hk.mods_cam_on = false;
        return;
    }
    if (way == WayOut::ToHeldView) {
        hk.distance_saved = false;
    }
    restore_game_distance();
    hk.camera_note.clear();
    hk.pending_view_on = false;
    hk.mods_cam_on = false;
    hk.mods_cam_release = 0;
    hk.record_cam = 0;
    hk.fall_on = false;
    lock_cam::set_view(nullptr);
    if (hk.mods_view_shown && way != WayOut::IntoShot) {
        g_mod->camera_release();
        hk.kept_glide = hk.glide.on;  // (a view that only interrupted play may carry it on: k_interrupting_views)
        hk.mods_view_shown = false;
    }
    hk.glide.on = false;
    if (way != WayOut::IntoShot) {
        hk.shot_in = false;
    }
}

// The camera's turn flags back as the game had them.
void turn_flags_back() {
    if (hk.turn_flags_set && valid(hk.follow_cam)) {
        const gaddr vars = peek<std::uint32_t>(hk.follow_cam + OMNI_CAMERA_VARS);
        if (valid(vars)) {
            poke<int32_t>(vars + OMNI_CAMERA_TURN_FLAGS, hk.turn_flags);
        }
    }
    hk.turn_flags_set = false;
}

// One camera (opt.one_camera: once a setting, now always with the mod's camera): the mod's view written into the
// game's Active Camera (Vanilla) itself when the level's tick ends (write_pending_view), as well as shown with
// camera_set. Its record (the view drawn: rows +0x00 forward, +0x10 left (1.2.604: not right), +0x20 up, the eye
// +0x30, the forward before +0x40), and its state, so that
// when the strafe button is let go it goes on from this view by itself (follow_camera_orbit: the eye is the pivot
// +0xA0, plus up x the height +0x160, plus the offset +0x140, which springs toward the orbit
// +0x130 by the turn, tilt and length springs whose speeds are +0x150, +0x154, +0x158): the offset
// and the orbit are its own orbit from before the strafe (its height, angle down and length), turned to
// the view's way; the springs' speeds 0. (Until 1.2.334 the offset was the view's eye: the passive eye
// is higher than the game's, so it was left higher and looking further down each time, and quick taps
// built it up, the next aim starting from there: owner, 1.2.332-1.2.334.)
bool games_camera_shows();  // (below)
bool write_games_record(const openrac_camera& v) {
    const gaddr cam = hk.follow_cam;
    if (!valid(cam)) {
        return false;
    }
    const gaddr vars = peek<std::uint32_t>(cam + OMNI_CAMERA_VARS);
    if (!valid(vars)) {
        return false;
    }
    const float flat = std::sqrt(v.forward[0] * v.forward[0] + v.forward[1] * v.forward[1]);
    const bool tilted = hk.up.tilted != 0;  // (on the Magneboots' metal the game's camera leans as the view does)
    if (!tilted && !(flat > 1e-4f)) {
        return false;
    }
    // The record's rows are forward, LEFT, up, a proper turn (the game's cameras blend from them as a quaternion:
    // Camera_CaptureTransform). Until 1.2.603 the mod wrote RIGHT in the second row, a mirror image: the follow
    // camera builds its rows afresh each update, so nothing showed until the game switched to another camera with
    // the follow camera's update not run that tick; then its blend read the mirror image as "no turn at all" and
    // began looking along the world's x axis (the owner's 1.2.602 log: his camera at -85 degrees, first person's
    // blend began at +1: "it flicks from the side"). Every blend out of the mod's camera began so.
    const float left[3] = {tilted ? v.left[0] : -v.forward[1] / flat, tilted ? v.left[1] : v.forward[0] / flat,
                           tilted ? v.left[2] : 0.0f};
    const float up[3] = {v.forward[1] * left[2] - v.forward[2] * left[1],
                         v.forward[2] * left[0] - v.forward[0] * left[2],
                         v.forward[0] * left[1] - v.forward[1] * left[0]};
    float off[3];
    const float height = peek<float>(vars + OMNI_CAMERA_HEIGHT);
    float over[3] = {0.0f, 0.0f, std::isfinite(height) ? height : 0.0f};  // the game's eye over the point it trails
    omni_up_out(&hk.up, over, over);
    for (std::uint32_t i = 0; i < 3; ++i) {
        poke<float>(cam + 4 * i, v.forward[i]);
        poke<float>(cam + OMNI_VIEW_LEFT + 4 * i, left[i]);
        poke<float>(cam + OMNI_VIEW_UP + 4 * i, up[i]);
        poke<float>(cam + OMNI_CAMERA_EYE + 4 * i, v.eye[i]);
        poke<float>(cam + OMNI_CAMERA_LOOK + 4 * i, v.forward[i]);
        hk.games_eye[i] = v.eye[i];  // (the eye given back before the camera's next update)
        off[i] = v.eye[i] - peek<float>(vars + OMNI_CAMERA_PIVOT + 4 * i) - over[i];
    }
    // Its own orbit's shape, turned to the view's way (behind it).
    const float sx = hk.saved_orbit[0], sy = hk.saved_orbit[1], sz = hk.saved_orbit[2];
    const float saved_flat = std::sqrt(sx * sx + sy * sy);
    // (Not with the mod's camera on all the time, 1.2.605: there the game's camera never shows in play, and its own
    // orbit, half a unit higher than the mod's eye, is where the game put the record when it began a blend to another
    // camera: the owner's 1.2.602 log, first person's blend began 0.50 above his picture. The orbit is then the mod's
    // own place, so the record is the mod's picture whichever way the game makes it.)
    if (!tilted && games_camera_shows() && hk.distance_saved && saved_flat > 1e-3f && saved_flat < 100.0f && std::isfinite(sz)) {
        off[0] = -v.forward[0] / flat * saved_flat;
        off[1] = -v.forward[1] / flat * saved_flat;
        off[2] = sz;
    }
    const float ol = std::sqrt(off[0] * off[0] + off[1] * off[1] + off[2] * off[2]);
    float gl = 0.0f;
    for (std::uint32_t i = 0; i < 3; ++i) {
        gl += peek<float>(vars + OMNI_CAMERA_ORBIT + 4 * i) * peek<float>(vars + OMNI_CAMERA_ORBIT + 4 * i);
    }
    gl = std::sqrt(gl);
    for (std::uint32_t i = 0; i < 3; ++i) {
        poke<float>(vars + OMNI_CAMERA_OFFSET + 4 * i, off[i]);
        if (ol > 1e-3f && gl > 1e-3f) {
            poke<float>(vars + OMNI_CAMERA_ORBIT + 4 * i, off[i] / ol * gl);
        }
    }
    poke<float>(vars + OMNI_CAMERA_TURN_SPEED, 0.0f);
    poke<float>(vars + OMNI_CAMERA_TILT_SPEED, 0.0f);
    poke<float>(vars + OMNI_CAMERA_LENGTH_SPEED, 0.0f);
    // Its length as the offset's, so its length spring has nothing to do (follow_camera_orbit: the
    // goal length is +0x15C less +0x200).
    if (ol > 1e-3f) {
        poke<float>(vars + OMNI_CAMERA_DISTANCE, ol + peek<float>(vars + OMNI_CAMERA_DISTANCE_LESS));
    }
    if (game_camera_kind() == 0) {  // (warp_seen: under another camera of the game's, this one is set up afresh after it)
        hk.record_cam = cam;
        for (int i = 0; i < 3; ++i) {
            hk.record_fwd[i] = v.forward[i];
        }
    }
    return true;
}

// The level's tick done: the camera's direction in each place the game keeps it, for the next tick
// line (" | end ..."): the camera record's forward, player_camera_matrix's row 0, camera_yaw, and
// gCameraLvl's eye from his feet. To find which of them the picture follows.
void end_probe() {
    if (!opt.trace || !playing() || !valid(hk.follow_cam)) {
        hk.end_note.clear();
        return;
    }
    const gaddr mat = level_at(g_disc->cam_matrix);
    const gaddr g = level_at(g_disc->game_camera);
    const float hx = peek<float>(hero_at(OMNI_HERO_POS)), hy = peek<float>(hero_at(OMNI_HERO_POS + 4));
    const float hz = peek<float>(hero_at(OMNI_HERO_POS + 8));
    char note[200];
    std::snprintf(note, sizeof note,
                  " | end rec %.2f mat %.2f yaw %.2f geye %+.2f %+.2f %+.2f reye %+.2f %+.2f %+.2f",
                  std::atan2(peek<float>(hk.follow_cam + 4), peek<float>(hk.follow_cam)) * OMNI_DEG_PER_RAD,
                  std::atan2(peek<float>(mat + 4), peek<float>(mat)) * OMNI_DEG_PER_RAD,
                  peek<float>(level_at(g_disc->camera_yaw)) * OMNI_DEG_PER_RAD,
                  peek<float>(g + OMNI_GAME_CAMERA_EYE) - hx, peek<float>(g + OMNI_GAME_CAMERA_EYE + 4) - hy,
                  peek<float>(g + OMNI_GAME_CAMERA_EYE + 8) - hz,
                  peek<float>(hk.follow_cam + OMNI_CAMERA_EYE) - hx, peek<float>(hk.follow_cam + OMNI_CAMERA_EYE + 4) - hy, peek<float>(hk.follow_cam + OMNI_CAMERA_EYE + 8) - hz);
    hk.end_note = note;
}

// The way the game's picture looks, where his code and the objects read it: the camera system's yaw (its rot z,
// camera_yaw) and its rows (cam_matrix). One write for the two times it is given (his tick's start, the tick's end).
void write_games_way(const openrac_camera& v) {
    poke<float>(level_at(g_disc->camera_yaw), std::atan2(v.forward[1], v.forward[0]));
    const gaddr rows = level_at(g_disc->cam_matrix);
    for (std::uint32_t i = 0; i < 3; ++i) {
        poke<float>(rows + 4 * i, v.forward[i]);
        poke<float>(rows + OMNI_VIEW_LEFT + 4 * i, v.left[i]);
        poke<float>(rows + OMNI_VIEW_UP + 4 * i, v.up[i]);
    }
}

// "The game's camera is a copy of the mod's" (camera_exact_copy, 1.2.607; the owner: one root cause, one fix).
// The game's follow camera goes on under the mod's: each tick its own update works its picture out afresh from the
// state the mod left it (its own look point, its own wall tests), and the camera system's picture (gCameraLvl: eye,
// rows, yaw) is made from that, not from the mod's view. Far from him the two agree; squeezed close they don't (the
// owner's 1.2.605 log: more than 1 degree apart on half the ticks under 1 unit, up to 180). Everything that reads
// the game's picture until its next camera update (the objects' updates, his own, sounds) then reads a picture that
// was never shown. So when the level's tick ends, the mod's view goes into every place the game keeps its picture:
// the camera's record (write_games_record), and the camera system's eye, rows and yaw (here). The game's camera still
// takes its step each tick (the mod's rides it); what it worked out is replaced before anything reads it.
void copy_to_games_picture(const openrac_camera& v) {
    if (!opt.exact_copy || hk.shot_in) {  // (steering a shot, the game's picture is the shot's)
        return;
    }
    const gaddr g = level_at(g_disc->game_camera);
    write_games_way(v);
    for (std::uint32_t i = 0; i < 3; ++i) {
        poke<float>(g + OMNI_GAME_CAMERA_EYE + 4 * i, v.eye[i]);
        hk.copy_eye[i] = v.eye[i];
        hk.copy_fwd[i] = v.forward[i];
    }
    hk.copy_on = true;
}

// The copy check (Trace): at the start of his tick, whether the game's picture is still the one the mod wrote when
// the last tick ended (the objects have updated by then). One line when the answer changes. The eye may be the
// view's own (the picture drawn puts it there: over his shoulder, the copy is the centred place).
void copy_check() {
    if (!hk.copy_on) {
        return;
    }
    hk.copy_on = false;
    if (!opt.trace) {
        return;
    }
    const gaddr g = level_at(g_disc->game_camera);
    float a = 0.0f, b = 0.0f, dot = 0.0f;
    for (std::uint32_t i = 0; i < 3; ++i) {
        const float e = peek<float>(g + OMNI_GAME_CAMERA_EYE + 4 * i);
        a += (e - hk.copy_eye[i]) * (e - hk.copy_eye[i]);
        b += (e - hk.mods_view.eye[i]) * (e - hk.mods_view.eye[i]);
        dot += peek<float>(g + OMNI_GAME_CAMERA_ROWS + 4 * i) * hk.copy_fwd[i];
    }
    const float away = std::sqrt(std::fmin(a, b));
    const float round = std::acos(std::fmax(-1.0f, std::fmin(1.0f, dot))) * OMNI_DEG_PER_RAD;
    const bool bad = !(away <= kCheckFar) || !(round <= kCheckRound);
    if (bad != hk.copy_bad || !hk.copy_checked) {
        char text[200];
        std::snprintf(text, sizeof text,
                      "camera copy check: at his tick the game's picture is %.2f away, %.1f degrees round from the one the mod wrote: %s",
                      away, round, bad ? "PROBLEM" : "ok");
        trace_event(text);
    }
    hk.copy_checked = true;
    hk.copy_bad = bad;
}

// The level's tick done (its camera updated, the picture not yet drawn): the trace's end probe, then the mod's
// view written into the game's camera (write_games_record) and picture (copy_to_games_picture).
void write_pending_view() {
    end_probe();
    if (hk.pending_view_on) {
        hk.pending_view_on = false;
        if (hk.mods_view_shown && playing()) {
            if (write_games_record(hk.pending_view)) {
                copy_to_games_picture(hk.pending_view);
            }
        }
    }
}

// The water's blue picture, fog and muffled sound by the view shown (1.2.573, owner: the picture went blue under
// water with the mod's camera still above it). The game works them out from its own camera's place at the end of its
// update (OMNI_GAME_CAMERA_UNDERWATER); with the mod's view shown, they are worked out again from the view's place,
// the level's tick done (the picture is drawn after it), as the game does: against the water's surface.
//
// Whether a place at this height is under the water he is in. Out of the water a view can't be under it: the water's
// surface stops it from above, as a wall does (wall_step). Leaving it (a jump out, a hit, drowning), a view under it
// stays so until it comes up or he is on his feet.
bool under_his_water(float eye_z) {
    const int mode = control_mode();
    const bool leaving = hk.water_view
                         && (peek<int16_t>(hero_at(OMNI_HERO_AIR_FRAMES)) > 0 || mode == G1_MODE_HURT || mode == G1_MODE_DEATH);
    const float surface = peek<float>(hero_at(OMNI_HERO_WATER_SURFACE_Z));
    return (swimming() || leaving) && std::isfinite(surface) && eye_z < surface + G1_UNDERWATER_MARGIN;
}

void water_by_the_view() {
    if (!playing() || !(hk.mods_view_shown || hk.water_ours)) {
        hk.water_ours = false;
        hk.water_view = false;
        return;
    }
    // The view given back: once more, from the game's camera's place, for the game to go on from (it keeps the last
    // answer while its camera is away from any surface).
    const gaddr cam = level_at(g_disc->game_camera);
    const bool under = under_his_water(hk.mods_view_shown ? hk.mods_view.eye[2] : peek<float>(cam + OMNI_GAME_CAMERA_EYE + 8));
    poke<int32_t>(cam + OMNI_GAME_CAMERA_UNDERWATER, under ? 1 : 0);
    if (under != hk.water_view && opt.trace) {
        trace_event(under ? "the view goes under water" : "the view is above the water");
    }
    hk.water_ours = hk.mods_view_shown;
    hk.water_view = under;
}

void mods_cam_view();  // (below)
void camera_trace(gaddr cam);  // (below)

// "Camera stays on while swinging" (1.2.396): on the Swingshot's line the game runs a camera of its own and
// skips the Active Camera (Vanilla)'s update, which the mod's camera rides (follow_camera_hook; the owner's
// 1.2.395 log: no camera step in states 0x2C / 0x2D). So there, after the level's tick (before the picture
// is drawn), the mod's camera takes its step itself with the Active Camera (Vanilla)'s record it last saw.
// (1.2.399: in every camera the mod replaces, k_replaced_cameras; it was the Swingshot's line only.)
void replaced_camera_tick() {
    if (replaced_camera(game_camera_kind()) == nullptr || hk.follow_cam_frame == hk.frame
        || !valid(hk.follow_cam) || !playing()) {
        return;
    }
    mods_cam_before_update(hk.follow_cam);
    mods_cam_view();  // (its first step puts the turn flags back: no camera update reads them this tick)
    camera_trace(hk.follow_cam);  // the trace's camera note there too (1.2.405: it froze through the swing)
}

// Why the mod's camera is off, for the handover log below ("": nothing here says so).
std::string camera_off_reason() {
    const bool hero = game::hero_in_level();
    if (!hero) {
        return "no hero";
    }
    if (game::in_scene()) {
        return "cutscene";
    }
    if (peek<std::uint8_t>(hero_at(OMNI_HERO_VEHICLE_MODE)) != 0) {
        return "vehicle";
    }
    if (!wants_passive_camera()) {
        return "not asked (camera setting or Strafe)";
    }
    const int mode = control_mode();
    const int kind = game_camera_kind();
    if (kind < 0) {
        return "no follow camera";
    }
    if (hk.level_view) {
        return "a view the level holds";
    }
    if (kind != 0 && replaced_camera(kind) == nullptr) {
        return "the game's own camera, kind " + std::to_string(kind);
    }
    if (!opt.every_move && (!(on_foot_mode(mode) || mode == G1_MODE_HURT) || state() == G1_STATE_OWN_STRAFE)) {
        char b[64];
        std::snprintf(b, sizeof b, "control mode %#x is not on foot", mode);
        return b;
    }
    if (!gravity_allows_camera()) {
        return "gravity";
    }
    if (!hk.follow_ran) {
        return "the game's camera update didn't run";
    }
    return "";
}

// Debug (Trace): the camera handover log (1.2.398, owner: find every place the game's own camera takes over,
// so none slips by). After the level's tick: which camera the game ran (its Active Camera (Vanilla)'s update,
// the follow camera's kind), whether the mod's camera is on, and if not, why; one line whenever that changes.
// The mod's camera turning on or off is a "CAMERA HANDOVER" auto-mark (the two seconds round it written, as a
// mark does), at most one each three seconds.
void handover_log_tick() {
    const bool ran = hk.follow_ran;
    if (!opt.trace) {
        hk.follow_ran = false;
        return;
    }
    if (hk.handover_cooldown > 0) {
        --hk.handover_cooldown;
    }
    const int kind = game_camera_kind();
    const bool on = hk.mods_cam_on;
    std::string why = on ? std::string() : camera_off_reason();
    char line[300];
    std::snprintf(line, sizeof line, "camera: the mod's %s%s%s | the game ran its camera update %s, follow camera kind %d | "
                  "control mode %#x state %#x",
                  on ? "on" : "off", why.empty() ? "" : ": ", why.c_str(), ran ? "yes" : "no", kind, control_mode(),
                  state());
    // Written when anything but the state changes (the state alone changes too often).
    const std::string key = std::string(on ? "1" : "0") + why + (ran ? "1" : "0") + std::to_string(kind) + "/"
                            + std::to_string(control_mode());
    if (key != hk.cam_watch_last) {
        const bool handover = !hk.cam_watch_last.empty() && (hk.cam_watch_last[0] == '1') != on;
        hk.cam_watch_last = key;
        trace_event(line);
        if (handover && hk.handover_cooldown == 0) {
            ++hk.handovers;
            trace_event("======== CAMERA HANDOVER " + std::to_string(hk.handovers) + " ======== to "
                        + (on ? "the mod's camera" : "the game's camera"));
            trace_dump("camera handover");
            hk.handover_cooldown = 180;
        }
    }
    hk.follow_ran = false;
}

// At each pad poll, before the game reads it: out of play, the mod's view is let go here. The game polls the pad in
// every mode, but with a vendor open it runs no level tick, so nothing else of the mod's runs (no camera update, no
// on_frame): the last view given to OpenRAC stayed up, and the vendor's panels, placed for the game's own view of the
// vendor, lay about the picture (owner, 1.2.592: "it's the angle you open it").
void camera_out_of_play() {
    away_watch();
    if (!playing() && !picture_held()) {
        hk.no_picture = true;
    }
    if (!game::hero_in_level()) {  // between levels: a view the level holds may open the next (level_view_step)
        hk.level_view = false;
        hk.level_view_by = 0;
        hk.ours_here = 0;
    }
    if ((hk.mods_view_shown || hk.mods_cam_on) && !playing() && !picture_held()) {
        if (opt.trace) {
            trace_event("camera: out of play, the mod's view let go at the pad poll (the game's mode "
                        + std::to_string(g_mod->loaded_level() >= 0 ? game::scene_mode() : -1) + ")");
        }
        mods_cam_off(WayOut::AtOnce);
    }
}

// After each tick: no Active Camera (Vanilla) update this tick (a scene, a vehicle, a scripted camera),
// the game's own camera.
void mods_cam_frame() {
    if (picture_held()) {
        return;
    }
    handover_check_out();
    note_game_camera();
    turn_flags_back();
    if (hk.shot_in && playing()) {  // gliding into the view of a shot he steers (shot_camera_tick): the view stays
        hk.mods_cam_on = hk.mods_cam_on && hk.follow_cam_frame == hk.frame;
        return;
    }
    if (hk.follow_cam_frame != hk.frame || !playing()) {
        mods_cam_off(WayOut::AtOnce);
    }
}

// The level's tick done, before its picture is drawn: one of the game's own cameras has just taken over, so this picture
// is its first already. Let go only in mods_cam_frame, after the picture, the mod's last view stood still for a tick while
// he ran on, and the next picture went two ticks' way (part of "The game's cameras start from the picture shown", 1.2.727).
void mods_cam_taken_step() {
    if (opt.picture_out && hk.mods_view_shown && playing() && !picture_held() && !hk.shot_in
        && hk.follow_cam_frame != hk.frame) {
        mods_cam_off(WayOut::AtOnce);
    }
}

// mods_cam_view's steps (tidied out of it, 1.2.409; no change).

// On a swing point (1.2.405, owner: he left the screen through the swing; 1.2.402-1.2.404's tilt toward him
// rocked the view up and down and was removed): the camera sits g_cam->swing_back times further back, so the
// swing's arc fits on screen. Eased in over swing_back_ease, out over swing_back_out (hk.swing_back, which look_z_step's catch-up
// also reads). Returns the distance's scale. Once a camera update, after look_z_step.
float swing_back_step() {
    const float swing_dt = tick_seconds();
    const float swing_to = on_swing_point() ? 1.0f : 0.0f;
    // In over swing_back_ease, out over swing_back_out (1.2.444, owner: moving in on the first grab felt too quick).
    const float ease = swing_to > hk.swing_back ? g_cam->swing_back_ease : g_cam->swing_back_out;
    const float swing_step = ease > 0.0f ? swing_dt / ease : 1.0f;
    hk.swing_back = swing_to > hk.swing_back ? std::fmin(swing_to, hk.swing_back + swing_step)
                                             : std::fmax(swing_to, hk.swing_back - swing_step);
    return 1.0f + (g_cam->swing_back - 1.0f) * smoothstep01(hk.swing_back);
}

// On a swing point the camera's distance stays g_cam->swing_rope_gap shorter than the rope (1.2.440): at the far
// end of a swing the point lies the rope's length straight back from him, toward the camera, so a camera further
// back than the rope met it. The rope's length (hero +0x9A4, reeled in to 7 after the grab) is read on the line
// and kept for the fall after letting go; the cap comes in and goes out with swing_back's ease.
float swing_rope_cap(float distance) {
    if (state() == G1_STATE_SWINGSHOT_LINE) {
        const float rope = peek<float>(hero_at(OMNI_HERO_ROPE_LENGTH));
        if (std::isfinite(rope) && rope > 0.0f) {
            // The length it reels in to, from the grab on (1.2.443, owner: the first grab pulled the camera in fast:
            // the cap followed the rope as it reeled in).
            hk.swing_rope = std::fmin(rope, G1_SWING_ROPE_REELED);
        }
    }
    if (hk.swing_back <= 0.0f || hk.swing_rope <= 0.0f) {
        hk.swing_cap = 0.0f;
        return distance;
    }
    // The cap only tightens while he is on swing points, the falls between them included; it is let go when the swing
    // camera has eased out (above). The rope at a grab is as long as the distance he grabbed from and then reels in, so
    // a cap read from it loosened at each grab in the air and threw the camera back (1.2.441 eased that, still seen;
    // 1.2.442, owner: it still moves back on the second swing point).
    const float want = std::fmax(1.0f, hk.swing_rope - g_cam->swing_rope_gap);
    if (hk.swing_cap <= 0.0f || want < hk.swing_cap) {
        hk.swing_cap = want;
    }
    return distance + (std::fmin(distance, hk.swing_cap) - distance) * smoothstep01(hk.swing_back);
}

// Right after the Active Camera (Vanilla)'s update, in the same tick (1.18.5: was after the tick, so the
// picture got the view a frame after Ratchet moved, which shook): the passive camera's view, or easing
// between it and the game's camera.
// How much of the mod's view is shown: easing in when it comes on, out after it goes.
// (In smooth steps every tick: 1.18.3's release moved in whole twelfths, every 2 or 3 ticks.)
float shown_share_step() {
    if (hk.mods_cam_on) {
        hk.blend_ticks = std::min(g_cam->blend_in, hk.blend_ticks + 1);
        hk.blend_w = std::fmax(hk.blend_w, smoothstep01(static_cast<float>(hk.blend_ticks) / g_cam->blend_in));
    } else {
        hk.mods_cam_release = std::max(0, hk.mods_cam_release - 1);
        hk.blend_ticks = 0;  // a new strafe starts from where the view is
        hk.blend_w = std::fmin(hk.blend_w, smoothstep01(static_cast<float>(hk.mods_cam_release) / g_cam->blend_out));
    }
    return hk.blend_w;
}

// How far the game's follow camera leans over (its record's left row off the level, in the camera's axes), radians.
float games_roll(const float gf[3]) {
    if (!opt.picture_in) {
        return 0.0f;
    }
    const float eye[3] = {0.0f, 0.0f, 0.0f};
    float left[3], ll = 0.0f;
    for (std::uint32_t i = 0; i < 3; ++i) {
        left[i] = peek<float>(hk.follow_cam + OMNI_VIEW_LEFT + 4 * i);
        ll += left[i] * left[i];
    }
    omni_up_in(&hk.up, left, left);
    const double roll = ll > 0.5f && ll < 2.0f ? omni_view_of(eye, gf, left).roll : 0.0;
    return std::fabs(roll) > 0.001 ? static_cast<float>(roll) : 0.0f;
}

// The view `w` of the way from the game's camera (its forward row `gf`, its place `ge`) to the mod's (its angles,
// its place `le`): the yaw and pitch eased as angles, so the rows stay exactly at right angles (camera_set
// refused blended vectors, code -1). `roll`: how far the game's picture leans over (its camera's up follows the gravity
// on the Magneboots' metal); it was left out until 1.2.727, and the picture jumped upright at both ends.
openrac_camera view_between(const float gf[3], const float ge[3], float roll, const float le[3], float w) {
    const double g_yaw = std::atan2(gf[1], gf[0]);
    const double g_pitch = pitch_of(gf[2]);
    const double yaw = g_yaw + std::remainder(static_cast<double>(hk.view_yaw) - g_yaw, 6.283185307179586) * w;
    const double pitch = g_pitch + (static_cast<double>(hk.view_pitch) - g_pitch) * w;
    omni_view v{};
    for (std::uint32_t i = 0; i < 3; ++i) {
        v.eye[i] = ge[i] + (le[i] - ge[i]) * w;
    }
    v.yaw = yaw;
    v.pitch = pitch;
    v.roll = static_cast<double>(roll) * (1.0 - w);
    return camera_of(v);
}

// "Camera watches him fall" (camera_watches_fall, 1.2.726), as vanilla (follow camera mode 11): fallen off the level, he
// falls for two seconds until the respawn; vanilla's camera stops where it is and looks at him, the mod's fell with him.
// Its place slows to a stop (level geometry stops it at once) and it turns to him, both eased. Changes the camera's
// place `le` and the view's angles (hk.view_yaw / view_pitch). True while it does. Once a camera update.
bool fatal_fall_step(const float him[3], float le[3]) {
    constexpr float kStop = 0.15f, kTurn = 0.35f;  // seconds (chosen): the place's slowing, the turn to him
    constexpr float kSteepest = 1.4835f;          // 85 degrees
    constexpr float kMiddle = 0.7f;               // his middle over his feet
    if (!opt.fall_watch || state() != G1_STATE_FATAL_FALL || replaced_now() != nullptr) {
        // Out of it with the camera still his (no cut): the picture glides to him.
        if (hk.fall_on && hk.mods_cam_on && hk.mods_view_shown && view_of_his_play(hk.mods_view)) {
            glide_begin(view_of(hk.mods_view), g_cam->game_back, false, 0.0f, "him after the fall");
        }
        hk.fall_on = false;
        return false;
    }
    if (!hk.fall_on) {
        hk.fall_on = true;
        hk.fall_for = 0.0f;
        hk.fall_yaw = hk.view_yaw;
        hk.fall_pitch = hk.view_pitch;
        float step = 0.0f, shown[3] = {le[0], le[1], le[2]};
        if (hk.mods_view_shown) {
            omni_up_in(&hk.up, hk.mods_view.eye, shown);
        }
        for (int i = 0; i < 3; ++i) {
            hk.fall_eye[i] = shown[i];
            hk.fall_v[i] = le[i] - hk.fall_eye[i];
            step += hk.fall_v[i] * hk.fall_v[i];
        }
        if (!(step < 4.0f)) {  // no step of his: gliding, or not shown
            hk.fall_v[0] = hk.fall_v[1] = hk.fall_v[2] = 0.0f;
        }
        if (opt.trace) {
            trace_event("camera: his fatal fall, it stops and watches him");
        }
    }
    const float dt = tick_seconds();
    const float speed = std::sqrt(hk.fall_v[0] * hk.fall_v[0] + hk.fall_v[1] * hk.fall_v[1] + hk.fall_v[2] * hk.fall_v[2]);
    if (speed > 0.001f) {
        const float reach = (speed + g_cam->wall_gap) / speed;
        const float to[3] = {hk.fall_eye[0] + hk.fall_v[0] * reach, hk.fall_eye[1] + hk.fall_v[1] * reach,
                             hk.fall_eye[2] + hk.fall_v[2] * reach};
        openrac_line_hit hit{};
        const bool blocked = camera_line(hk.fall_eye, to, hit) && hit.hit;
        const float keep = blocked ? 0.0f : std::exp(-dt / kStop);
        for (int i = 0; i < 3; ++i) {
            hk.fall_eye[i] += blocked ? 0.0f : hk.fall_v[i];
            hk.fall_v[i] *= keep;
        }
    }
    hk.fall_for = std::fmin(100.0f, hk.fall_for + dt);
    const float w = smoothstep01(hk.fall_for / kTurn);
    const float at[3] = {him[0], him[1], him[2] + kMiddle};
    const omni_look look = omni_look_at(hk.fall_eye, at, hk.view_yaw, kSteepest);
    hk.view_yaw = std::remainder(hk.fall_yaw + std::remainder(look.yaw - hk.fall_yaw, OMNI_TURN) * w, OMNI_TURN);
    hk.view_pitch = hk.fall_pitch + (look.pitch - hk.fall_pitch) * w;
    for (int i = 0; i < 3; ++i) {
        le[i] = hk.fall_eye[i];
    }
    return true;
}

// Whether the game's follow camera gets the picture back in play (a camera only while Strafe is held). With the mod's on
// all the time it shows only on the Magneboots' metal, with "Camera tilts on Magneboots walls" off.
bool games_camera_shows() { return opt.modes.camera != modes::OnWhen::Always; }

// The view the game's own camera is given when the tick ends (write_pending_view): what each of the game's cameras starts
// from when it takes the picture, by a blend or a hand-off. The mod's camera on all the time: the very picture shown, over
// his shoulder and half way through a glide as well ("The game's cameras start from the picture shown", 1.2.727; until then
// the end of the glide, and the place behind his back). Else the camera's own view moved by `centred` to that place: its
// orbit is the way from him to its eye, and the shoulder's offset turned it round him at each letting go (1.2.331).
openrac_camera games_camera_gets(const openrac_camera& mods, const openrac_camera& shown, const float centred[3]) {
    if (opt.picture_out && !games_camera_shows()) {
        return shown;
    }
    openrac_camera v = mods;
    for (int i = 0; i < 3; ++i) {
        v.eye[i] += centred[i];
    }
    return v;
}

// The game's own easing from its last camera ends where the mod's view is shown: it went on unseen for a second under it,
// and another camera of the game's taking over in that time went on from where that unseen picture had got to
// (Camera_CaptureTransform, a blend cut short), not from the one on the screen (1.2.727).
void end_games_easing() {
    const gaddr easing = level_at(g_disc->game_camera) + OMNI_GAME_CAMERA_BLEND;
    if (opt.picture_out && peek<std::int16_t>(easing) != 0) {
        poke<std::int16_t>(easing, 0);
    }
}

// The trace's note of this tick's view (camera_trace adds it to the tick's line).
void mods_cam_note(float w, float hx, float hy, float hz, const float ge[3], int code) {
    char note[240];
    std::snprintf(note, sizeof note,
                  " ls %s w %.2f rel %d aim %.1f/%.1f rate %.3f/%.3f eyez %+.2f vz %+.3f wall %.2f game %.1f %.1f %.1f%s",
                  hk.mods_cam_on ? "held" : "out", w, hk.mods_cam_release, hk.view_yaw * OMNI_DEG_PER_RAD, hk.view_pitch * OMNI_DEG_PER_RAD,
                  hk.view_yaw_rate, hk.view_pitch_rate, hk.look_z - hz, hk.look_vz, hk.wall_distance, ge[0] - hx, ge[1] - hy,
                  ge[2] - hz, hk.mods_view_shown ? "" : (" REFUSED " + std::to_string(code)).c_str());
    hk.camera_note = note;
    if (opt.follow_on || opt.settle) {  // the helpers: the settle's level, the follow's turn (degrees a second)
        char help[96];
        std::snprintf(help, sizeof help, " help idle %.1f settle %.2f follow %.0f", hk.cam_idle, hk.settle_help,
                      hk.follow_rate * OMNI_DEG_PER_RAD);
        hk.camera_note += help;
    }
}

void mods_cam_view() {
    turn_flags_back();
    if (picture_held()) {
        return;
    }
    if (!playing() || (!hk.mods_cam_on && hk.mods_cam_release <= 0)) {
        mods_cam_off(WayOut::AtOnce);
        return;
    }
    // The game's own camera as its update left it (its record: rows +0x00, place +0x30).
    float gf[3], ge[3];
    for (std::uint32_t i = 0; i < 3; ++i) {
        gf[i] = peek<float>(hk.follow_cam + 4 * i);
        ge[i] = peek<float>(hk.follow_cam + OMNI_CAMERA_EYE + 4 * i);
        hk.games_eye[i] = ge[i];
    }
    const float glen = std::sqrt(gf[0] * gf[0] + gf[1] * gf[1] + gf[2] * gf[2]);
    if (!(glen > 0.5f && glen < 2.0f)) {
        const bool on = hk.mods_cam_on;
        mods_cam_off(WayOut::AtOnce);
        hk.mods_cam_on = on;  // (no camera to read this tick: the next one goes on)
        return;
    }
    for (float& f : gf) {
        f /= glen;
    }
    // From here to camera_out, below, all of it is in the camera's axes.
    omni_up_in(&hk.up, gf, gf);
    omni_up_in(&hk.up, ge, ge);
    float him[3];
    his_place(him);
    const auto [hx, hy, hz] = him;

    if (!hk.mods_cam_on) {
        restore_game_distance();  // (easing out: the game's camera at its own distance under it)
    }

    // The passive camera: the eye over him, the view straight back from it along the aim.
    look_z_step(hz);
    float pivot[3] = {hx, hy, hk.look_z};
    close_step(pivot);  // closer and lower, while aiming ("Aiming distance" Close)
    float base = explore_step(pivot);  // closer and lower, while not aiming (Rift Apart's framing)
    base = level_frame_step(pivot, base);  // as far and as high as the level asks here ("Level camera hints")
    glide_drop_step(pivot);  // lower in the glide, to centre him ("Camera looks down while gliding")
    ceiling_step(pivot, hz);  // lower under a low ceiling ("Camera lowers under low ceilings")
    side_step(pivot, hk.view_yaw);  // over the shoulder, while aiming ("Aiming view" Left/Right)
    const float cp = std::cos(hk.view_pitch);
    const float f[3] = {std::cos(hk.view_yaw) * cp, std::sin(hk.view_yaw) * cp, std::sin(hk.view_pitch)};
    // Closer looking up; further running away, a little closer running at it (both while not aiming); further
    // back swinging.
    const float swing_scale = swing_back_step();
    const float distance =
        swing_rope_cap(stretch_step(pitch_distance_step(hk.view_pitch, base), hk.view_yaw) * swing_scale);
    wall_step(pivot, f, distance);
    float length = hk.wall_distance;
    if (opt.aim_close) {
        length = std::fmin(hk.wall_distance, distance - hk.close_now * (distance - g_cam->close_distance));
        hk.view_len = length;
    }
    float le[3] = {pivot[0] - f[0] * length, pivot[1] - f[1] * length, pivot[2] - f[2] * length};
    // The eye with Ratchet in the middle at the normal place (no shoulder, not close): what the game's
    // own camera is given (one camera, below). Its orbit is the way from him to its eye, so the shoulder's
    // offset given to it turned it round him a little on each letting go (owner, 1.2.331).
    const float centred[3] = {hx - f[0] * hk.wall_distance, hy - f[1] * hk.wall_distance, hk.look_z - f[2] * hk.wall_distance};
    const bool watching = fatal_fall_step(him, le);  // his fatal fall: from where it is ("Camera watches him fall")

    const float w = shown_share_step();

    openrac_camera out = view_between(gf, ge, w < 1.0f ? games_roll(gf) : 0.0f, le, w);
    const openrac_camera mods = camera_out(out);
    const bool was = hk.mods_view_shown;
    // The table's own call, for its answer: a refused camera_set leaves the last one held, so the
    // view stood still while he ran on; it is let go at once instead, the game's camera shown.
    int code = OPENRAC_HOOK_UNKNOWN;
    // One camera: the picture is this view (camera_set: the game builds its picture inside its
    // camera update from its own trailing follow point, so a view written into it lagged him,
    // 1.24.0 and 1.24.1), and the game's camera is put in step with it when the level's tick ends
    // (write_pending_view), so that letting go of the strafe button hands the picture back with no blend.
    out = glide_step(out);  // (coming over from another picture)
    out = camera_out(out);
    if (opt.one_camera && hk.mods_cam_on) {  // (only while held: letting go, the game's goes its own way)
        float off[3] = {0.0f, 0.0f, 0.0f};
        for (std::uint32_t i = 0; i < 3 && (opt.side_view || opt.aim_close) && !watching; ++i) {
            off[i] = (centred[i] - le[i]) * w;
        }
        omni_up_out(&hk.up, off, off);
        hk.pending_view = games_camera_gets(mods, out, off);
        hk.pending_view_on = true;
    }
    if (g_mod->has_camera()) {
        code = show_view(out);
    }
    hk.mods_view_shown = code == OPENRAC_HOOK_OK;
    if (hk.mods_view_shown && hk.mods_cam_on) {
        end_games_easing();
    }
    if (!hk.mods_view_shown && was) {
        g_mod->camera_release();
    }
    hk.games_eye_dirty = hk.games_eye_dirty || hk.mods_view_shown;
    mods_cam_note(w, hx, hy, hz, ge, code);
    hk.mods_view = out;
    if (hk.mods_view_shown) {
        handover_check_in(out);
    }
    lock_cam::set_view(hk.mods_view_shown ? &hk.mods_view : nullptr);
    if (hk.mods_view_shown && !was && opt.trace) {
        trace_event("passive camera: the view is the mod's");
    }
    if (!hk.mods_view_shown && was && opt.trace) {
        trace_event("passive camera: camera_set refused, code " + std::to_string(code));
    }
}

// At the start of his tick, while the mod's view is shown: the game's logic gets that view's way
// (the camera's yaw, and the rows stick_target turns the stick by), so he moves, turns and swings
// the wrench by what is on the screen. The camera writes its own over them in its update.
void mods_cam_hero() {
    copy_check();
    if (!hk.mods_view_shown || hk.shot_in) {  // (steering a shot, the game's camera's way is the shot's)
        return;
    }
    write_games_way(hk.mods_view);
}

// Each camera update, with the trace on: the view shown (the mod's, or the Active Camera (Vanilla)'s record)
// for the tick lines, and a jolt (its eye or its turn changing speed suddenly) writes the two
// seconds around it, as a mark does.
// What the camera's trace measures each tick: the view's angles, his feet, and the eye from his feet.
struct TracedView {
    float yaw, pitch, hx, hy, hz, rx, ry, rz;
};

// The Active Camera (Vanilla)'s own settings while it is shown (its distance setting +0x15C, the level's
// default +0x188, its height +0x160 over the point it trails; 1.2.318, for comparing it with the
// passive camera's): a line each time they change, with where its eye is then.
void trace_active_settings(gaddr cam, const TracedView& seen) {
    const auto [yaw, pitch, hx, hy, hz, rx, ry, rz] = seen;
    const gaddr vars = peek<std::uint32_t>(cam + OMNI_CAMERA_VARS);
    if (valid(vars)) {
        const float s[3] = {peek<float>(vars + OMNI_CAMERA_DISTANCE), peek<float>(vars + OMNI_CAMERA_DISTANCE_DEFAULT), peek<float>(vars + OMNI_CAMERA_HEIGHT)};
        bool changed = false;
        for (int i = 0; i < 3; ++i) {
            changed = changed || !(std::fabs(s[i] - hk.active_cam_logged[i]) < 0.01f);
        }
        if (changed) {
            for (int i = 0; i < 3; ++i) {
                hk.active_cam_logged[i] = s[i];
            }
            char line[220];
            std::snprintf(line, sizeof line,
                          "Active Camera (Vanilla): distance setting %.2f (the level's default %.2f), height %.2f; its eye "
                          "now %.2f away across and %+.2f up from his feet, looking %.0f degrees %s",
                          s[0], s[1], s[2], std::sqrt(rx * rx + ry * ry), rz, std::fabs(pitch) * OMNI_DEG_PER_RAD,
                          pitch < 0.0f ? "down" : "up");
            trace_event(line);
        }
    }
}

// How the Active Camera (Vanilla) follows him while he runs at full push in any way, the camera stick
// untouched (1.2.321; 1.2.323, owner: every way, forward, back, sideways, diagonals, circles):
// from the start of a run, a line every 10 ticks (5 a second on PAL) over the 10 ticks before it:
//   stick: the way pushed from the camera's view (0 forward, +90 left, 180 back) and its name;
//   his way: the way he runs, from the camera's view, and how fast he turns (degrees a second,
//     the circle's radius) and how fast the camera turns;
//   eye and pivot (the point it trails, vars +0xA0): measured along his running way (behind
//     him), across it (to his left) and up from his feet; the eye's distance across and pitch;
//   its distance setting and height.
void trace_active_running(gaddr cam, const TracedView& seen) {
    const auto [yaw, pitch, hx, hy, hz, rx, ry, rz] = seen;
    const float vx = peek<float>(hero_at(OMNI_HERO_VELOCITY)), vy = peek<float>(hero_at(OMNI_HERO_VELOCITY + 4));
    const float v = std::sqrt(vx * vx + vy * vy);
    const float cx = peek<float>(pad_at(OMNI_PAD_ANALOG)), cy = peek<float>(pad_at(OMNI_PAD_ANALOG + 4));
    const bool full_run = peek<int32_t>(hero_at(OMNI_HERO_STATE)) == G1_STATE_RUN
                          && peek<float>(hero_at(OMNI_HERO_STICK)) >= 0.95f && v > 1e-4f
                          && std::fabs(cx) < 0.1f && std::fabs(cy) < 0.1f;
    hk.run_cam_ticks = full_run ? hk.run_cam_ticks + 1 : 0;
    const float way = full_run ? std::atan2(vy, vx) : 0.0f;
    constexpr int kEvery = 10;
    if (hk.run_cam_ticks >= 1 && (hk.run_cam_ticks - 1) % kEvery == 0) {
        const float ft = read_tick().ft;
        if (hk.run_cam_ticks > 1) {
            const float secs = kEvery * ft;
            const float dx = hx - hk.run_base[0], dy = hy - hk.run_base[1];
            const float speed = std::sqrt(dx * dx + dy * dy) / secs;
            const float turn = std::remainder(way - hk.run_base[2], OMNI_TURN) / secs;
            const float cam_turn = std::remainder(yaw - hk.run_base[3], OMNI_TURN) / secs;
            const float ux = vx / v, uy = vy / v;
            // The stick: forward is y below 0 (the pad's up), left is x below 0.
            const float sx = peek<float>(pad_at(OMNI_PAD_MOVE_STICK)), sy = peek<float>(pad_at(OMNI_PAD_MOVE_STICK + 4));
            const float stick_deg = std::atan2(-sx, -sy) * OMNI_DEG_PER_RAD;
            static const char* const kNames[8] = {"forward", "forward-left", "left", "back-left",
                                                  "back", "back-right", "right", "forward-right"};
            const int sector = static_cast<int>(std::floor((stick_deg + 22.5f + 360.0f) / 45.0f)) % 8;
            const gaddr vars = peek<std::uint32_t>(cam + OMNI_CAMERA_VARS);
            float px = 0.0f, py = 0.0f, pz = 0.0f;
            if (valid(vars)) {
                px = peek<float>(vars + OMNI_CAMERA_PIVOT) - hx;
                py = peek<float>(vars + OMNI_CAMERA_PIVOT + 4) - hy;
                pz = peek<float>(vars + OMNI_CAMERA_PIVOT + 8) - hz;
            }
            char line[520];
            std::snprintf(line, sizeof line,
                          "Active Camera (Vanilla) running: %.1f s, stick %s (%+.0f from the view); he runs %+.0f from the "
                          "view at %.2f a second, turning %+.0f degrees a second (circle radius %.1f), the camera "
                          "turning %+.0f; eye %.2f behind him, %+.2f to his left, %+.2f up (%.2f away across, "
                          "looking %.0f degrees %s); pivot %.2f behind, %+.2f left, %+.2f up; distance setting "
                          "%.2f, height %.2f",
                          static_cast<double>(hk.run_cam_ticks) * ft, kNames[sector], stick_deg,
                          std::remainder(way - yaw, OMNI_TURN) * OMNI_DEG_PER_RAD, speed, turn * OMNI_DEG_PER_RAD,
                          std::fabs(turn) > 1e-3f ? speed / std::fabs(turn) : 0.0f, cam_turn * OMNI_DEG_PER_RAD,
                          -(rx * ux + ry * uy), -rx * uy + ry * ux, rz, std::sqrt(rx * rx + ry * ry),
                          std::fabs(pitch) * OMNI_DEG_PER_RAD, pitch < 0.0f ? "down" : "up",
                          -(px * ux + py * uy), -px * uy + py * ux, pz,
                          valid(vars) ? peek<float>(vars + OMNI_CAMERA_DISTANCE) : -1.0f,
                          valid(vars) ? peek<float>(vars + OMNI_CAMERA_HEIGHT) : -1.0f);
            trace_event(line);
        }
        hk.run_base[0] = hx;
        hk.run_base[1] = hy;
        hk.run_base[2] = way;
        hk.run_base[3] = yaw;
    }
}

// The trace's camera note for this tick, and its two alarms: a jolt (the eye's speed or the turn changing
// suddenly) and the camera far from him. `eye` is the view's place.
void trace_note_and_alarms(gaddr cam, const float eye[3], const TracedView& seen) {
    const auto [yaw, pitch, hx, hy, hz, rx, ry, rz] = seen;
    float vel[3] = {0, 0, 0}, acc = 0.0f, yaw_v = 0.0f, pitch_v = 0.0f, turn_acc = 0.0f;
    if (hk.cw_have) {
        for (int i = 0; i < 3; ++i) {
            vel[i] = eye[i] - hk.cw_eye[i];
            const float a = vel[i] - hk.cw_vel[i];
            acc += a * a;
        }
        acc = std::sqrt(acc);
        yaw_v = std::remainder(yaw - hk.cw_yaw, OMNI_TURN);
        pitch_v = pitch - hk.cw_pitch;
        turn_acc = std::fmax(std::fabs(yaw_v - hk.cw_yaw_v), std::fabs(pitch_v - hk.cw_pitch_v));
    }
    char note[200];
    std::snprintf(note, sizeof note,
                  " | cam %s yaw %.1f pitch %.1f eye %+.2f %+.2f %+.2f d %.2f turn %+.4f acc %.3f tacc %.4f rs %+.2f %+.2f",
                  hk.mods_view_shown ? "mod" : "game", yaw * OMNI_DEG_PER_RAD, pitch * OMNI_DEG_PER_RAD, rx, ry, rz,
                  std::sqrt(rx * rx + ry * ry), yaw_v, acc, turn_acc, peek<float>(pad_at(OMNI_PAD_ANALOG)),
                  peek<float>(pad_at(OMNI_PAD_ANALOG + 4)));
    hk.cam_note = std::string(note) + (hk.camera_note.empty() ? "" : " |" + hk.camera_note);

    // A jolt: the eye's speed changing by more than 0.06 a tick, or the turn by more than 0.02 rad.
    if (hk.cw_cooldown > 0) {
        --hk.cw_cooldown;
    }
    if (hk.cw_have && hk.cw_cooldown == 0 && (acc > 0.06f || turn_acc > 0.02f)) {
        ++hk.jolts;
        char line[200];
        std::snprintf(line, sizeof line, "======== JOLT %d ======== eye change %.3f, turn change %.4f, %s camera%s",
                      hk.jolts, acc, turn_acc, hk.mods_view_shown ? "the mod's" : "the game's", hk.camera_note.empty() ? "" : hk.camera_note.c_str());
        trace_event(line);
        trace_dump("jolt");
        hk.cw_cooldown = 180;
    }
    // The camera far from him (more than 10 units): written down at once, with the two seconds
    // around it, and the game camera's distance setting and default (orbit +0x2C, +0x58).
    if (hk.far_cooldown > 0) {
        --hk.far_cooldown;
    }
    const float dist = std::sqrt(rx * rx + ry * ry + rz * rz);
    if (hk.cw_have && dist > 10.0f && hk.far_cooldown == 0) {
        const gaddr vars = peek<std::uint32_t>(cam + OMNI_CAMERA_VARS);
        char line[220];
        std::snprintf(line, sizeof line,
                      "======== CAMERA FAR ======== %.1f units from him, %s camera, strafe %s, distance setting %.2f "
                      "(default %.2f)",
                      dist, hk.mods_view_shown ? "the mod's" : "the game's", hk.strafe_held ? "held" : "up",
                      valid(vars) ? peek<float>(vars + OMNI_CAMERA_DISTANCE) : -1.0f, valid(vars) ? peek<float>(vars + OMNI_CAMERA_DISTANCE_DEFAULT) : -1.0f);
        trace_event(line);
        trace_dump("camera far");
        hk.far_cooldown = 300;
    }
    for (int i = 0; i < 3; ++i) {
        hk.cw_eye[i] = eye[i];
        hk.cw_vel[i] = vel[i];
    }
    hk.cw_yaw = yaw;
    hk.cw_pitch = pitch;
    hk.cw_yaw_v = yaw_v;
    hk.cw_pitch_v = pitch_v;
    hk.cw_have = true;
}

void camera_trace(gaddr cam) {
    if (!opt.trace || !playing()) {
        hk.cam_note.clear();
        hk.cw_have = false;
        return;
    }
    float eye[3], fwd[3];
    for (std::uint32_t i = 0; i < 3; ++i) {
        eye[i] = hk.mods_view_shown ? hk.mods_view.eye[i] : peek<float>(cam + OMNI_CAMERA_EYE + 4 * i);
        fwd[i] = hk.mods_view_shown ? hk.mods_view.forward[i] : peek<float>(cam + 4 * i);
    }
    float him[3];
    game::peek3(hero_at(OMNI_HERO_POS), him);
    if (hk.mods_view_shown) {  // (its own view: as it sees it, by his up)
        omni_up_in(&hk.up, eye, eye);
        omni_up_in(&hk.up, fwd, fwd);
        omni_up_in(&hk.up, him, him);
    }
    const float yaw = std::atan2(fwd[1], fwd[0]);
    const float pitch = pitch_of(fwd[2]);
    const auto [hx, hy, hz] = him;
    const float rx = eye[0] - hx, ry = eye[1] - hy, rz = eye[2] - hz;
    const TracedView seen{yaw, pitch, hx, hy, hz, rx, ry, rz};
    if (!hk.mods_view_shown) {
        trace_active_settings(cam, seen);
        trace_active_running(cam, seen);
    } else {
        hk.run_cam_ticks = 0;
    }
    trace_note_and_alarms(cam, eye, seen);
}

// Hooks rac1.camera.follow.apply_overrides. It undoes the last update's camera steers, asks for
// rac1's strafe camera (its state 0x81's) while strafing, then sets the turn speed for the rest of
// the camera's update.
template <class Original>
void follow_camera_hook(Original original, gaddr cam) {
    hk.follow_ran = true;  // (the camera handover log)
    lock_cam::set_game_camera(level_at(g_disc->game_camera));
    level_asks_trace(cam);
    mods_cam_before_update(cam);
    undo_cam_edits();
    const bool uya = uya_camera_on();
    if (uya) {
        uya_camera_values();
    }
    // Firing a weapon rac1 flags (item_defs +0x30: the Pyrocitor, the Suck Cannon), its camera
    // asks for the strafe camera (follow_camera_apply_overrides: hero +0x20AA): not with free_fire,
    // unless strafing.
    const gaddr flag = hero_at(OMNI_HERO_FIRE_CAM);
    const std::uint8_t fire_cam = peek<std::uint8_t>(flag);
    const bool hide = opt.free_fire && !hk.strafing && fire_cam != 0 && playing();
    if (hide) {
        poke<std::uint8_t>(flag, 0);
    }
    strafe_camera_requests(original, cam);
    if (hide) {
        poke<std::uint8_t>(flag, fire_cam);
    }
    if (uya) {
        uya_camera_drag();
    }
    if (mods_camera_in_use()) {
        mods_cam_view();
    }
    // Letting go of the strafe button, the Active Camera (Vanilla)'s recentring (its turn-score timers) waits until the view
    // is its own again, so it doesn't swing round while the view eases back to it.
    if (!hk.mods_cam_on && hk.mods_cam_release > 0) {
        const gaddr vars = peek<std::uint32_t>(cam + OMNI_CAMERA_VARS);
        if (valid(vars)) {
            poke<int16_t>(vars + OMNI_CAMERA_RECENTRE_TIMERS, 0);
            poke<int16_t>(vars + OMNI_CAMERA_RECENTRE_TIMERS + 2, 0);
            poke<int16_t>(vars + OMNI_CAMERA_RECENTRE_TIMERS + 4, 0);
        }
    }
    camera_trace(cam);

    set_camera_turn_speed(cam);  // "Camera speed" (always, 1.2.531)
}
