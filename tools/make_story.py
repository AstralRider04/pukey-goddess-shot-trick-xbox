# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes title/data/story.pkl, the pictures of the story from level 2 on, in make_event's "EVP1" format: the
second key item and its soul's drawings, the endings' pictures (T_ENDING_020 to _100, drawn on the ending screen) and the
comic panels of the endings' scenes. They are exported from your own copy of the game into assets/agent_story (the
Exporter's --texture of /Game/Bacchus/Art/Prop/Key/T_KEY_I_01_GoldKey, .../Ghost/Texture/T_GHOST_A_00_GoldKey/..., the
Thumbnail folder's T_ENDING_nnn and each EVENT_ENDnn folder's T_EVENT_nnn_nnn).

    python tools/make_story.py
"""
import argparse
import os
import struct
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_event import drawn_box, entry, texture_for  # noqa: E402
from make_battle import G_LOOP, G_SELECT, G_START, find, nine_slice  # noqa: E402
from make_ui import ROOT  # noqa: E402

TEX = os.path.join(ROOT, "assets", "agent_story", "tex")
PANELS = os.path.join(ROOT, "assets", "agent_story", "panels")
ENDINGS = [20, 30, 40, 50, 60, 70, 80, 90, 100]
PANEL_NAMES = ["T_EVENT_010_050", "T_EVENT_030_000", "T_EVENT_030_005", "T_EVENT_030_010", "T_EVENT_030_020", "T_EVENT_030_040",
               "T_EVENT_030_050", "T_EVENT_030_060", "T_EVENT_050_030", "T_EVENT_050_040", "T_EVENT_050_060", "T_EVENT_050_070",
               "T_EVENT_050_080", "T_EVENT_040_010", "T_EVENT_040_020", "T_EVENT_040_030", "T_EVENT_040_040", "T_EVENT_040_050", "T_EVENT_060_010", "T_EVENT_060_020", "T_EVENT_060_030", "T_EVENT_060_040"]


def fate_glasses():
    """The glass of CS_EVENT_230_00 in one 512 x 512 picture: its start, loop and select drawings (the battle's GLASS_BOX of each) in cells of
    85 x 112, six a row, and WB_MainGame_SelectGlassGuide's plate under them (298 x 40 at 0, 456). title/src/game/story.cpp knows the places."""
    sheet = Image.new("RGBA", (512, 512))
    for i, name in enumerate(G_START + G_LOOP + G_SELECT):
        drawn = find(name).crop((252, 65, 252 + 705, 65 + 970)).resize((83, 110), Image.LANCZOS)
        sheet.paste(drawn, (i % 6 * 85 + 1, i // 6 * 112 + 1))
    plate = nine_slice(find("Bacchus_GUI_01_DaialogueBASE-01_DialogueBox"), (108, 16), (670, 90))
    sheet.paste(plate.resize((298, 40), Image.LANCZOS), (0, 456))
    return sheet


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", default=os.path.join(ROOT, "title", "data", "story.pkl"))
    arguments = parser.parse_args()
    entries = []
    # The second key item (900 x 1600, mipmapped: small on its stand) and its soul's eight drawings (as sghost0..7).
    key = Image.open(os.path.join(TEX, "T_KEY_I_01_GoldKey.png")).convert("RGBA")
    entries.append(entry("goldimg", (0, 0, key.size[0], key.size[1]), (1, 1), key.resize((256, 512), Image.LANCZOS), opaque=False, mipmaps=True))
    fragment = Image.open(os.path.join(TEX, "T_KEY_I_02_GoddessKey.png")).convert("RGBA")  # the third key item
    entries.append(entry("fragimg", (0, 0, fragment.size[0], fragment.size[1]), (1, 1), fragment.resize((256, 512), Image.LANCZOS), opaque=False, mipmaps=True))
    for i, number in enumerate(("0001", "0004", "0007", "0010", "0013", "0016", "0019", "0022")):
        ghost = Image.open(os.path.join(TEX, f"T_GHOST_A_00_GoldKey_{number}.png")).convert("RGBA")
        entries.append(entry(f"gghost{i}", (0, 0, ghost.size[0], ghost.size[1]), (1, 1), ghost.resize((256, 256), Image.LANCZOS), opaque=False))
    # The soul in the comic's frame (CS_EVENT_090_00's @ShowComicFlipbook Center 51, 63, Height 81, of the whole square drawing):
    # movie "lust" in title/src/game/story.cpp.
    side = 1080 * 0.81
    lust_box = (round(1920 * 0.51 - side / 2), round(1080 * 0.63 - side / 2), round(side), round(side))
    for i, number in enumerate(("0001", "0004", "0007", "0010", "0013", "0016", "0019", "0022")):
        ghost = Image.open(os.path.join(TEX, f"T_GHOST_A_01_SpecialTrick_070_{number}.png")).convert("RGBA")
        entries.append(entry(f"lust_{i:03d}", lust_box, (1, 1), ghost.resize((256, 256), Image.LANCZOS), opaque=False))
    entries.append(entry("fateglass", (0, 0, 512, 512), (1, 1), fate_glasses(), opaque=False))
    # The endings' pictures: the box is the picture's own size (the ending screen fits it in its frame); the texture keeps the
    # aspect in a power of two (1024 x 512 for 16:9, 512 x 512 for the others).
    for n in ENDINGS:
        picture = Image.open(os.path.join(TEX, f"T_ENDING_{n:03d}.png")).convert("RGB")
        wide = picture.size[0] * 9 >= picture.size[1] * 16 - 64
        size = (1024, 512) if wide else (512, 512)
        entries.append(entry(f"T_ENDING_{n:03d}", (0, 0, picture.size[0], picture.size[1]), (1, 1), picture.resize(size, Image.LANCZOS)))
        print(f"make_story: T_ENDING_{n:03d}: {picture.size[0]} x {picture.size[1]} -> {size}")
    # The panels: kept as make_event keeps T_ENDING_000 (the drawn part and its place in 1920 x 1080).
    for name in PANEL_NAMES:
        picture = Image.open(os.path.join(PANELS, name + ".png")).convert("RGBA")
        x, y, w, h = drawn_box(picture)
        opaque = picture.getchannel("A").getextrema()[0] >= 250
        entries.append(entry(name, (x, y, w, h), (1, 1), texture_for(picture.crop((x, y, x + w, y + h))), opaque=opaque))
        print(f"make_story: {name}: drawn part {w} x {h} at ({x}, {y})")
    header_bytes = 4 + 4 + 4 + len(entries) * (32 + 2 * 10 + 8)
    out, blobs, offset = b"EVP1" + struct.pack("<II", 1, len(entries)), b"", header_bytes
    for name, (x, y, w, h), (cols, rows), (tw, th), fmt, data in entries:
        out += struct.pack("<32sHHHHHHHHHHII", name.encode(), x, y, w, h, cols, rows, tw, th, fmt, 0, offset, len(data))
        blobs += data
        offset += len(data)
    out += blobs
    os.makedirs(os.path.dirname(arguments.out), exist_ok=True)
    with open(arguments.out, "wb") as f:
        f.write(out)
    print(f"make_story: {arguments.out}: {len(entries)} pictures, {len(out) / 1024:.0f} KB")


if __name__ == "__main__":
    main()
