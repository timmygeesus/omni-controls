# SPDX-License-Identifier: GPL-3.0-or-later
"""Make the release build's manifest from the dev one (openrac-mod.json).

The release build shows players a short list of settings in plain categories (RELEASE below, owner
2026-12-19). One of them, Style (Vanilla / Vanilla Plus / Modern), sets every setting the release
doesn't show: Vanilla turns the whole mod off, Vanilla Plus and Modern take their dev preset's
values. A setting is in the release only when the owner names it: a new dev setting stays hidden.

    python tools/make_release.py openrac-mod.json OUT_DIR

Writes OUT_DIR/openrac-mod.json and OUT_DIR/release_fixed.h. game.cpp's SettingReader asks that
table first when OMNI_RELEASE is defined (CMake: -DOMNI_RELEASE=ON).
"""
import json
import os
import sys

STYLE_KEY = "play_style"
DESCRIPTION = ("Controls between the classic and the modern games. Vanilla Plus: movement, jumps and wrench as "
               "seen in Up Your Arsenal, with snappier controls. Modern: adds a free camera, aiming, crosshairs "
               "and reworked weapons.")
STYLES = ["vanilla", "vanilla_plus", "modern"]  # the table's columns, in this order

# The settings players see, in order; each line: the dev key (or a release-only key standing for
# dev ones, ALIASES) and what the release shows instead of the dev text.
WEAPONS_NOTE = ("The modified weapons keep the original balance; they are reworked for the mouse and "
                "modern shooter aiming. ")
RELEASE = [
    {"key": STYLE_KEY, "section": "Style", "name": "Style", "type": "choice", "default": "modern",
     "choices": [{"value": "vanilla", "name": "Vanilla"}, {"value": "vanilla_plus", "name": "Vanilla Plus"},
                 {"value": "modern", "name": "Modern"}],
     "description": "Vanilla: the original game. Vanilla Plus: movement, jumps and wrench as seen in Up Your "
                    "Arsenal, with snappier controls. Modern: adds a free camera, aiming and crosshairs."},
    {"key": "strafing", "section": "Controls", "name": "Strafe",
     "choices": [{"value": "hold", "name": "Hold"}, {"value": "toggle", "name": "Toggle"}],
     "description": "Hold Strafe to strafe and aim, or press it once to start and again to stop."},
    {"key": "camera_mode", "section": "Camera", "name": "Camera",
     "description": "Classic: the original camera. Modern: a free camera that follows you. Passive: a free "
                    "camera that moves only when you move it."},
    {"key": "camera_speed", "section": "Camera", "name": "Camera speed (%)",
     "description": "How fast the stick turns the camera."},
    {"key": "aim_speed", "section": "Camera", "name": "Aiming speed (%)",
     "description": "How fast the stick turns the camera while aiming."},
    {"key": "camera_side", "section": "Camera", "name": "Aiming view",
     "choices": [{"value": "centred", "name": "Centred"}, {"value": "left_right", "name": "Over the shoulder"}],
     "description": "Where the camera sits while aiming (Modern style)."},
    {"key": "aim_mouse_sensitivity", "section": "Mouse", "name": "Mouse sensitivity (%)",
     "description": "How fast the mouse turns the camera. 0: the mouse doesn't turn it."},
    {"key": "aim_mouse_invert", "section": "Mouse", "name": "Invert mouse",
     "description": "Moving the mouse up looks down."},
    {"key": "lock_camera", "section": "Aiming", "name": "Crosshairs",
     "description": "A crosshair while aiming (Modern style)."},
    {"key": "target_reticles", "section": "Aiming", "name": "Target reticles",
     "description": "The green markers on locked-on enemies. Hidden: lock-on kept, no markers. Off: no lock-on."},
    {"key": "modified_bomb_glove", "section": "Weapons", "name": "Modified Bomb Glove",
     "description": WEAPONS_NOTE + "Throws where you aim, its marker red over an enemy (Modern style)."},
    {"key": "modified_suck_cannon", "section": "Weapons", "name": "Modified Suck Cannon",
     "description": "Fired enemies fly where you aim and burst where they hit."},
    {"key": "ryno_modified", "section": "Weapons", "name": "Modified R.Y.N.O.", "type": "bool",
     "description": "Missiles go only at enemies you can see near the crosshair, each marked first."},
    {"key": "bomb_glove_lock_on", "section": "Weapons", "name": "Bomb Glove lock-on", "type": "bool",
     "description": "The original auto-aim: he turns to a nearby enemy and throws at it."},
]
# Release-only keys standing for dev ones: (release key, dev keys, the dev value is the release one's opposite).
ALIASES = [
    ("ryno_modified", ["ryno_front_targets", "ryno_mark_targets", "ryno_marks_while_firing", "ryno_marker_beep",
                       "ryno_line_of_sight"], False),
    ("bomb_glove_lock_on", ["gloves_no_classic_lock"], True),
]
# Dev settings at a value of the owner's in Vanilla Plus and Modern (Vanilla: the mod off).
FIXED = {"r1_button": "combo", "uya_jump_height": "heli"}
# Parts of a shown setting that take Modern's value in Vanilla Plus too (each works only with its
# shown setting on, the needs table in game.cpp).
MODERN_PARTS = ["suck_cannon_facing_aim", "suck_cannon_pull_aim", "suck_cannon_blast", "suck_cannon_face_camera",
                "suck_cannon_fired_pose", "suck_cannon_spin_speed", "suck_cannon_arc", "suck_cannon_speed",
                "suck_cannon_range_burst", "suck_cannon_direct_hit", "bomb_glove_aim", "crosshair_grow",
                "crosshair_enemy_colour"]
