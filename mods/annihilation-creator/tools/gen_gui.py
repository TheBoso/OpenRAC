#!/usr/bin/env python3
"""Writes src/gui_data.inc: where each level of the campaign has the game's own menu functions.

    python tools/gen_gui.py --openrac <OpenRAC checkout> [--check]

A level's program has its own copy of the code the menus are made with, each at its own address; the
decomp's config/levels/functions.tsv says where. --check compares the text with the file and writes
nothing. Standard library only.
"""
from __future__ import annotations

import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TABLE = Path("games/rac3/decomp/config/levels/functions.tsv")
# The campaign's levels: levels.tsv numbers 1 to 36, of which 15 and 25 do not exist.
CAMPAIGN = [n for n in range(1, 37) if n not in (15, 25)]

# What gui.cpp calls them, the decomp's symbol and its name there.
FUNCTIONS = [
    ("FrameBuild", "func_003B9298", "gui_frame_build"),
    ("ContainerCreate", "func_L01_00518D40", "gui_l01_container_create"),
    ("ContainerAdd", "func_003E8630", "gui_container_add"),
    ("TextCreate", "func_003E8FE8", "gui_text_create"),
    ("TextBoxCreate", "func_003E9358", "gui_text_box_create"),
    ("SpriteCreate", "func_003E9138", "gui_sprite_create"),
    ("OutlineCreate", "func_003E9270", "gui_outline_create"),
    ("SlotAssign", "func_003E8348", "gui_slot_assign"),
    ("SlotRelease", "func_L01_00517918", "gui_slot_release"),
    ("SetText", "func_L01_00516FD8", "gui_element_set_text"),
    ("SetColour", "func_L01_005170B8", "gui_element_set_colour"),
    ("SetPosition", "func_L01_00516470", "gui_element_set_position"),
    ("SetSize", "func_L01_00517538", "gui_element_set_size"),
    ("SetFlags", "func_L01_00516AA0", "gui_element_set_flags"),
    ("SetAlignment", "func_L01_00516B90", "its twin of two values: the alignments"),
    ("SetFont", "func_003E7F20", "gui_element_set_font"),
    ("SetTextBoxFlags", "func_L01_00518728", "gui_textbox_set_flags"),
    ("FontSelect", "func_0038E150", "font_select"),
    ("StringWidth", "func_0038E548", "font_string_width"),
    ("Sound", "func_003A5348", "level_sound_play"),
    ("BoltsDismiss", "func_L01_00479200", "hud_bolts_dismiss"),
    ("WeaponDismiss", "func_L01_0047B948", "hud_weapon_dismiss"),
    ("HealthDismiss", "func_L01_0047B3D8", "hud_health_dismiss"),
    ("BoltsResume", "func_L01_00479280", "hud_bolts_resume"),
    ("WeaponResume", "func_L01_0047B990", "hud_weapon_resume"),
    ("HealthResume", "func_L01_0047B420", "hud_health_resume"),
]


def text(openrac: Path) -> str:
    places: dict[str, dict[int, str]] = {}
    wanted = {symbol for _, symbol, _ in FUNCTIONS}
    for line in (openrac / TABLE).read_text(encoding="utf-8").splitlines():
        cells = line.split("\t")
        if cells[0] in wanted:
            places[cells[0]] = {int(k): v for k, v in (each.split(":") for each in cells[6].split(","))}
    out = ["// Made by tools/gen_gui.py. Do not edit.", "// A level, then the address there of:"]
    out += [f"//   {name}: {symbol}, {known}" for name, symbol, known in FUNCTIONS]
    for level in CAMPAIGN:
        out.append(f"{{{level}, {{" + ", ".join("0x" + places[symbol][level] for _, symbol, _ in FUNCTIONS) + "}},")
    return "\n".join(out) + "\n"


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--openrac", type=Path, required=True)
    parser.add_argument("--check", action="store_true")
    args = parser.parse_args()
    made, file = text(args.openrac), ROOT / "src" / "gui_data.inc"
    if args.check:
        if file.read_text(encoding="utf-8") == made:
            return 0
        print(f"{file} is out of date", file=sys.stderr)
        return 1
    file.write_text(made, encoding="utf-8", newline="\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
