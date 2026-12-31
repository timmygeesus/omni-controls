// SPDX-License-Identifier: GPL-3.0-or-later
//
// Omni Controls: the first game's weapons, one line each. Everything the mod needs to know about a
// weapon lives here: its item id, its classes, the crosshair it shows in the strafe mode, whether its
// shots aim at that crosshair, and how far it reaches. To add or correct a weapon, change its line.
//
// Reach: how far from Ratchet the weapon can hit something, in world units, as the game's own code
// has it (level 00's program, PAL; the same on NTSC: speeds are per second and lifetimes are counted
// in 60ths of a second on both). For a shot that flies: its speed times how long it lives. Gold: the
// gold weapon's, where it differs. 0: no single reach (see its note). How each was found is in
// REACH NOTES below, with the instruction addresses.
//
// Ids: the item id is hero +0x10B8 (G1_ITEM_* in rac1_numbers.h for the ones code asks for by
// name); the class is the item moby's +0xA6, as the game's item table gives it (level 00's file
// 0x1ABF0, 76 bytes an item, word 0). A gold weapon is the same item and class with its gold flag set
// (the disc's weapon_gold byte for the item, data/addresses.h).
#ifndef OMNI_RAC1_WEAPONS_H
#define OMNI_RAC1_WEAPONS_H

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "rac1/data/rac1_numbers.h"
#include "rac1/move/angles.h"
#include "rac1/trigger_feel.h"

