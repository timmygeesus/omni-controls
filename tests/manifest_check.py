#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Omni Controls: does openrac-mod.json agree with the code?

    python3 tests/manifest_check.py

Each check below is one function returning a list of problems; the script prints them all and
fails if there are any.
"""
from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
MANIFEST = json.loads((ROOT / "openrac-mod.json").read_text(encoding="utf-8"))
# The settings players don't see (1.2.528): each at its one value (its default, 1.2.530), changed only by the
# developer program.
DEVELOPER = json.loads((ROOT / "developer-settings.json").read_text(encoding="utf-8"))
PLAYER = {s["key"]: s for s in MANIFEST["settings"]}
HIDDEN = {s["key"]: s for s in DEVELOPER["settings"]}
SETTINGS = {**HIDDEN, **PLAYER}
# (*.inc: a part of a .cpp file kept in a file of its own, as game_camera.inc is of game.cpp.)
CODE = "\n".join(p.read_text(encoding="utf-8") for pat in ("*.cpp", "*.inc") for p in sorted((SRC / "rac1").glob(pat)))
GAME = (SRC / "rac1" / "game.cpp").read_text(encoding="utf-8")

# How C++ reads a setting -> the manifest type it must have.
CPP_TO_TYPE = {"bool": "bool", "std::string": "choice", "double": "float", "int": "int"}


def sdk_hook_ids() -> dict[str, str]:
    """Hook point type -> its permanent id, from the SDK's own header."""
    header = next(ROOT.glob(".sdk/*/include/openrac/games/rac1.hpp"), None)
    if header is None:
        return {}
    text = header.read_text()
    return dict(re.findall(r'struct (\w+)\s*\{[^}]*?static constexpr const char\* id = "([^"]+)"', text))


def check_identity() -> list[str]:
    version_h = (SRC / "version.h").read_text()
    problems = []
    for field in ("id", "version"):
        if f'"{MANIFEST[field]}"' not in version_h:
            problems.append(f"{field} {MANIFEST[field]!r} differs from src/version.h")
    return problems


def check_games() -> list[str]:
    addresses = (SRC / "rac1" / "data" / "addresses.h").read_text()
    discs = set(re.findall(r'\{\s*"(\w+)",\s*/\* version \*/', addresses))
    problems = []
    if list(MANIFEST["games"]) != ["rac1"]:
        problems.append(f"games should be rac1 only, not {list(MANIFEST['games'])}")
    if set(MANIFEST["games"].get("rac1", [])) != discs:
        problems.append(f"rac1 discs {MANIFEST['games'].get('rac1')} but addresses.h has {sorted(discs)}")
    return problems


def check_settings() -> list[str]:
    read = {key: CPP_TO_TYPE[kind] for kind, key in re.findall(r'setting<(bool|std::string|double|int)>\("(\w+)"\)', GAME)}
    problems = []
    for key in sorted(set(read) - set(SETTINGS)):
        problems.append(f"the code reads {key!r}, which the manifest lacks")
    for key in sorted(set(SETTINGS) - set(read)):
        problems.append(f"the manifest has {key!r}, which the code never reads")
    for key, kind in read.items():
        if key in SETTINGS and SETTINGS[key]["type"] != kind:
            problems.append(f"{key!r} is {SETTINGS[key]['type']} in the manifest, read as {kind}")
    for key in sorted(set(PLAYER) & set(HIDDEN)):
        problems.append(f"{key!r} is in both openrac-mod.json and developer-settings.json")
    for key, s in SETTINGS.items():
        if not s.get("description"):
            problems.append(f"{key!r} has no description")
        if "default" not in s:
            problems.append(f"{key!r} has no default")
        else:
            problems += value_problems(f"{key!r} default", s, s["default"])
    return problems


