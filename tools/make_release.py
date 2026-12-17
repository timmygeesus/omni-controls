# SPDX-License-Identifier: GPL-3.0-or-later
"""Make the release build's manifest from the dev one (openrac-mod.json).

The release build shows players only two sections, Vanilla Plus and Modern; the Vanilla Bug Fixes go
under Vanilla Plus. Every other setting (Weapon Testing, Composite Animation Testing, Experimental
features, Debug) is left out of the launcher and fixed in the code at its Modern value (Debug: off),
through release_fixed.h, which this script writes too. game.cpp's read_options asks that table first
when OMNI_RELEASE is defined (CMake: -DOMNI_RELEASE=ON).

    python tools/make_release.py openrac-mod.json OUT_DIR

Writes OUT_DIR/openrac-mod.json and OUT_DIR/release_fixed.h.
"""
import json
import os
import sys

# Sections players see, in order, and the dev sections folded into each.
SHOWN = [
    ("Vanilla Plus", ["Vanilla Plus", "Vanilla Bug Fixes"]),
    ("Modern", ["Modern"]),
]
# Hidden sections whose settings are fixed off, not at their Modern value.
OFF_SECTIONS = {"Debug"}
# Shown settings whose text points at a hidden one: the release's own words.
TEXT = {
    "r1_sprint": {
        "name": "R1 sprint",
        "description": "Hold R1 while running to run faster (with momentum kept, your jumps carry the extra "
                       "speed). Only with the R1 button set to Pack jump or Combo button. Not while strafing "
                       "or on Magneboots ground.",
    },
    "modified_suck_cannon": {
        "description": "Enemies fired from the Suck Cannon fly where you aim (with crosshair targeting, at the "
                       "enemy your crosshair is on, following it as it moves) and burst where they hit "
                       "something; no homing of the game's own and no bouncing. Off: the Suck Cannon works as "
                       "in the original game.",
    },
}


def c_string(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main(src, out_dir):
    with open(src, encoding="utf-8") as f:
        dev = json.load(f)

    modern = next(p for p in dev["presets"] if p["id"] == "default")["values"]
    known = {s["section"] for s in dev["settings"]}
    for _, parts in SHOWN:
        for part in parts:
            if part not in known:
                sys.exit(f"make_release: no section '{part}' in {src}")

    shown, fixed = [], []
    shown_keys = set()
    for name, parts in SHOWN:
        for s in dev["settings"]:
            if s["section"] in parts:
                s = dict(s, section=name, **TEXT.get(s["key"], {}))
                shown.append(s)
                shown_keys.add(s["key"])
    for s in dev["settings"]:
        if s["key"] in shown_keys:
            continue
        value = modern.get(s["key"], s.get("default"))
        if s["section"] in OFF_SECTIONS:
            value = False if s["type"] == "bool" else value
        fixed.append((s["key"], s["type"], value))

    release = dict(dev)
    release["settings"] = shown
    release["presets"] = [dict(p, values={k: v for k, v in p["values"].items() if k in shown_keys})
                          for p in dev["presets"]]

    os.makedirs(out_dir, exist_ok=True)
    with open(os.path.join(out_dir, "openrac-mod.json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(release, f, indent=2, ensure_ascii=False)
        f.write("\n")

    lines = [
        "// Made by tools/make_release.py from openrac-mod.json: do not edit.",
        "// The settings a release build doesn't show, at their fixed values (Modern's; Debug off).",
        "#pragma once",
        "struct OmniFixedSetting { const char* key; int number; const char* text; };",
        "static const OmniFixedSetting k_omni_release_fixed[] = {",
    ]
    for key, kind, value in fixed:
        if kind == "bool":
            lines.append(f"    {{{c_string(key)}, {1 if value else 0}, \"\"}},")
        elif kind == "int":
            lines.append(f"    {{{c_string(key)}, {int(value)}, \"\"}},")
        elif kind in ("choice", "string"):
            lines.append(f"    {{{c_string(key)}, 0, {c_string(str(value))}}},")
        else:
            sys.exit(f"make_release: setting '{key}' has type '{kind}', which the table can't hold")
    lines.append("};")
    with open(os.path.join(out_dir, "release_fixed.h"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")

    print(f"make_release: {len(shown)} settings shown, {len(fixed)} fixed")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2])