namespace omni_controls::rac1 {

// The one lookup every weapon table goes through: the line for `item`, or null with none (each table's lines have
// an `item`; a weapon with no line follows the rule the table is an exception to).
template <class Line, std::size_t N>
constexpr const Line* g1_line_for(const Line (&table)[N], int item) {
    for (const Line& line : table) {
        if (line.item == item) {
            return &line;
        }
    }
    return nullptr;
}

// How a weapon aims in the strafe mode (lock_cam.cpp):
enum G1Aim {
    G1_AIM_LEVEL,      // as without strafing: along his facing, level
    G1_AIM_CROSSHAIR,  // at the crosshair's point (OMNI_AIM_DISTANCE_GUN), up, down and sideways
};

// What an item's crosshair looks for in the strafe mode (its line's last column; the one answer to "what is
// the crosshair on?", lock_cam's crosshair_tick): it turns red on it, and the item's green marker goes on it.
enum G1LooksFor {
    G1_LOOKS_FOR_ENEMIES,      // a live enemy on the crosshair's line, within its reach (crosshair_enemy)
    G1_LOOKS_FOR_OWN_LOCK,     // its own lock-on, which its module reports (lock_cam::note_own_lock; the Bomb
                               // Glove's snap; owner 1.2.219)
    G1_LOOKS_FOR_SWING_POINTS, // the swing or grapple point the game's first-person marker would be on
                               // (swingshot::crosshair_target, k_g1_swing_targets)
};

// How an item's green marker looks on its target (its line's marker column; k_g1_marker_looks below).
enum G1Marker {
    G1_MARKER_HOMING,  // the Blaster's: sized by distance, at the aim height; a homing weapon may home on it
    G1_MARKER_SWING,   // the Swingshot's first-person one: fixed size on the point's place
};

// How an item targets outside strafing (its line's `outside` column; owner 1.2.481: outside strafing the weapons are
// the original game's). The mod's crosshair rules (the red crosshair, crosshair targeting, the homing rule, the
// lock-on cone) are strafing only. (The R.Y.N.O.'s picks are its own setting's everywhere: ryno.cpp.)
enum G1Outside {
    G1_OUTSIDE_GAME,    // the original game's own targeting, untouched (the Blaster's pick, the Devastator's lock)
    G1_OUTSIDE_FACING,  // the Blaster's pick as a rule (lock_cam facing_enemy, G1_FACING_*), with its green marker
                        // and homing on it, for a weapon the game gives none (the Modified Suck Cannon)
};

struct G1Weapon {
    const char* name;
    int item;              // item id
    int oclass;            // the item's class
    int crosshair;         // the crosshair it shows in the strafe mode: a picture (G1_RETICLE_*), 0 for
                           // the default (G1_CROSSHAIR_DEFAULT), G1_CROSSHAIR_FALLBACK (the fallback crosshair,
                           // a weapon the game gives none), or G1_CROSSHAIR_NONE
    std::uint32_t colour;  // ...its colour (alpha, blue, green, red), or 0 for the default's
    G1Aim aim;             // how it aims while strafing (above)
    unsigned marks;        // its exceptions to the rules (G1_MARK_*, below), 0 for none
    bool turns_red;        // "Crosshair turns red on enemies" applies to it
    float reach;           // how far it reaches, units (0: no single reach)
    float gold_reach;      // ...the gold version's (0: the same)
    int demo;              // its pause-menu item demo (G1_DEMO_*, rac1_numbers.h), G1_DEMO_NONE if not known
    G1LooksFor looks_for = G1_LOOKS_FOR_ENEMIES;  // what its crosshair looks for (above); only the others say so
    G1Marker marker = G1_MARKER_HOMING;           // how its green marker looks (above); only the others say so
    float cone = 0.0f;     // its lock-on cone round the crosshair's line, degrees from the screen's middle
                           // (lock_cam::cone_enemies), with the keyboard and mouse; 0: the line alone
    float pad_cone = 0.0f; // ...on a controller (game::on_controller); the same as `cone` for the R.Y.N.O. A weapon
                           // marked G1_MARK_PLAYER_CONE takes both from the player's settings instead
    G1Outside outside = G1_OUTSIDE_GAME;  // how it targets outside strafing (above); only the others say so
};

// A weapon's exceptions to the rules (its line's marks):
enum G1Mark : unsigned {
    G1_MARK_SPINS = 1u << 0,        // its crosshair and its green lock-on marker turn, as the game's
                                    // Devastator's do (owner 1.2.254: none turns now; one word to bring back)
    G1_MARK_AIM_FORWARD = 1u << 1,  // its shots follow his ready-made forward (hero +0x670) as well as
                                    // his rows, so the crosshair aim turns that too (the Pyrocitor's flame)
    G1_MARK_LOCKS_ON = 1u << 2,     // the passive camera's lock-on is handed to the gun's own lock, which the
                                    // game only makes in first person (devastator_lock, lock_cam.cpp)
    G1_MARK_THROW_SOUND = 1u << 3,  // a glove that plays the throw sound (0x1A) on release, which a
                                    // standing throw doubles (a vanilla bug; its fix left this mod in 1.2.642)
    G1_MARK_CROSSHAIR_TARGET = 1u << 4,  // with crosshair_targeting, in the passive camera, its auto-aim (the
                                    // Blaster) or lock-on (the Devastator) takes only the enemy the
                                    // crosshair is on, within its reach; the game's own picks are off
    G1_MARK_TARGET_MARKER = 1u << 5,  // its own code draws no green marker on its target: the mod draws
                                      // the Blaster's on the crosshair's enemy (with crosshair targeting)
    G1_MARK_AMMO_HELD = 1u << 6,      // its ammo is the enemies it holds (hero +0x2078, the Suck Cannon),
                                      // not its count in weapon_ammo
    G1_MARK_NO_AMMO = 1u << 7,        // it never runs out (no count of its own, no ammo pickup class)
    G1_MARK_HAS_GOLD = 1u << 8,       // it has a gold version: its code checks weapon_gold for it
                                      // (docs-archive/GOLD-WEAPONS.md)
    G1_MARK_GLOVE_FIRE = 1u << 10,    // its fire goes through the gloves' shared case (item input L00 0x228FA8,
                                      // switch 0x228804: items 10, 17, 20, 24, 25): a press counts for 7 polls,
                                      // and empty it clicks on each (a vanilla bug; its fix left this mod in 1.2.642)
    G1_MARK_GLOVE_RELEASE = 1u << 11, // its glove lets go on an exact tick of his throw (G1_GLOVE_*_RELEASE; gloves.cpp)
    G1_MARK_AIMS_WITH_LOOK = 1u << 12, // its glove aims with the game camera while a look button is held (gloves.cpp)
    G1_MARK_PICKS_ENEMY = 1u << 13,   // its glove picks an enemy for an unaimed throw (Bomb: 0x2C4074, hero +0xA50;
                                      // the Mine, Doom and Decoy gloves pick none); undone by gloves.cpp
    G1_MARK_TARGETS_ANY = 1u << 14,   // with target_objects, its crosshair's target is anything the game lets weapons
                                      // aim at (flag 0x1000: crates, buttons...), as its first-person view marks;
                                      // else enemies only (lock_cam's live_target)
    G1_MARK_PLAYER_CONE = 1u << 16,   // its lock-on cone is the player's settings, Mouse lock-on cone and Controller
                                      // lock-on cone (lock_cam cone_now, owner 1.2.561); its cone columns are unused
};
// The ammo rule (lock_cam's `loaded`): a weapon has something to fire while its count in the game's
// ammo table (weapon_ammo, by item id) is over 0; its marks above say otherwise. Empty, its crosshair
// is faint and doesn't turn red, and it gets no green marker. The weapons with an ammo pickup class (AmmoPickupUpdate,
// L00 0x2C6720): Bomb Glove, Devastator, Visibomb Gun, Blaster, Pyrocitor, Mine Glove, Tesla Claw,
// Glove of Doom, R.Y.N.O., Drone Device, Decoy Glove. The others are marked.
constexpr int G1_DEMO_NONE = -1;

// The Suck Cannon (class 0x351): its moby state on the tick it fires the first enemy it holds (its
// update's state switch, L00 0x2DBD08; the fire case 0x2DC69C), and how many enemies it holds.
constexpr int G1_SUCK_CANNON_START = 0;  // its first step: holding anything -> 4, else 1
constexpr int G1_SUCK_CANNON_EMPTY = 1;  // empty, waiting for the fire button (never looks at the slots)
constexpr int G1_SUCK_CANNON_HOLDING = 4;  // holding an enemy: the only state it fires from (0x2DC284)
constexpr int G1_SUCK_CANNON_FIRING = 5;
constexpr unsigned G1_SUCK_CANNON_WAIT = 0x08;  // s32 in its variables: set to 25 ticks on firing, fires again at 0 (0x2DC5E8)
constexpr int G1_SUCK_CANNON_SLOTS = 5;
constexpr int G1_SUCK_CANNON_SLOTS_GOLD = 10;

// A sucked-up enemy's flight modes (its record's OMNI_FLIGHT_MODE; CarriedMobyUpdate switches on
// mode - 1, table L00 0x1EA4F0; docs-archive/SUCK-CANNON.md has the whole story). 1-3: pulled in by the
// beam; 4: held in the gun; 5: fired: flies along its velocity, homing on its target if it has one,
// with a little gravity (0.00925 x frame scale squared a tick); it bursts when its life ends, when it is
// over 60 units from the hero, when its speed is below 0.01 x frame scale, or when it hits something
// head-on (the hit's normal over 50 degrees up; the gold cannon also on any enemy). Any other hit makes
// it mode 6: the same flight, its velocity bent along what it hit, tumbling (it bounces along). 7:
// dropped from the beam: falls with gravity 0.013 until it lands. A burst sets mode 0.
constexpr std::int16_t G1_FLIGHT_OVER = 0;
constexpr std::int16_t G1_FLIGHT_HELD = 4;
constexpr std::int16_t G1_FLIGHT_FIRED = 5;
constexpr std::int16_t G1_FLIGHT_BOUNCED = 6;
constexpr std::int16_t G1_FLIGHT_DROPPED = 7;
constexpr int G1_FLIGHT_LIFE_MAX = 300;
// A fired or bounced shot whose place is below this height is removed quietly: the burst with no sparks,
// debris or sound, and no gold blast (CarriedMobyUpdate's first test in those modes, L00 0x2DE508..0x2DE53C:
// moby +0x18 < 2.0 -> 0x2DDDE8 with its effect argument 0). The other bursts pass 1 (0x2DEACC, 0x2DEB0C).
constexpr float G1_FLIGHT_FLOOR = 2.0f;

// How a weapon's shot behaves: the mod's projectile profile. G1_SHOT_VANILLA is the game's own
// behaviour. With `mod_flies` the shot is the mod's own projectile (projectile.h): a point flown in a
// straight line (or turning toward its target) and tested with the game's line test; what the weapon
// fired rides on it, and the game's own flight is off until it ends (the Suck Cannon: suck_cannon.cpp).
struct G1Shot {
    bool homes;      // flies at the target the weapon picks
    bool grows;      // grows back from its held size in flight (else full size as it leaves)
    float speed;     // its speed against the game's (1: the game's; the Suck Cannon's is about 22 units a second)
    bool carries;    // takes the shooter's own movement as it leaves (else only the aim)
    bool homes_on_crosshair;  // with crosshair targeting, in the passive camera: homes on the crosshair's enemy
    bool mod_flies;  // the mod's projectile carries it (else the game's flight, with the rules above)
};
constexpr G1Shot G1_SHOT_VANILLA{true, true, 1.0f, true, false, false};
// The Suck Cannon (always, since 1.2.159). Its speed is the game's; the setting suck_cannon_speed scales it
// (1.5 always, 1.2.140-1.2.281).
constexpr G1Shot G1_SHOT_STRAIGHT{false, false, 1.0f, false, true, true};

// What a fired Suck Cannon enemy does to what it hits, as the game's flight does it (its sweep's hit
// query, InitDirectionalHitQuery L00 0x25A8C0 called at 0x2DE814: the flying enemy the source, this
// mask, this damage, gold or not; the burst itself, 0x2DDDE8, damages nothing), and how far and long
// it flies (the flight bursts it over 60 units from the hero, 0x2DEB58, or when its life ends: 300
// sixtieths of a second, G1_FLIGHT_LIFE_MAX).
// The Suck Cannon's pull (SuckCannon_ScanTargets, L00 0x2DB810, each tick of state 3, sucking). Its
// aim (0x2DB700): from the gun's joint 0, toward yaw hero +0x688 and pitch hero +0x684 (the gun moby's
// +0x44 instead while hero +0x22C8 is 1); in first person (hero state 1 or 30) the camera's yaw and
// minus its pitch, from 1.2 ahead of him. Each object on the update list with flag 0x1000, a suck
// handler (class +0x2C table's first entry not 0x2DCCF8) and its flight mode below 6 is a candidate:
// within G1_SUCK_REACH of the gun moby's place; if not yet pulled (mode below 3) also within the cone:
// its place G1_SUCK_AIM_LIFT up, the yaw to it (atan2 of the flat gap) and the pitch to it (atan2 of the
// height gap over the whole distance) each within G1_SUCK_CONE of the aim (G1_SUCK_NEAR_CONE closer
// than G1_SUCK_NEAR), and nothing of the level's on the line (0x1EFFF0). The gun holds 5 (gold 10).
constexpr float G1_SUCK_REACH = 15.0f;
constexpr float G1_SUCK_NEAR = 3.0f;
constexpr float G1_SUCK_CONE = 0.20944f;       // radians, 12 degrees (the game squares: 0.0438649)
constexpr float G1_SUCK_NEAR_CONE = 1.91986f;  // radians, 110 degrees (squared 3.68587)
constexpr float G1_SUCK_AIM_LIFT = 0.4f;

constexpr std::uint32_t G1_SUCK_SHOT_HIT_MASK = 0x430000u;
constexpr float G1_SUCK_SHOT_DAMAGE = 2.0f;
constexpr float G1_SUCK_SHOT_REACH = 60.0f;
// The Modified Suck Cannon's arc (setting suck_cannon_arc; always 1.2.199-1.2.281; 1.2.195's arc, as a
// launcher fires): every shot keeps the speed it is fired at and falls by G1_SUCK_ARC_GRAVITY (units a tick a
// tick at frame scale 1, x frame scale squared, as the game's own): half the game's fired gravity (0.00925,
// mode 5 above), so its longest throw (45 degrees: speed squared / gravity, about 65 at ~33 units a second) is
// about the reach. Arc off: it flies straight along the gun's aim. G1_SUCK_SHOT_REACH is how far its aim looks
// for a point and, with suck_cannon_range_burst, where it bursts in the air (more than that from Ratchet, as
// the game's flight, 0x2DEB58). Else it bursts only where it hits something;
// one that never does (a bottomless pit) is removed quietly once G1_SUCK_SHOT_FALL_MOST below Ratchet or
// after G1_SUCK_SHOT_LIFE_MOST sixtieths of a second (owner 1.2.199: 50 units, 10 seconds).
constexpr float G1_SUCK_ARC_GRAVITY = 0.004625f;
constexpr float G1_SUCK_SHOT_FALL_MOST = 50.0f;
constexpr float G1_SUCK_SHOT_LIFE_MOST = 600.0f;

// The vanilla Bomb Glove (glove class 0xC0, Moby192Update L00 0x2C39D0; the bomb class 121, HeroBombUpdate
// 0x2AEDD0): the bomb flies 8.5 units a second level (0x2C38FC), falls 11 x ft^2 (0x2C3EC8; a third
// lighter than G1_SUCK_ARC_GRAVITY) and lands 8.5 ahead (11 gold, aimed), or on an enemy its pick finds up to
// 15 away (best distance starts at 15, 0x2C3C5C; no gold change). In flight (state G1_BOMB_FLYING) it moves by
// its velocity each tick, then a line test from where it was: an object (not Ratchet in its first 10 ticks)
// sets it off; the ground, the first time, stops it ("landed", OMNI_BOMB_LANDED 1, 0x2AF4BC) and the next
// touch sets it off; once landed any touch does. Going off: moby +0xBC (0x2AF67C / 0x2AF6A4), then the
// contact blast and the growing blast (state 2, 0x2AF7F4), all the game's own.
// Aimed (a look button held, pad held & G1_BUTTONS_LOOK, 0x2C3D48) it aims along the game camera's forward,
// pitch clamped 0.5934 up / -1.3963 down, within 8.5 (11 gold): bomb_glove.cpp shows it that in the passive camera.
constexpr int G1_BOMB_HELD = 0;         // the bomb's state (moby +0x20) in the glove
constexpr int G1_BOMB_FLYING = 1;       // ...in flight
// A glove (G1_MARK_GLOVE_RELEASE: the Bomb 0x2C3B34..0x2C3BE4, Mine 0x2C2F40.., Doom 0x2C8EC4.., Decoy 0x2D3C8C..
// gloves' updates, the same code) lets go of what it throws (plays sound 0x1A, takes the ammo, its moby state
// G1_GLOVE_THROWING) in first person on the fire press, in the standing throw (G1_STATE_STANDING_GLOVE_THROW) when his state
// timer (hero +0x198) is G1_GLOVE_STAND_RELEASE, and while the item's animation runs (moving, in the air) when its
// ticks (hero +0x1BC) are G1_GLOVE_MOVING_RELEASE: NTSC ticks, through 0x1FEED0. Only on those exact ticks.
constexpr int G1_GLOVE_THROWING = 3;
constexpr int G1_GLOVE_STAND_RELEASE = 16;
constexpr int G1_GLOVE_MOVING_RELEASE = 17;

// How a glove's throw flies, for the passive camera's landing point (gloves.cpp, "Gloves aim with the passive camera";
// owner 1.2.235: each at its own vanilla shape and reach, the reach columns above). The Bomb Glove's own aim is
// bomb_glove.cpp's (snap, homing). velocity: where in the held thing's vars its velocity sits (units a tick; the
// game's landing marker is worked out from it, its flight adds it to its place). speed and fall are x frame time /
// frame time squared, as the game's own.
// The landing marker is the mod's (owner 1.2.238, bomb_glove::place_marker): the game works it out by flying the
// throw in 10-tick straight pieces (the Bomb's 0x2AE6B0), which cut the curve short (it lagged up to ~0.03 and caught
// up once a piece, ~1.7 units); it is a tick behind the aim; its Decoy marker never passes 2.5 (1.2.239's log). The
// mod flies the throw itself, a tick at a time with the line test, and puts the marker where it first touches.
enum G1GloveLob {
    G1_LOB_ACROSS,  // a set speed across, up as needed (projectile::throw_across)
    G1_LOB_45,      // 45 degrees, as fast up as across (projectile::throw_45)
};
struct G1GloveThrow {
    int item;
    G1GloveLob lob;
    float speed;     // across (G1_LOB_ACROSS)
    float fall;      // its gravity
    std::uint32_t velocity;
    float hand_up;   // its throw point's height over his place (bomb_glove::hand_point; the Bomb's G1_BOMB_HAND_UP)
    std::uint32_t marker;  // where in its vars the game keeps the landing marker's place (the Bomb's OMNI_BOMB_MARKER)
};
constexpr G1GloveThrow k_g1_glove_throws[] = {
    // Mine: L00 0x2C2C30 (called at 0x2C3558: gravity 9.8; its shortest throw, 1, not copied); velocity at vars +0x00.
    {G1_ITEM_MINE_GLOVE,    G1_LOB_45,     0.0f, 9.8f, 0x00, 0.49082f, 0x10},
    // Doom: 0x2C8680 (from 0x2C8D70: 8.5 across, gravity 9); velocity at vars +0x00.
    {G1_ITEM_GLOVE_OF_DOOM, G1_LOB_ACROSS, 8.5f, 9.0f, 0x00, 0.39082f, 0x10},
    // Decoy: 0x2D33E0 (from 0x2D3AD4: 8.5 across, gravity 9); velocity at vars +0x10 (its marker at +0x20).
    {G1_ITEM_DECOY_GLOVE,   G1_LOB_ACROSS, 8.5f, 9.0f, 0x10, 0.39082f, 0x20},
};
constexpr const G1GloveThrow* g1_glove_throw(int item) {
    return g1_line_for(k_g1_glove_throws, item);
}
// The aimed throw's numbers (0x2C3790, 0x2C3C2C): reach 8.5, gold + 2.5 (x the gold byte); across 8.5 x ft a
// tick; falls 11 x ft^2 a tick; thrown from his hand: his forward's yaw - 0.362, 0.859 out, 0.491 up.
constexpr float G1_BOMB_THROW_REACH = 8.5f;
constexpr float G1_BOMB_THROW_REACH_GOLD_EXTRA = 2.5f;
constexpr float G1_BOMB_THROW_SPEED = 8.5f;  // x frame time: units a tick across (0x2C38FC)
constexpr float G1_BOMB_FALL = 11.0f;        // x frame time squared: taken off its upward speed each tick
constexpr float G1_BOMB_HAND_TURN = -0.361968f;
constexpr float G1_BOMB_HAND_OUT = 0.859039f;
constexpr float G1_BOMB_HAND_UP = 0.49082f;
// The Modified Bomb Glove's aim in the passive camera (bomb_glove.cpp; owner 1.2.204, back in 1.2.224): the screen's
// middle within the reach of his hand (gold too); a live enemy within the snap of that point takes its place; thrown
// at the speed (units a second, x frame time a tick; vanilla 8.5) with the game's fall, homing on that enemy.
constexpr float G1_BOMB_AIM_REACH = 15.0f;  // the laser's look; the aim and lock-on stay within reach() (owner 1.2.225)
// An aim point past the radius drops straight down onto the ground below it, at most this far.
constexpr float G1_BOMB_DROP_MOST = 30.0f;
constexpr float G1_BOMB_AIM_SPEED = G1_BOMB_THROW_SPEED;  // owner 1.2.227: the Active Camera (Vanilla)'s (vanilla) lob, was 20
constexpr float G1_BOMB_SNAP = 3.0f;
// An explosion's blast as the game makes one (SendRadialMessageToMobys, L00 0x25BA50, after
// coll_sphere_mobys 0x1F2BE8 lists what is within `radius`): the same `damage` to everything in it (no
// fall-off), each pushed along (cos yaw x push_out, sin yaw x push_out, push_up), yaw from the centre to
// it, with the hit `mask`. One hit a moby a tick is kept, the bigger damage (0x25AB28).
struct G1Blast {
    float radius;
    float damage;
    float push_out;
    float push_up;
    std::uint32_t mask;
};
// The gold Suck Cannon's blast in the game: end of the burst effect, L00 0x2DDD34..0x2DDDA0 (the Bomb
// Glove's call); the normal cannon has none.
constexpr G1Blast G1_SUCK_BLAST_GAME_GOLD = {3.0f, 2.0f, 1.0f, 1.0f, 0x830000u};
// A fired enemy's hit ball in the game: the flight record's radius (+0x80), 0.863 for every enemy on every
// planet (shared setup L00 0x2CA6B8); the flight's sweep hits what it touches (0x2DE86C).
constexpr float G1_SUCK_SHOT_HIT_RADIUS = 0.863f;
// The mod's Suck Cannon blasts (suck_cannon_blast, owner 1.2.166; sizes owner 1.2.294, 1.2.166-1.2.293
// normal 3 / gold 6 with 4 damage): the normal cannon's as big as the game's shot's hit ball, with the
// game's direct-hit damage (2); the gold one's the game's own gold blast.
constexpr G1Blast G1_SUCK_BLAST_NORMAL = {G1_SUCK_SHOT_HIT_RADIUS, 2.0f, 1.0f, 1.0f, 0x830000u};
constexpr G1Blast G1_SUCK_BLAST_GOLD = G1_SUCK_BLAST_GAME_GOLD;

// The kinds of crosshair the game draws (the reticle queue's +0x18). A kind is a picture of the
// HUD's picture table (L00 0x16D280, 16 bytes a picture; the drawer L00 0x1EDFB8 looks it up through
// 0x1F9618), and EffectQueue_Add (L00 0x1EE2E0) sets up 13 and 31 to 39 as crosshairs.
constexpr int G1_RETICLE_SUCK_CANNON = 0x21;
constexpr int G1_RETICLE_RYNO = 0x23;
constexpr int G1_RETICLE_SWINGSHOT = 0x24;
constexpr int G1_RETICLE_WRENCH = 0x25;
constexpr int G1_RETICLE_BLASTER = 0x26;
constexpr int G1_RETICLE_DEVASTATOR = 0x27;
// The throwing gloves' landing marker: its two spinning quads' pictures from the same table (glove-marker-draw notes).
constexpr int G1_PICTURE_GLOVE_MARKER_1 = 17;
constexpr int G1_PICTURE_GLOVE_MARKER_2 = 18;

// Every crosshair picture, and what queues it (a scan of all 19 levels' code for each
// EffectQueue_Add's kind). The crosshair browser (Debug) steps through these, in this order.
// How each looks (the owner, 1.2.117, browser number: picture):
//   1: 13  a slightly wide oval, traditional crosshair. Plain; owner finds it ugly.
//   2: 31  a triangle, low resolution; looks too unlike the others. Unused: likely a beta crosshair.
//   3: 32  a circle, thicker lines. Unused: likely a beta crosshair.
//   4: 33  the Suck Cannon's: two semicircles meeting. Fits the game's look (owner's favourite).
//   5: 34  a tall oval. Unused: likely a beta crosshair.
//   6-10: the R.Y.N.O., Swingshot, wrench, Blaster and Devastator crosshairs.
//   11, 12: 17 and 18, the gloves' landing marker's two pictures (three small pointed ticks; a ring
//           broken into three arcs; which number is which not known). Look really good (owner,
//           1.2.252); weapons' crosshairs 1.2.252-1.2.254, then back to vanilla.
// Each line's `pack_folder`: where OpenRAC's texture pack keeps its picture (`<game data>/texture_packs/<pack>/`, its
// one SVG there), for the markers the mod draws itself (world_markers.cpp, "Green markers stay on their enemies");
// none for a picture with no folder there, which stays the game's drawing.
struct G1Crosshair {
    int picture;
    const char* used_by;
    const char* pack_folder;
};
inline constexpr G1Crosshair k_g1_crosshairs[] = {
    {13, "objects on Gaspar, Quartu and Veldin 2 (classes 1206 and 256)", nullptr},
    {31, "nothing", nullptr},
    {32, "nothing", nullptr},
    {G1_RETICLE_SUCK_CANNON, "Suck Cannon", "HUD/Reticles/Suck Cannon"},
    {34, "nothing", nullptr},
    {G1_RETICLE_RYNO, "R.Y.N.O.", "HUD/Reticles/R.Y.N.O"},
    {G1_RETICLE_SWINGSHOT, "Swingshot", "HUD/Reticles/Swingshot"},
    {G1_RETICLE_WRENCH, "wrench throw", "HUD/Reticles/Wrench"},
    {G1_RETICLE_BLASTER, "Blaster", "HUD/Reticles/Blaster"},
    {G1_RETICLE_DEVASTATOR, "Devastator", "HUD/Reticles/Devastator"},
    // The throwing gloves' landing marker's two pictures (its draw callback, 0x2ADE90, takes them from the same
    // table, as effect pictures 17 and 18): here to see how they look flat, for the Bomb Glove's Crosshair aim's
    // reticle (docs-archive/BOMB-GLOVE-MODES.md).
    {G1_PICTURE_GLOVE_MARKER_1, "the gloves' landing marker (first picture)", nullptr},
    {G1_PICTURE_GLOVE_MARKER_2, "the gloves' landing marker (second picture)", nullptr},
};
constexpr int G1_CROSSHAIR_COUNT = sizeof k_g1_crosshairs / sizeof k_g1_crosshairs[0];

// Crosshair colours (the reticle queue's +0x14: alpha, blue, green, red).
constexpr std::uint32_t G1_COLOUR_RED = 0xFF0F0FFFu;           // the Blaster's and R.Y.N.O.'s
constexpr std::uint32_t G1_COLOUR_DARK_RED = 0xFF180A65u;      // the Devastator's
constexpr std::uint32_t G1_COLOUR_SWINGSHOT = 0xFF0000FFu;
constexpr std::uint32_t G1_COLOUR_WRENCH = 0xFF917267u;
constexpr std::uint32_t G1_COLOUR_MARKER_GREEN = 0xFF0FFF0Fu;  // the target markers (auto-aim, lock-on)

// ==== How solid the crosshairs and reticles are (owner, 1.2.517; launcher sliders since 1.2.519) ====
// Settings "Crosshair opacity (%)" (crosshair_opacity) and "Reticle opacity (%)" (reticle_opacity), 0-100: 100 solid
// (as the game draws them), 0 invisible. One rule for all of them (world_markers::set_opacity):
// - CROSSHAIR: every picture in the middle of the screen (each weapon's crosshair, the mod's and the game's own).
// - RETICLE: every picture at a point in the level (the green and red target markers, the game's and the mod's).
//   Not the gloves' landing marker on the floor (an effect, not a reticle).
// world_markers::queue_opacity and world_markers' drawing apply them; at 100 nothing is changed.
// A colour word's full alpha, as the PS2 draws: 0x80 (more draws as full). Unchecked in OpenRAC: if 50% looks like a
// quarter in game, OpenRAC reads 0xFF as full: make this 0xFF.
constexpr std::uint32_t G1_ALPHA_FULL = 0x80u;
// The colour word at most `opacity` solid (its alpha no higher than that much of full; a colour already more
// see-through keeps its own). Applying it twice changes nothing. At 1 or more: the colour as it is.
constexpr std::uint32_t g1_with_opacity(std::uint32_t colour, float opacity) {
    if (opacity >= 1.0f) {
        return colour;
    }
    const std::uint32_t most = static_cast<std::uint32_t>(static_cast<float>(G1_ALPHA_FULL) * (opacity > 0.0f ? opacity : 0.0f) + 0.5f);
    const std::uint32_t alpha = colour >> 24;
    return (colour & 0x00FFFFFFu) | ((alpha < most ? alpha : most) << 24);
}
// The faint crosshair (setting crosshair_out_of_reach_opacity, owner 1.2.584; lock_cam's crosshair_faint, drawn by
// crosshair.cpp): every weapon's crosshair, while the weapon has 0 ammo (the ammo rule, above: G1_MARK_NO_AMMO never,
// G1_MARK_AMMO_HELD while it holds no enemy), is drawn that share of the crosshair opacity (50: half as solid). What
// the crosshair is on, and how far off, changes nothing (1.2.544-1.2.583: faint while nothing was within reach).

// The Blaster's green marker (Moby_Blaster_Update, L00 0x2B6010..0x2B60B0): on its target's place,
// raised by the target's aim height (its target record +0x10, else G1_TARGET_HEIGHT_DEFAULT), sized
// |0.9 - 0.65 x distance from the camera / 50|, turned 0.
constexpr float G1_TARGET_HEIGHT_DEFAULT = 0.5f;
// The Blaster's pick (Weapon_Blaster_PickTarget, L00 0x2B5998, read 1.2.481): the game's target list (flag 0x1000),
// each one's aim point (place + aim height) within 20 of the shot's start and within G1_FACING_ANGLE of the gun's
// heading (when past it, less the angle its size takes), a clear line to it from the camera and from the start
// (0x1EFFF0); the nearest. (The game stops at the first one with a blocked line; the mod passes over it.)
constexpr float G1_BLASTER_PICK_REACH = 20.0f;
constexpr float G1_FACING_ANGLE = 0x1.41b2f8p-3f;  // 0.15708 radians (9 degrees), word 0x3E20D97C
constexpr float G1_MARKER_SIZE = 0.9f;
constexpr float G1_MARKER_SHRINK = 0.65f;
constexpr float G1_MARKER_SHRINK_DISTANCE = 50.0f;
// A green marker's size at (dx, dy, dz) from the camera's eye: |G1_MARKER_SIZE - G1_MARKER_SHRINK x the distance /
// shrink_distance| (the R.Y.N.O.'s markers have their own distance, G1_RYNO_MARKER_SHRINK_DISTANCE).
inline float g1_marker_scale(float dx, float dy, float dz, float shrink_distance = G1_MARKER_SHRINK_DISTANCE) {
    const float d = std::sqrt(dx * dx + dy * dy + dz * dz) / shrink_distance;
    return std::fabs(G1_MARKER_SIZE - d * G1_MARKER_SHRINK);
}

// The crosshair rule (crosshair.cpp; the owner, 1.2.255): in the strafe mode, an item in hand shows the
// crosshair the original game gives it (its line below, in the game's colour, never spinning), and an
// item the game gives none shows none, as does an item with no line (this default); since 1.2.548 the
// ones whose line says G1_CROSSHAIR_FALLBACK show the fallback crosshair (below) with its setting on. The game's own:
// wrench throw, Suck Cannon, Devastator, Swingshot, Blaster, R.Y.N.O. (crosshairs.md scan, above).
// (1.2.118-1.2.254 gave every item one; families by how a weapon hits were tried and set aside.)
// The game draws each as a square of its own screen dots, which are about 8% wider than tall, so round
// pictures look slightly wide (the original's look; a fix would be OpenRAC's).
constexpr int G1_CROSSHAIR_NONE = -1;
constexpr int G1_CROSSHAIR_DEFAULT = G1_CROSSHAIR_NONE;
constexpr std::uint32_t G1_COLOUR_DEFAULT = G1_COLOUR_RED;
// The fallback crosshair (setting fallback_crosshair, owner 1.2.548): a weapon the game gives no crosshair whose line
// says G1_CROSSHAIR_FALLBACK shows the crosshair of the weapon the setting names (a choice since 1.2.586, owner; the
// wrench's until then), picture and colour from that weapon's line; none with it off, as vanilla.
// A picture only: the weapon aims and fires as before; the crosshair rules (red, faint, grow, opacity) apply to it as
// to any. A new weapon is a new line saying so.
constexpr int G1_CROSSHAIR_FALLBACK = -2;
constexpr int G1_FALLBACK_OFF = -1;  // no item
// The setting's choices besides off: every weapon with a crosshair of its own. A new one is a line here and a choice in
// openrac-mod.json (tests/manifest_check.py compares the two).
struct G1FallbackChoice {
    const char* value;  // as the setting stores it
    int item;           // whose crosshair
};
inline constexpr G1FallbackChoice k_g1_fallback_choices[] = {
    {"wrench", G1_ITEM_WRENCH},         {"blaster", G1_ITEM_BLASTER},         {"devastator", G1_ITEM_DEVASTATOR},
    {"ryno", G1_ITEM_RYNO},             {"suck_cannon", G1_ITEM_SUCK_CANNON}, {"swingshot", G1_ITEM_SWINGSHOT},
};
constexpr int g1_fallback_item(std::string_view value) {
    for (const G1FallbackChoice& c : k_g1_fallback_choices) {
        if (value == c.value) {
            return c.item;
        }
    }
    return G1_FALLBACK_OFF;
}

// The Devastator's missile's class (gold_devastator_missile in the catalogue).
constexpr int G1_CLASS_DEVASTATOR_MISSILE = 0x99;

// The Devastator gun's own variables (its moby +0x78; devastator_update, L00 0x2B33E8). Its lock is
// made only in first person (hero state 30, L00 0x2B3504): the enemy on a 70 ray from the camera,
// kept 20 ticks (0x2B35B4). Firing in first person, a lock gets the missiles (0x2B39BC); in third
// person the game first looks for the enemy nearest the aim (0x2B3930, 0x2B39F4) and keeps the
// lock if it finds none (0x2B3CCC). The ammo counts are by item id.
constexpr unsigned G1_DEVASTATOR_COOLDOWN = 0x00;     // s32, 0: ready
constexpr unsigned G1_DEVASTATOR_LOCK = 0x10;         // u32: the locked enemy's moby, 0 none
constexpr unsigned G1_DEVASTATOR_LOCK_TICKS = 0x14;   // s32: ticks it is kept
constexpr unsigned G1_DEVASTATOR_LOCK_HEIGHT = 0x18;  // f32: where on it, over its place
constexpr float G1_DEVASTATOR_LOCK_TIME = 20.0f;      // the ticks the gun keeps a lock (at 60 a second)

// A Devastator missile (class G1_CLASS_DEVASTATOR_MISSILE; Moby_GoldDevastatorMissile_Update L00 0x2B1688, spawned by
// SpawnMissile 0x2B0F58): its target in its variables (the homing reads only this, 0x2B17C4), and how its flight
// ended, in the moby (the contact test, 0x2B1F68). docs-archive/SHOT-KEEPS-TARGET.md has every field.
constexpr unsigned G1_DEVASTATOR_MISSILE_TARGET = 0x18;  // u32 in its variables: the enemy it homes on, 0 none
constexpr unsigned G1_DEVASTATOR_MISSILE_LIFE = 0x14;    // s32 in its variables: ticks left, counting down from 300 scaled
constexpr unsigned G1_SHOT_HIT = 0xBC;                   // u8 in the moby: 0 flying, 1 hit the level, 2 hit an object

// "A fired shot keeps its target" (keeps_target.cpp; owner 2026-12-19, docs-archive/SHOT-KEEPS-TARGET.md): the
// weapons whose shots keep the enemy they were fired at, one line each. A new weapon is a new line.
struct G1KeptShot {
    int item;               // the weapon (G1_ITEM_*)
    int shot_class;         // its shot's moby class
    unsigned target;        // where in the shot's variables it keeps its target
    unsigned life;          // where in the shot's variables its ticks left count down (it grows: a new shot in the slot)
    bool hides_others;      // its own pick on firing takes the nearest enemy it finds (the Devastator's third-person
                            // search, L00 0x2B39E0): only the marked enemy is shown to it, during the item update
    unsigned gun_ready;     // the gun's variable (s32) that is 0 when it can fire: it fired when that turns non-zero
    unsigned gun_pick;      // the gun's variable (u32) holding the enemy it picked (for the trace)
};
// (A shot spawned in the item update isn't in the live list, active_mobies, that tick (rebuilt by L00 0x2657B8; shots
// may never be in it, 1.2.502's red marker never showed): a shot is taken up at its first update, and followed by its
// own moby (class, not deleted, its life counting down).)
constexpr G1KeptShot k_g1_kept_shots[] = {
    {G1_ITEM_DEVASTATOR, G1_CLASS_DEVASTATOR_MISSILE, G1_DEVASTATOR_MISSILE_TARGET, G1_DEVASTATOR_MISSILE_LIFE, true,
     G1_DEVASTATOR_COOLDOWN, G1_DEVASTATOR_LOCK},
};
// A launched shot turned to the crosshair (owner 1.2.549): the weapons whose shot is a moby he steers in its own view
// (hero OMNI_HERO_STEERED_SHOT), flying along its own turn's angles, which the game launches level in third person. The
// Visibomb Gun: the gun (0x2B4340) launches (0x2B6BC8) with the item yaw (hero +0x688) and pitch 0 (the gun's own pitch
// only with hero +0x22C8 1), into the missile's yaw (moby +0x48) and pitch (+0x44, the up angle negated), and enters the
// steering state (29, 0x2B6CF4); the missile (0x2B7430) flies along them, the player turning them (pitch within +-89.8
// degrees). In the aim camera (crosshair aim) the mod turns the new shot to the crosshair's yaw and pitch on its launch
// tick, right after the items' update (lock_cam aim_end), and its camera with it: that starts level and tilts only a
// twentieth of the way a tick to the missile's pitch (0x2ECAF8), its yaw on a spring, so a shot fired up, down or to the
// side showed a view still turning for a second (1.2.576). A new weapon is a new line.
constexpr int G1_CLASS_VISIBOMB_MISSILE = 0xAC;
struct G1LaunchedShot {
    int item;        // the weapon
    int shot_class;  // its shot's moby class
    int steer_state; // the hero state the launch enters (steering the shot): it is launched on the tick he enters it
    unsigned camera; // in the shot's variables: its own camera, an orbit camera sitting on it (memory.h OMNI_ORBIT_*)
    unsigned left;   // ...s32: ticks it still flies, below 0 once it has gone off
};
constexpr G1LaunchedShot k_g1_launched_shots[] = {
    {G1_ITEM_VISIBOMB, G1_CLASS_VISIBOMB_MISSILE, 29, 0x14, 0x10},  // the Visibomb Gun (its camera: L00 0x2B6CF8)
};
// The launched-shot line of a weapon, or null.
inline const G1LaunchedShot* g1_launched_shot(int item) {
    return g1_line_for(k_g1_launched_shots, item);
}
// The line of the launched shot he steers in this hero state, seen in the shot's own view, or null.
constexpr const G1LaunchedShot* g1_steered_shot(int state) {
    for (const G1LaunchedShot& l : k_g1_launched_shots) {
        if (l.steer_state == state) {
            return &l;
        }
    }
    return nullptr;
}
constexpr bool g1_steers_shot(int state) { return g1_steered_shot(state) != nullptr; }

// ---- A weapon that strikes only round him, level, wherever the crosshair points (owner 1.2.552) ----
// Its hit spheres as the game makes them, in his own frame: each centred `ahead` from his place along his facing (and
// `side` degrees to each side of it), `radius` round. Its crosshair turns red only on an enemy whose bounding sphere
// touches one (lock_cam `in_hit_area`): pointed up at what the strike can't reach, never. Its reach column is the
// furthest the spheres reach from his middle (the crosshair's line is looked along that far). A new weapon is a new
// line.
struct G1HitArea {
    int item;      // the weapon
    float ahead;   // each sphere's centre this far from his place
    float radius;  // ...and this round
    float side;    // degrees to each side of his facing for the side spheres (0: straight ahead only)
    float look;    // how far from his middle the crosshair's line looks for what it is on (the spheres then decide; the
                   // weapon's own reach is too short for a line seen from the camera, 1.2.556)
    float feet_low;   // an enemy counts while its feet (its place) are at least this high over his feet (a step down)...
    float feet_high;  // ...and at most this high (the spheres' top), and its body reaches a sphere on the flat (1.2.557:
                      // its bounding sphere's height reached into the spheres from floating enemies)
};
constexpr G1HitArea k_g1_hit_areas[] = {
    {G1_ITEM_WALLOPER, 0.8f, 0.8f, 50.0f, 4.0f, -1.0f, 1.35f},  // the Walloper's punch: 4 ticks of three spheres, 0.55 over his feet (0x21C1A4..0x21C3B4, read 1.2.548)
};
// The hit-area line of a weapon, or null.
inline const G1HitArea* g1_hit_area(int item) {
    return g1_line_for(k_g1_hit_areas, item);
}

// The kept-shot line of a weapon, or null.
inline const G1KeptShot* g1_kept_shot(int item) {
    return g1_line_for(k_g1_kept_shots, item);
}

// The R.Y.N.O.'s two target picks (RynoUpdate L00 0x2CDAB8; both are FindBestTargetMoby 0x2CD7B0, the hook
// Weapon_Ryno_PickTarget, from the camera's angles). The aim target, which gets the green marker and missile 1
// (0x2CDB94, each tick while ready): from the muzzle, enemies drawn last frame (OMNI_MOBY_DRAWN), within
// G1_RYNO_AIM_ANGLE across and up/down of the view and G1_RYNO_AIM_REACH. Each later missile's (0x2CE27C, after each
// shot): from the R.Y.N.O.'s place, any way (pi), within G1_RYNO_SALVO_REACH, drawn or not, not one in the salvo's
// list. Both: the best by distance x (1 + yaw gap^2 x pitch gap^2) (within 5: distance / 5), with a clear line.
constexpr float G1_RYNO_AIM_ANGLE = 0x1.b2ba8p+0f;  // 1.698 radians (97 degrees) each way (word 0x3FD95D40)
constexpr float G1_RYNO_AIM_REACH = 80.0f;
constexpr float G1_RYNO_SALVO_REACH = 100.0f;
constexpr int G1_RYNO_SALVO_SIZE = 7;               // missiles a salvo, and its list's length
constexpr unsigned G1_RYNO_TARGET = 0x00;           // in its variables: u32, the aim target's moby, 0 none
constexpr unsigned G1_RYNO_SHOTS = 0x04;            // u8: missiles fired this salvo
constexpr unsigned G1_RYNO_SALVO_LIST = 0x18;       // u32 x G1_RYNO_SALVO_SIZE: the salvo's targets so far
constexpr unsigned G1_RYNO_AIM_HEIGHT = 0x0C;       // f32: the aim target's aim height (its marker sits that far up)
// Its states (moby +0x20, RynoUpdate's switch at 0x2CDD24): 2 and 3 ready (the aim pick runs, the green marker
// shows), G1_RYNO_STATE_SALVO firing (a missile each 9 ticks, no marker), then G1_RYNO_STATE_RELOAD for 60 ticks
// (0x2CE1B8, its timer +0x06; no marker), then 2 again. During the salvo +0x00 is the next missile's target; in the
// wait it is the pick made after the last shot, for no missile.
constexpr int G1_RYNO_STATE_SALVO = 4;
constexpr int G1_RYNO_STATE_RELOAD = 5;

// "Ready to fire" (owner 2026-12-19, 1.2.505; lock_cam::ready): while a weapon can't fire, it gets no green marker. Its
// crosshair doesn't ask it (owner: red while reloading since 1.2.547, and out of ammo since 1.2.548). Ready = loaded (the ammo rule) and its line here, the checks its own update makes
// before firing (a weapon with no line: loaded is enough). A new weapon is a new line.
// The Blaster's wait between shots (vars +0x00, 6 ticks, L00 0x2B6104 / 0x2B613C) is left out: a wait under a quarter
// second isn't counted (owner: no blinking while holding fire).
constexpr int G1_READY_OUT_TICKS = 22;  // NTSC ticks after it comes out before the guns fire (hero +0x10B0; 0x2B37E4, 0x2DC59C)
struct G1Ready {
    int item;           // the weapon (G1_ITEM_*)
    int wait;           // where in the gun's variables its wait counts down (s32, fires at 0; its update takes the
                        // tick's 1 off before it checks: Devastator 0x2B34A0, Suck Cannon 0x2DC284); -1 none
    unsigned states;    // the gun's moby states it fires from (bit per state, moby +0x20); 0 any
    bool out_ticks;     // not until G1_READY_OUT_TICKS after it comes out
    bool use_lock;      // not while the hero's item use is locked (OMNI_HERO_ITEM_USE_LOCKED)
    unsigned launch = 0;  // the gun's moby states after the fire press until its shot leaves (bit per state; 0: it
                          // leaves on the ready tick itself): not ready then, so no marker; its shot takes the enemy
                          // marked on its last ready tick (lock_cam's launch_mark; owner 1.2.546)
};
constexpr G1Ready k_g1_ready[] = {
    // item              wait                                    states                                             out    lock   launch
    {G1_ITEM_DEVASTATOR,  static_cast<int>(G1_DEVASTATOR_COOLDOWN), 0,                                                true,  true},   // 0x2B37CC
    // The Suck Cannon: the press moves it from holding to firing (0x2DC284); the next tick's update fires (0x2DC69C).
    {G1_ITEM_SUCK_CANNON, static_cast<int>(G1_SUCK_CANNON_WAIT),    1u << G1_SUCK_CANNON_HOLDING,                     true,  true,
     1u << G1_SUCK_CANNON_FIRING},   // 0x2DC540
    {G1_ITEM_RYNO,        -1,                                       (1u << 2) | (1u << 3),                            false, false},  // 0x2CDD24
};
// The ready line of a weapon, or null.
inline const G1Ready* g1_ready(int item) {
    return g1_line_for(k_g1_ready, item);
}
// How a DualSense's trigger feels with a weapon in his hand (triggers.cpp, 1.2.730), on the trigger that shoots:
// `loaded` while it has something to fire (the ammo rule, lock_cam::has_ammo), `empty` while it hasn't. Click for what is
// fired, the gloves and gadgets too; Stiff for what is held down (owner, 1.2.735). A weapon with no line: G1_TRIGGER_FEEL_ANY.
struct G1TriggerFeel {
    int item;  // the weapon (G1_ITEM_*)
    trigger_feel::Feel loaded;
    trigger_feel::Feel empty = trigger_feel::Feel::Stiff;
};
constexpr G1TriggerFeel G1_TRIGGER_FEEL_ANY = {-1, trigger_feel::Feel::Click};
constexpr G1TriggerFeel k_g1_trigger_feels[] = {
    // Held down: they work for as long as Fire is held. (So does the Blaster, but it is a Click: owner.)
    {G1_ITEM_PYROCITOR,   trigger_feel::Feel::Stiff},
    {G1_ITEM_TESLA_CLAW,  trigger_feel::Feel::Stiff},
    {G1_ITEM_MORPH_O_RAY, trigger_feel::Feel::Stiff},
    // The Suck Cannon: holding an enemy, it shoots; with none ("empty"), it pulls them in while Fire is held.
    {G1_ITEM_SUCK_CANNON, trigger_feel::Feel::Click, trigger_feel::Feel::Stiff},
};
constexpr const G1TriggerFeel& g1_trigger_feel(int item) {
    const G1TriggerFeel* line = g1_line_for(k_g1_trigger_feels, item);
    return line != nullptr ? *line : G1_TRIGGER_FEEL_ANY;
}
// Its green marker (0x2CDCA4): picture G1_RETICLE_RYNO, sized |G1_MARKER_SIZE - G1_MARKER_SHRINK x the distance
// from the camera / G1_RYNO_MARKER_SHRINK_DISTANCE| (the R.Y.N.O.'s own distance, not the other markers' 50).
constexpr float G1_RYNO_MARKER_SHRINK_DISTANCE = 150.0f;
// The lock-on cone (lock_cam::cone_enemies): a wall hit this close before an enemy's aim point is its own floor or
// skin, not a wall between (the mod's own number).
constexpr float G1_CONE_WALL_SLACK = 1.0f;
// A queued marker's side (the reticle drawer, 0x1EDFB8 into 0x1FAC70): 40 x its scale, in the game's picture's
// pixels (448 down), centred on its point.
constexpr float G1_RETICLE_SIDE = 40.0f;
// ...shown upside down from its texture-pack file: the Blaster's file has its three notches at 2, 6 and 10 o'clock,
// the game shows them at 12, 4 and 8 (owner's picture, 1.2.480). Every reticle file is the same left and right, so
// upside down and half a turn look alike.
constexpr bool G1_RETICLE_UPSIDE_DOWN = true;
// The reticle queue (addresses.h reticle_queue; filled by EffectQueue_Add 0x1EE2E0, drawn and emptied by 0x1EE3C0,
// at most G1_RETICLE_QUEUE_MOST): entries of G1_RETICLE_ENTRY bytes, their count at G1_RETICLE_COUNT. An entry: its
// point in the level +0x00 (f32 x3), scale +0x10, colour +0x14, picture +0x18, turn +0x1C (radians: 0x1FAC70's
// angle), placed +0x24 (s16; 0: a crosshair, on the screen, not at a point).
constexpr int G1_RETICLE_QUEUE_MOST = 3;
constexpr unsigned G1_RETICLE_ENTRY = 0x30;
constexpr unsigned G1_RETICLE_COUNT = 0xC0;
constexpr unsigned G1_RETICLE_POINT = 0x00;
constexpr unsigned G1_RETICLE_SCALE = 0x10;
constexpr unsigned G1_RETICLE_COLOUR = 0x14;
constexpr unsigned G1_RETICLE_PICTURE = 0x18;
constexpr unsigned G1_RETICLE_TURN = 0x1C;
constexpr unsigned G1_RETICLE_OWNER = 0x20;   // u32: the moby it belongs to (the weapon in hand)
constexpr unsigned G1_RETICLE_PLACED = 0x24;
constexpr unsigned G1_RETICLE_POINT_W = 0x0C;  // f32: the point's fourth number
// The entry's last three fields, always written the same way (what each is for isn't known):
constexpr unsigned G1_RETICLE_REST_A = 0x26;   // s16: 0
constexpr unsigned G1_RETICLE_REST_B = 0x28;   // f32: a quarter turn
constexpr unsigned G1_RETICLE_REST_C = 0x2C;   // s32: 2
constexpr float G1_RETICLE_REST_B_VALUE = 1.5707964f;
constexpr int G1_RETICLE_REST_C_VALUE = 2;

// The Swingshot's targets, one line each (swingshot.cpp). The game looks for them each tick the Swingshot is
// in hand (its item input, case 12, L00 0x228C78): swing targets at 0x222668 (pick: hero +0x990), grapple
// targets at 0x2228E0 (pick: hero +0x964, +0x968 set once its line is clear). In first person (hero state 1
// or 30) the Swingshot's update queues the green marker (0x2C7540..0x2C7638) on the grapple pick if +0x968 is
// set, else on the swing pick: so the lines below are in that order.
// Each search walks the level's mobys of its class and skips one whose flag 0x0001 (moby +0x34) is set, whose
// own variables' first word says it is off (a grapple target counts while it is 0, a swing target while it
// isn't), or whose box (variables +0x1C, -1 none; the box test 0x2609D8) has him inside. The scorer
// (0x20DD48), in first person: out of reach when the 3D distance from his place (hero +0x80) is over its reach
// (variables +0x20 when not 0, else the line's); its yaw and pitch from the game camera's eye (gCameraLvl
// +0x140) each within G1_SWINGSHOT_CONE of the camera's yaw (+0x158) and minus its pitch (+0x154); score =
// distance x (1 + yaw gap + pitch gap). +10 when its byte +0x31 is 0 (0x222A74); +7 for classes 500..540
// (0x25F410: never a Swingshot target). The lowest score under 1e8 wins.
struct G1SwingTarget {
    const char* name;
    int oclass;
    bool on_when_set;      // its variables' first word: it counts while set (true) or while 0 (false)
    float reach;           // its default reach (its variables' +0x20 when not 0)
    float nearest_across;  // closer than this across (flat) from him: not counted (0: no limit)
    float below_most;      // further than this below his place: not counted (0: no limit)
    bool clear_line;       // its pick counts only with no level on the line from his place (+0.5 up) to it
};
inline constexpr G1SwingTarget k_g1_swing_targets[] = {
    {"grapple target", 758, false, 30.0f, 4.0f, 0.0f, true},   // 0x2228E0: reach 0x222A18, 4 across 0x222A58, line 0x222B2C
    {"swing target",   803, true,  16.0f, 0.0f, 3.0f, false},  // 0x222668: reach 0x2227C8, 3 below 0x222700
};
constexpr std::uint16_t G1_MOBY_FLAG_NO_SWING = 0x0001;  // moby +0x34: the Swingshot's searches skip it
constexpr unsigned G1_SWING_TARGET_RANK = 0x31;           // moby u8: 0 = its score + G1_SWINGSHOT_RANK_PENALTY
constexpr unsigned G1_SWING_TARGET_BOX = 0x1C;            // its variables: s32, its box (cuboids), -1 none
constexpr unsigned G1_SWING_TARGET_REACH = 0x20;          // its variables: f32, its own reach (0: the default)
constexpr float G1_SWINGSHOT_CONE = 0.0872665f;           // 5 degrees: the first-person cone (0x2229E8, 0x2227A8)
constexpr float G1_SWINGSHOT_RANK_PENALTY = 10.0f;
constexpr float G1_SWINGSHOT_NO_SCORE = 1e8f;             // the searches' starting best
// Its green marker on the pick, as the first-person view queues it (0x2C75F4, 0x2C7638): its crosshair's picture,
// on the target's place (no aim height), this size, this green.
constexpr float G1_SWINGSHOT_MARKER_SIZE = 0.5f;
constexpr std::uint32_t G1_COLOUR_SWINGSHOT_MARKER = 0xFF00FF00u;

// The green markers' looks, one line per G1Marker (lock_cam's weapon_marker draws every one). Every marker shows
// its weapon's crosshair picture (g1_crosshair), turned only with G1_MARK_SPINS.
struct G1MarkerLook {
    bool by_distance;      // sized |G1_MARKER_SIZE - G1_MARKER_SHRINK x distance from the camera / ..DISTANCE|
    float size;            // ...else this size
    bool at_aim_height;    // raised by the target's aim height (else on its place)
    std::uint32_t colour;
    bool homes;            // what it marks is what a homing weapon may home on (lock_cam's s_marked)
};
inline constexpr G1MarkerLook k_g1_marker_looks[] = {
    {true,  0.0f,                     true,  G1_COLOUR_MARKER_GREEN,     true},   // G1_MARKER_HOMING
    {false, G1_SWINGSHOT_MARKER_SIZE, false, G1_COLOUR_SWINGSHOT_MARKER, false},  // G1_MARKER_SWING
};
// Whether a queued picture's colour is a green marker's (the game's own markers use the homing look's green).
constexpr bool g1_green_marker(std::uint32_t colour) {
    for (const G1MarkerLook& look : k_g1_marker_looks) {
        if (look.colour == colour) {
            return true;
        }
    }
    return false;
}
// The level's boxes (the disc's `cuboids`): 0x80 each, place at +0x30, three rows at +0x40; a point is inside
// when (point - place) times the rows is within -1..1 on each.
constexpr unsigned G1_CUBOID_SIZE = 0x80;
constexpr unsigned G1_CUBOID_PLACE = 0x30;
constexpr unsigned G1_CUBOID_ROWS = 0x40;

// What the weapons may aim at, and what is an enemy (moby flags +0x34, class category +0x46):
// - Aim target: flag 0x1000. Enemies have it, and so do crates. The Devastator's lock-on
//   (L00 0x2B35A8) and the Suck Cannon's crosshair test only this.
// - Enemy: as the R.Y.N.O.'s lock-on picks one (FindBestTargetMoby, L00 0x2CD830-0x2CD8EC): flag
//   0x20 (it has a target record: its variables' first word), the record's first float not below 0,
//   flag 0x1000, and its class's category 5 (the Glove of Doom's agents look for the same).
// - Dead or deleted: its state +0x20 has the high bit.
constexpr std::uint16_t G1_MOBY_FLAG_TARGET_RECORD = 0x0020;
constexpr std::uint16_t G1_MOBY_FLAG_AIM_TARGET = 0x1000;
constexpr int G1_CLASS_KIND_ENEMY = 5;
constexpr std::uint8_t G1_MOBY_STATE_DEAD = 0x80;
constexpr std::uint8_t G1_MOBY_STATE_DELETING = 0xFD;  // being taken out of the level
constexpr std::uint8_t G1_MOBY_STATE_DELETED = 0xFE;
// The mod's aiming rule (AGENTS.md section 10, the owner's choice): with nothing on the crosshair's
// line the guns fire at the point this far out, and the strafe + Square throw at the point the wrench
// flies to. These are where shots go, not how far they reach: they don't change with the reaches.
constexpr float OMNI_AIM_DISTANCE_GUN = 80.0f;
constexpr float OMNI_AIM_DISTANCE_WRENCH = 8.0f;

// clang-format off
inline constexpr G1Weapon k_g1_weapons[] = {
    // name            item                class  crosshair              colour               aim               marks                                                     red    reach  gold   demo  (looks for, marker: when not enemies, homing)
    {"Wrench",         G1_ITEM_WRENCH,     0x47,  G1_RETICLE_WRENCH,     G1_COLOUR_WRENCH,    G1_AIM_LEVEL,     G1_MARK_NO_AMMO | G1_MARK_PLAYER_CONE,                    true,  8.4f,  0.0f,  G1_DEMO_NONE},
    {"Suck Cannon",    G1_ITEM_SUCK_CANNON, 0x351, G1_RETICLE_SUCK_CANNON, G1_COLOUR_RED,      G1_AIM_CROSSHAIR, G1_MARK_CROSSHAIR_TARGET | G1_MARK_TARGET_MARKER | G1_MARK_AMMO_HELD | G1_MARK_HAS_GOLD | G1_MARK_TARGETS_ANY | G1_MARK_PLAYER_CONE, true,  60.0f, 0.0f,  G1_DEMO_NONE, G1_LOOKS_FOR_ENEMIES, G1_MARKER_HOMING, 0.0f, 0.0f, G1_OUTSIDE_FACING},
    {"Bomb Glove",     G1_ITEM_BOMB_GLOVE, 0xC0,  G1_CROSSHAIR_NONE,     0,                   G1_AIM_LEVEL,     G1_MARK_THROW_SOUND | G1_MARK_HAS_GOLD | G1_MARK_GLOVE_RELEASE | G1_MARK_AIMS_WITH_LOOK | G1_MARK_PICKS_ENEMY | G1_MARK_GLOVE_FIRE,                true,  8.5f,  11.0f, G1_DEMO_NONE, G1_LOOKS_FOR_OWN_LOCK},
    {"Devastator",     G1_ITEM_DEVASTATOR, 0x9D,  G1_RETICLE_DEVASTATOR, G1_COLOUR_DARK_RED,  G1_AIM_CROSSHAIR, G1_MARK_LOCKS_ON|G1_MARK_CROSSHAIR_TARGET | G1_MARK_HAS_GOLD | G1_MARK_TARGETS_ANY | G1_MARK_PLAYER_CONE, true,  70.0f, 0.0f,  G1_DEMO_NONE, G1_LOOKS_FOR_ENEMIES, G1_MARKER_HOMING, 0.0f, 0.0f},
    {"Swingshot",      G1_ITEM_SWINGSHOT,  0xD0,  G1_RETICLE_SWINGSHOT,  G1_COLOUR_SWINGSHOT, G1_AIM_LEVEL,     G1_MARK_NO_AMMO,                                          true,  30.0f, 0.0f,  G1_DEMO_NONE, G1_LOOKS_FOR_SWING_POINTS, G1_MARKER_SWING},
    {"Visibomb Gun",   G1_ITEM_VISIBOMB,   0xA3,  G1_CROSSHAIR_FALLBACK,0,                   G1_AIM_CROSSHAIR, 0,                                                        true,  0.0f,  0.0f,  G1_DEMO_NONE},
    {"Taunter",        G1_ITEM_TAUNTER,    0xAF,  G1_CROSSHAIR_FALLBACK,0,                   G1_AIM_LEVEL,     G1_MARK_NO_AMMO,                                          true,  30.0f, 0.0f,  G1_DEMO_NONE},
    {"Blaster",        G1_ITEM_BLASTER,    0xA8,  G1_RETICLE_BLASTER,    G1_COLOUR_RED,       G1_AIM_CROSSHAIR, G1_MARK_CROSSHAIR_TARGET | G1_MARK_HAS_GOLD | G1_MARK_TARGETS_ANY | G1_MARK_PLAYER_CONE, true,  23.3f, 30.0f, G1_DEMO_BLASTER_SPIN, G1_LOOKS_FOR_ENEMIES, G1_MARKER_HOMING, 0.0f, 0.0f},
    {"Pyrocitor",      G1_ITEM_PYROCITOR,  0xB0,  G1_CROSSHAIR_FALLBACK,0,                   G1_AIM_CROSSHAIR, G1_MARK_AIM_FORWARD | G1_MARK_HAS_GOLD,                                      true,  12.0f, 16.0f, G1_DEMO_NONE},
    {"Mine Glove",     G1_ITEM_MINE_GLOVE, 0xBE,  G1_CROSSHAIR_NONE,     0,                   G1_AIM_LEVEL,     G1_MARK_THROW_SOUND | G1_MARK_HAS_GOLD | G1_MARK_GLOVE_FIRE | G1_MARK_GLOVE_RELEASE | G1_MARK_AIMS_WITH_LOOK,                                      true,  6.0f,  12.0f, G1_DEMO_NONE},
    {"Walloper",       G1_ITEM_WALLOPER,   0xB4,  G1_CROSSHAIR_FALLBACK,0,                   G1_AIM_LEVEL,     G1_MARK_NO_AMMO | G1_MARK_PLAYER_CONE,                    true,  1.6f,  0.0f,  G1_DEMO_NONE, G1_LOOKS_FOR_ENEMIES, G1_MARKER_HOMING, 0.0f, 0.0f},
    {"Tesla Claw",     G1_ITEM_TESLA_CLAW, 0xB1,  G1_CROSSHAIR_FALLBACK,0,                   G1_AIM_CROSSHAIR, G1_MARK_HAS_GOLD,                                                        true,  15.0f, 0.0f,  G1_DEMO_NONE},
    {"Glove of Doom",  G1_ITEM_GLOVE_OF_DOOM, 0xE5,  G1_CROSSHAIR_NONE,     0,                   G1_AIM_LEVEL,     G1_MARK_THROW_SOUND | G1_MARK_HAS_GOLD | G1_MARK_GLOVE_FIRE | G1_MARK_GLOVE_RELEASE,                                      true,  3.5f,  0.0f,  G1_DEMO_NONE},
    {"Morph-o-Ray",    G1_ITEM_MORPH_O_RAY, 0xB9,  G1_CROSSHAIR_FALLBACK,0,                   G1_AIM_CROSSHAIR, G1_MARK_NO_AMMO | G1_MARK_HAS_GOLD,                                          true,  8.0f,  0.0f,  G1_DEMO_MORPH_O_RAY},
    {"Hydrodisplacer", G1_ITEM_HYDRODISPLACER, 0x4E3, G1_CROSSHAIR_NONE,     0,                   G1_AIM_LEVEL,     G1_MARK_NO_AMMO,                                          false, 0.0f,  0.0f,  G1_DEMO_NONE},
    {"R.Y.N.O.",       G1_ITEM_RYNO,       0x1C6, G1_RETICLE_RYNO,       G1_COLOUR_RED,       G1_AIM_CROSSHAIR, 0,                                                        true,  80.0f, 0.0f,  G1_DEMO_RYNO, G1_LOOKS_FOR_ENEMIES, G1_MARKER_HOMING, 30.0f, 30.0f},
    {"Drone Device",   G1_ITEM_DRONE_DEVICE, 0x1E3, G1_CROSSHAIR_NONE,     0,                   G1_AIM_LEVEL,     G1_MARK_GLOVE_FIRE,                                       true,  4.0f,  0.0f,  G1_DEMO_NONE},
    {"Decoy Glove",    G1_ITEM_DECOY_GLOVE, 0x232, G1_CROSSHAIR_NONE,     0,                   G1_AIM_LEVEL,     G1_MARK_THROW_SOUND | G1_MARK_HAS_GOLD | G1_MARK_GLOVE_FIRE | G1_MARK_GLOVE_RELEASE | G1_MARK_AIMS_WITH_LOOK,                                      true,  3.5f,  0.0f,  G1_DEMO_NONE},
};
// clang-format on

// REACH NOTES (L00 = level 00's program, PAL; "gold" = the item's gold flag, weapon_gold)
//   Wrench: the throw starts at 23 a second (launch_hero_wrench 0x218068) and slows by 170 x t
//     (WrenchUpdate 0x2AA464), so it stops 7.98 out after 0.52 s and comes back; its hit sphere is
//     0.4, so 8.4. (A swing's hit sphere is 0.35 on the wrench's head; its reach depends on the
//     animation.)
//   Suck Cannon: pulls enemies in from 15, in a 12 degree cone (0x2DB8F8). Its first-person green
//     crosshair looks 50 along its line (0x2DC380); a fired enemy is removed 60 from him.
//   Bomb Glove: lands 8.5 ahead (aimed: 11 gold); picks enemies up to 15 away to throw at.
//   Devastator: the missile explodes 70 from him, level distance (0x2B1018, checked 0x2B2078); its
//     lock-on is a 70 ray from the camera (0x2B352C).
//   Swingshot: grapple targets within 30 (0x2228E0), swing targets within 16 (0x222668); a target
//     may set its own limit.
//   Visibomb Gun: a steered missile living 50 s, ending at the level's bounds: no fixed reach.
//   Aim (read 1.2.549; how each takes its way, for the aim column): the Pyrocitor, Morph-o-Ray (0x2BDD7C, its yaw and
//     pitch into its pick 0x2BD6B8) and Tesla Claw (its beam with no target, 0x2BA03C) along his rows (hero +0x640);
//     the Visibomb Gun launches level (k_g1_launched_shots); the Taunter has no way of its own: it lures enemies
//     within 30 in a 55 degree fan round his facing, at any height (0x2B7EC0); the Walloper punches level.
//   Taunter: draws enemies within 30.
//   Blaster: the shot flies 40 a second (0x2CCAB4) for 35/60 s (0x2CC4E4): 23.3; gold lives 10/60
//     s longer (45/60 s): 30. Its auto-aim picks a target within 20, in a 9 degree cone (0x2B5998).
//   Pyrocitor: flame 12 long (0x2B8F6C), 4 more gold; walls cut it short.
//   Mine Glove: lobbed 4 ahead, aimed 6, gold aimed 12; the mine chases enemies within 4 (8 gold).
//   Walloper: a punch (hero state 32, entered on the press, item input 0x22918C): for 4 ticks, three hit spheres of
//     0.8 centred 0.8 from him at 0.55 up, straight ahead and 50 degrees to each side (0x21C1A4..0x21C3B4): 1.6 from
//     his middle, level (read 1.2.548; k_g1_hit_areas, 1.2.552).
//   Tesla Claw: the first target within 15, the chain within 15 in all (0x2BA7C8).
//   Glove of Doom: the pod lands 2.5 out, aimed 3.5; how far its agents look for enemies is not
//     found.
//   Morph-o-Ray: 8, in a 10 degree cone (0x2BD720).
//   Hydrodisplacer: works only on its pad.
//   R.Y.N.O.: missiles ease up to 20 a second and live 250/60 s, about 80 of flight (0x2CE4A4); its
//     lock-on markers look 80 out (0x2CDBB4), and firing hands targets out within 100 (0x2CE2A0).
//   Drone Device: the drones go for enemies within 4 of him.
//   Decoy Glove: lands 2.5 out, aimed 3.5; how far it lures enemies is in their own code.

// The gadgets that work only at their own pad (Activate, activate.cpp): standing on it with the gadget in hand, the Fire
// button uses it. A new one is a new line.
//   Trespasser: its lock's pad starts the puzzle when the gadget answers Fire (tresspasser_pad_update, L02 0x2D9F08).
//   Hydrodisplacer: its own update starts it on Fire there (L00 0x2E0E50).
constexpr int G1_CLASS_TRESPASSER_PAD = 615;
constexpr int G1_CLASS_HYDRODISPLACER_PAD = 341;
struct G1SpotItem {
    int item;       // the gadget (G1_ITEM_*)
    int pad_class;  // the moby class of the pad it works on
};
constexpr G1SpotItem k_g1_spot_items[] = {
    {G1_ITEM_TRESPASSER,     G1_CLASS_TRESPASSER_PAD},
    {G1_ITEM_HYDRODISPLACER, G1_CLASS_HYDRODISPLACER_PAD},
};
// The pad line of an item, or null.
constexpr const G1SpotItem* g1_spot_item(int item) {
    return g1_line_for(k_g1_spot_items, item);
}

// The weapon whose item has this class, or null.
constexpr const G1Weapon* g1_weapon_by_class(int oclass) {
    for (const G1Weapon& w : k_g1_weapons) {
        if (w.oclass == oclass) {
            return &w;
        }
    }
    return nullptr;
}

// The weapon with this item id, or null.
constexpr const G1Weapon* g1_weapon_by_item(int item) {
    return g1_line_for(k_g1_weapons, item);
}

// The crosshair an item shows in the strafe mode, and its colour: its line's, or the default (w null:
// an item with no line); a fallback line's, those of the weapon the setting names (`fallback`: its item, or
// G1_FALLBACK_OFF: none). Asked through crosshair::picture and crosshair::colour_of, which know the setting.
constexpr const G1Weapon* g1_crosshair_line(const G1Weapon* w, int fallback) {
    return w != nullptr && w->crosshair == G1_CROSSHAIR_FALLBACK ? g1_weapon_by_item(fallback) : w;
}
constexpr int g1_crosshair(const G1Weapon* w, int fallback) {
    const G1Weapon* line = g1_crosshair_line(w, fallback);
    return line != nullptr && line->crosshair != 0 ? line->crosshair : G1_CROSSHAIR_DEFAULT;
}
constexpr std::uint32_t g1_crosshair_colour(const G1Weapon* w, int fallback) {
    const G1Weapon* line = g1_crosshair_line(w, fallback);
    return line != nullptr && line->crosshair != 0 && line->colour != 0 ? line->colour : G1_COLOUR_DEFAULT;
}

// Whether the weapon (null: none) has this exception (G1_MARK_*).
constexpr bool g1_marked(const G1Weapon* w, unsigned mark) {
    return w != nullptr && (w->marks & mark) != 0;
}

// What its crosshair looks for (an item with no line: enemies).
constexpr G1LooksFor g1_looks_for(const G1Weapon* w) {
    return w != nullptr ? w->looks_for : G1_LOOKS_FOR_ENEMIES;
}

// How its green marker looks (an item with no line: the homing weapons').
constexpr const G1MarkerLook& g1_marker_look(const G1Weapon* w) {
    return k_g1_marker_looks[w != nullptr ? w->marker : G1_MARKER_HOMING];
}

// Its lock-on cone round the crosshair's line, radians from the screen's middle (0: the line alone): its
// controller's when `controller`.
constexpr float g1_cone(const G1Weapon* w, bool controller) {
    return w != nullptr ? (controller ? w->pad_cone : w->cone) * OMNI_RAD_PER_DEG : 0.0f;
}

// How it targets outside strafing (an item with no line: the game's own).
constexpr G1Outside g1_outside(const G1Weapon* w) {
    return w != nullptr ? w->outside : G1_OUTSIDE_GAME;
}

// How far the weapon reaches: its gold version's when `gold` (and it differs), or 0 if none.
constexpr float g1_reach(const G1Weapon* w, bool gold) {
    if (w == nullptr) {
        return 0.0f;
    }
    return gold && w->gold_reach > 0.0f ? w->gold_reach : w->reach;
}

}  // namespace omni_controls::rac1

#endif  // OMNI_RAC1_WEAPONS_H