# The camera's own settings: Modern's whenever the Camera isn't Classic, else the Style's.
CAMERA_PARTS = ["camera_pitch_distance", "camera_settle", "camera_follow", "camera_stretch", "camera_framing",
                "camera_floor_follow", "camera_glide_look", "camera_smooth_height", "camera_soft_walls",
                "camera_every_move"]
# Vanilla: every switch off and each choice at the original game's.
VANILLA_CHOICE = {"uya_jump_height": "off", "strafing": "off", "camera_mode": "classic", "camera_side": "centred",
                  "aim_distance": "normal", "target_reticles": "shown", "r1_button": "crouch",
                  "bomb_glove_aim": "floor"}
# Hidden sections fixed off in every style.
OFF_SECTIONS = {"Debug"}
PRESET_NAMES = {"vanilla": ("vanilla", "Vanilla"), "vanilla_plus": ("vanilla_plus", "Vanilla Plus"),
                "modern": ("default", "Modern")}

HOW = {"style": 0, "camera": 1, "shown": 2, "shown_as": 3}


def c_string(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main(src, out_dir):
    with open(src, encoding="utf-8") as f:
        dev = json.load(f)
    dev_settings = {s["key"]: s for s in dev["settings"]}
    presets = {p["id"]: p["values"] for p in dev["presets"]}

    def preset_value(style, s):
        return presets["default" if style == "modern" else "vanilla_plus"].get(s["key"], s.get("default"))

    # Each dev setting's value in each style.
    columns = {}
    for s in dev["settings"]:
        key = s["key"]
        if s["type"] == "bool":
            vanilla = False
        elif s["type"] == "choice":
            if key not in VANILLA_CHOICE:
                sys.exit(f"make_release: choice '{key}' has no Vanilla value (VANILLA_CHOICE)")
            vanilla = VANILLA_CHOICE[key]
        else:
            vanilla = preset_value("vanilla_plus", s)
        plus, modern = preset_value("vanilla_plus", s), preset_value("modern", s)
        if key in MODERN_PARTS:
            plus = modern
        if key in FIXED:
            plus = modern = FIXED[key]
        if s["section"] in OFF_SECTIONS:
            plus = modern = vanilla
        columns[key] = [vanilla, plus, modern]

    alias_of = {}
    for release_key, keys, invert in ALIASES:
        for key in keys:
            alias_of[key] = (release_key, invert)
    for key in MODERN_PARTS + CAMERA_PARTS + list(FIXED) + list(alias_of):
        if key not in dev_settings:
            sys.exit(f"make_release: no setting '{key}' in {src}")

    # The release's settings.
    shown, shown_keys = [], set()
    release_values = {style: {} for style in STYLES}
    for line in RELEASE:
        key = line["key"]
        s = dict(dev_settings.get(key, {}), **line)
        for field in ("multiplayer",):
            s.pop(field, None)
        if key == STYLE_KEY:
            for style in STYLES:
                release_values[style][key] = style
        elif key in dev_settings:
            if key in VANILLA_CHOICE and s["type"] == "choice":
                allowed = {c["value"] for c in s["choices"]}
                for style in STYLES[1:]:
                    if columns[key][STYLES.index(style)] not in allowed:
                        sys.exit(f"make_release: '{key}' preset value isn't one of the release's choices")
            for style in STYLES:
                release_values[style][key] = columns[key][STYLES.index(style)]
            # Vanilla reads none of the shown settings: its preset button leaves a choice the release lacks
            # (Strafe "off") at Vanilla Plus's.
            if s["type"] == "choice" and release_values["vanilla"][key] not in {c["value"] for c in s["choices"]}:
                release_values["vanilla"][key] = release_values["vanilla_plus"][key]
        else:
            dev_keys = [k for k, (rk, _) in alias_of.items() if rk == key]
            if not dev_keys:
                sys.exit(f"make_release: release setting '{key}' stands for no dev setting")
            for style in STYLES:
                value = columns[dev_keys[0]][STYLES.index(style)]
                release_values[style][key] = (not value) if alias_of[dev_keys[0]][1] else value
        if s.get("type") != "choice":
            s.pop("choices", None)
        s["default"] = release_values["modern"][key]
        ordered = {f: s[f] for f in ("key", "name", "type", "default", "min", "max", "section", "description",
                                     "choices") if f in s}
        shown.append(ordered)
        shown_keys.add(key)

    release = dict(dev)
    release["description"] = DESCRIPTION
    release["settings"] = shown
    release["presets"] = [{"id": PRESET_NAMES[style][0], "name": PRESET_NAMES[style][1],
                           "values": release_values[style]} for style in STYLES]

    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, "openrac-mod.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(release, f, indent=2, ensure_ascii=False)
        f.write("\n")

    lines = [
        "// Made by tools/make_release.py from openrac-mod.json: do not edit.",
        "// Every dev setting in the release build: its value in each Style (Vanilla, Vanilla Plus, Modern) and",
        "// where the release reads it (how): 0 the Style's column; 1 Modern's when the Camera isn't Classic, else",
        "// the Style's; 2 the player's own setting; 3 the player's release setting `as` (opposite if `invert`).",
        "// Vanilla always takes column 0.",
        "#pragma once",
        "struct OmniFixedSetting {",
        "    const char* key; int how; int number[3]; const char* text[3]; const char* as; bool invert;",
        "};",
        f"static const char* const k_omni_release_style = {c_string(STYLE_KEY)};",
        "static const char* const k_omni_release_camera = \"camera_mode\";",
        "static const OmniFixedSetting k_omni_release_fixed[] = {",
    ]
    for s in dev["settings"]:
        key, kind, col = s["key"], s["type"], columns[s["key"]]
        if key in shown_keys:
            how, as_key, invert = HOW["shown"], "nullptr", "false"
        elif key in alias_of:
            how, as_key, invert = HOW["shown_as"], c_string(alias_of[key][0]), "true" if alias_of[key][1] else "false"
        else:
            how = HOW["camera"] if key in CAMERA_PARTS else HOW["style"]
            as_key, invert = "nullptr", "false"
        if kind in ("bool", "int"):
            numbers = ", ".join(str(int(v)) for v in col)
            texts = '"", "", ""'
        elif kind in ("choice", "string"):
            numbers = "0, 0, 0"
            texts = ", ".join(c_string(str(v)) for v in col)
        else:
            sys.exit(f"make_release: setting '{key}' has type '{kind}', which the table can't hold")
        lines.append(f"    {{{c_string(key)}, {how}, {{{numbers}}}, {{{texts}}}, {as_key}, {invert}}},")
    lines.append("};")
    with open(os.path.join(out_dir, "release_fixed.h"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")

    print(f"make_release: {len(shown)} settings shown, {len(dev['settings'])} dev settings in the table")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
