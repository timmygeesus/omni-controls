# SPDX-License-Identifier: GPL-3.0-or-later
"""Make the settings tables from the manifest and the developer settings.

    python tools/make_settings_table.py MANIFEST DEVELOPER_SETTINGS OUT_DIR

Writes OUT_DIR/settings_table.h:
- k_omni_settings: every setting of MANIFEST, the player's (key, name, section, type, range, default, choices), in the
  manifest's order. settings_menu.cpp builds the in-game tab from it, so a new setting in the manifest is in the tab
  with no code.
- k_omni_hidden: every setting of DEVELOPER_SETTINGS (developer-settings.json), the ones players don't see, with its
  one value (its default; one per Style in 1.2.528-1.2.529). game.cpp's SettingReader gives them that value;
  developer_link.cpp names them on screen.
CMake runs this at configure, and again when either file or this script changes.
"""
import json
import os
import sys

TYPES = {"bool": 0, "int": 1, "choice": 2}


def c_string(text):
    return '"' + str(text).replace("\\", "\\\\").replace('"', '\\"') + '"'


def choices(lines, tag, i, s):
    """A choice setting's value and name arrays; returns (count, values, names)."""
    if s["type"] != "choice":
        return 0, "nullptr", "nullptr"
    lines.append(f"static const char* const k_omni_{tag}_values_{i}[] = {{"
                 + ", ".join(c_string(c["value"]) for c in s["choices"]) + "};")
    lines.append(f"static const char* const k_omni_{tag}_names_{i}[] = {{"
                 + ", ".join(c_string(c.get("name", c["value"])) for c in s["choices"]) + "};")
    return len(s["choices"]), f"k_omni_{tag}_values_{i}", f"k_omni_{tag}_names_{i}"


def main(src, dev_src, out_dir):
    with open(src, encoding="utf-8") as f:
        manifest = json.load(f)
    with open(dev_src, encoding="utf-8") as f:
        developer = json.load(f)
    lines = [
        "// Made by tools/make_settings_table.py from openrac-mod.json and developer-settings.json: do not edit.",
        "#pragma once",
        "struct OmniSettingInfo {",
        "    const char* key; const char* name; const char* section; int type;  // 0 bool, 1 int, 2 choice",
        "    int min; int max; int def;  // int: range and default; bool: def 0/1",
        "    const char* def_text;       // choice: its default value",
        "    int choice_count; const char* const* choice_values; const char* const* choice_names;",
        "};",
        "// A setting players don't see: its one value.",
        "struct OmniHiddenSetting {",
        "    const char* key; const char* name; int type;  // 0 bool, 1 int, 2 choice",
        "    int min; int max;",
        "    int number;            // bool (0/1) and int",
        "    const char* text;      // choice",
        "    int choice_count; const char* const* choice_values; const char* const* choice_names;",
        "    bool start_only;       // counts only from the game's start (developer-settings.json gives why)",
        "};",
    ]
    rows = []
    for i, s in enumerate(manifest["settings"]):
        kind = s["type"]
        if kind not in TYPES:
            sys.exit(f"make_settings_table: setting '{s['key']}' has type '{kind}', which the tab can't show")
        count, values, names = choices(lines, "choice", i, s)
        low = int(s.get("min", 0))
        high = int(s.get("max", 1))
        default = s.get("default")
        number = int(default) if kind in ("bool", "int") else 0
        text = c_string(default) if kind == "choice" else '""'
        rows.append(f"    {{{c_string(s['key'])}, {c_string(s['name'])}, {c_string(s.get('section', 'Settings'))}, "
                    f"{TYPES[kind]}, {low}, {high}, {number}, {text}, {count}, {values}, {names}}},")
    lines.append("static const OmniSettingInfo k_omni_settings[] = {")
    lines += rows
    lines.append("};")

    shown = {s["key"] for s in manifest["settings"]}
    hidden = []
    for i, s in enumerate(developer["settings"]):
        kind = s["type"]
        if kind not in TYPES:
            sys.exit(f"make_settings_table: developer setting '{s['key']}' has type '{kind}'")
        if s["key"] in shown:
            sys.exit(f"make_settings_table: '{s['key']}' is in both the manifest and the developer settings")
        count, values, names = choices(lines, "hidden", i, s)
        value = s["default"]
        number = str(int(value)) if kind != "choice" else "0"
        text = c_string(value) if kind == "choice" else '""'
        hidden.append(f"    {{{c_string(s['key'])}, {c_string(s['name'])}, {TYPES[kind]}, {int(s.get('min', 0))}, "
                      f"{int(s.get('max', 1))}, {number}, {text}, {count}, {values}, {names}, "
                      f"{'true' if s.get('start_only') else 'false'}}},")
    lines.append("static const OmniHiddenSetting k_omni_hidden[] = {")
    lines += hidden
    lines.append("};")

    os.makedirs(out_dir, exist_ok=True)
    path = os.path.join(out_dir, "settings_table.h")
    text = "\n".join(lines) + "\n"
    old = open(path, encoding="utf-8").read() if os.path.exists(path) else None
    if old != text:  # unchanged: left alone, so nothing rebuilds
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    print(f"make_settings_table: {len(rows)} settings, {len(hidden)} developer settings")


if __name__ == "__main__":
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    main(sys.argv[1], sys.argv[2], sys.argv[3])