def value_problems(what: str, s: dict, value) -> list[str]:
    if s["type"] == "bool" and not isinstance(value, bool):
        return [f"{what} should be true/false"]
    if s["type"] == "choice" and value not in [c["value"] for c in s["choices"]]:
        return [f"{what} = {value!r} is not a choice"]
    if s["type"] == "int" and (not isinstance(value, int) or not s.get("min", value) <= value <= s.get("max", value)):
        return [f"{what} = {value!r} is not a number in its range"]
    return []


def check_fallback_crosshair() -> list[str]:
    # The Fallback crosshair's choices are "off" and each line of k_g1_fallback_choices (data/weapons.h).
    weapons = (SRC / "rac1" / "data" / "weapons.h").read_text(encoding="utf-8")
    table = re.search(r"k_g1_fallback_choices\[\] = \{(.*?)\n\};", weapons, re.S)
    code = ["off"] + re.findall(r'\{"(\w+)"', table.group(1) if table else "")
    choices = [c["value"] for c in SETTINGS["fallback_crosshair"]["choices"]]
    return [] if choices == code else [f"fallback_crosshair choices {choices}, but the code has {code}"]


def check_spin_ways() -> list[str]:
    # "Suck Cannon: fired enemies turn": its choices are the lines of k_spin_ways (suck_cannon.cpp), the first the default.
    source = (SRC / "rac1" / "suck_cannon.cpp").read_text(encoding="utf-8")
    table = re.search(r"k_spin_ways\[\] = \{(.*?)\n\};", source, re.S)
    code = re.findall(r'\{SpinWay::\w+, "(\w+)"', table.group(1) if table else "")
    setting = SETTINGS["suck_cannon_spin_way"]
    choices = [c["value"] for c in setting["choices"]]
    if choices != code:
        return [f"suck_cannon_spin_way choices {choices}, but the code has {code}"]
    return [] if setting["default"] == code[0] else [f"suck_cannon_spin_way default {setting['default']!r}, the code's is {code[0]!r}"]


def check_presets() -> list[str]:
    # None since 1.2.530 (owner: every default is Modern's); a preset brought back may set only player settings.
    problems = []
    for preset in MANIFEST.get("presets", []):
        for key, value in preset["values"].items():
            s = PLAYER.get(key)
            if s is None:
                problems.append(f"preset {preset['id']!r} sets {key!r}, which isn't a player setting")
            else:
                problems += value_problems(f"preset {preset['id']!r}: {key!r}", s, value)
    return problems


def check_hooks() -> list[str]:
    ids = sdk_hook_ids()
    if not ids:
        return ["the SDK header (.sdk/*/include/openrac/games/rac1.hpp) is missing; run tools/fetch_sdk.py"]
    taken = set(re.findall(r"hook<hp::(\w+)>", CODE))
    problems = [f"hook type {t} has no id in the SDK" for t in sorted(taken - set(ids))]
    want = {ids[t] for t in taken if t in ids}
    if set(MANIFEST["hooks"]) != want:
        problems.append(f"manifest hooks {sorted(MANIFEST['hooks'])} but the code takes {sorted(want)}")
    return problems


def check_neighbours() -> list[str]:
    # Mods that change the same movement, or whose feature Omni Controls has built in.
    conflicts = sorted(c["id"] for c in MANIFEST.get("conflicts", []))
    want = ["lock-strafe", "rac1-no-crouch", "rac1-throw-swing", "uya-movement"]
    problems = [] if conflicts == want else [f"conflicts {conflicts}, expected {want}"]
    # It changes speed, jumps, targeting and weapons: the same for everyone in a party (the camera's and the crosshairs'
    # own settings are each player's: "multiplayer": "own").
    if MANIFEST.get("multiplayer") != "gameplay":
        problems.append("multiplayer should be gameplay")
    return problems


CHECKS = [check_identity, check_games, check_settings, check_fallback_crosshair, check_spin_ways, check_presets, check_hooks, check_neighbours]


def main() -> int:
    problems = [p for check in CHECKS for p in check()]
    for p in problems:
        print(p)
    print("manifest:", "FAILED" if problems else "ok")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
