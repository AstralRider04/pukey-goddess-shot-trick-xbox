# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes title/data/cardfx.pkl, the trick cards' effects, in make_event's "EVP1" format:

  thunder0 .. 11, hammer0 .. 5, smoke0 .. 6
                     the drawings of PF_TRICKEFFECT_THUNDER_A (Demon's Blessing), _HAMMER_A (Breakthrough) and _SMOKE_A
                     (Heaven or Hell) on a glass; each effect's drawings share one box of their 1024 x 768 canvas (in the
                     entry), 256 x 256 DXT5. The empty drawings are left out: battle.cpp's frame lists skip them;
  coin0 .. 11        the spinning coin (T_COINFLIP_A_*), coinA and coinB its two faces (T_COINFLIP_I_TYPEA / TYPEB), their
                     box of the 1000 x 1000 canvas, 128 x 128 DXT5;
  swirl              the Bell's swirl (PF_TRICKEFFECT_CONFUSE_A): its 35 drawings are one drawing turned 360 / 35 degrees
                     clockwise each, so only the first is kept, 512 x 512 DXT5.

The textures come from your own copy of the game (the Exporter's --texture of /Game/Bacchus/Art/Effect/TrickEffect/Texture
and /Game/Bacchus/Art/Prop/CoinFlip/Texture) into assets/cardfx.

    python tools/make_cardfx.py

Not committed (title/data is ignored).
"""
import argparse
import glob
import os
import struct
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_event import entry  # noqa: E402
from make_ui import ROOT  # noqa: E402

SOURCE = os.path.join(ROOT, "assets", "cardfx")
EFFECTS = {"thunder": ("THUNDER", (1, 2, 3, 6, 8, 10, 11, 13, 15, 17, 20, 23)), "hammer": ("HAMMER", (1, 2, 3, 6, 8, 10)),
           "smoke": ("SMOKE", (1, 3, 4, 5, 7, 8, 11))}
COIN = (1, 3, 4, 6, 7, 9, 10, 12, 13, 15, 16, 18)
COIN_BOX = (244, 244, 512, 512)


def find(name):
    found = glob.glob(os.path.join(SOURCE, "**", name + ".png"), recursive=True)
    if not found:
        raise SystemExit(f"make_cardfx: {name}.png is not in {SOURCE}")
    return Image.open(found[0]).convert("RGBA")


def drawn(image):
    return image.getchannel("A").point(lambda a: 255 if a > 8 else 0).getbbox()


def shrink(image, size):
    """Resized with the colour weighted by the alpha, so the edges take no colour from the empty part."""
    return image.convert("RGBa").resize(size, Image.LANCZOS).convert("RGBA")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", default=os.path.join(ROOT, "title", "data", "cardfx.pkl"))
    arguments = parser.parse_args()

    entries = []
    for prefix, (name, numbers) in EFFECTS.items():
        images = [find(f"T_TRICKEFFECT_{name}_A_{n:04d}") for n in numbers]
        boxes = [drawn(image) for image in images]
        x0, y0 = min(b[0] for b in boxes), min(b[1] for b in boxes)
        x1, y1 = max(b[2] for b in boxes), max(b[3] for b in boxes)
        for i, image in enumerate(images):
            entries.append(entry(f"{prefix}{i}", (x0, y0, x1 - x0, y1 - y0), (1, 1), shrink(image.crop((x0, y0, x1, y1)), (256, 256)), opaque=False))
        print(f"make_cardfx: {prefix}: {len(images)} drawings, box {x1 - x0} x {y1 - y0} at ({x0}, {y0})")
    x, y, w, h = COIN_BOX
    coins = [(f"coin{i}", f"T_COINFLIP_A_{n:04d}") for i, n in enumerate(COIN)] + [("coinA", "T_COINFLIP_I_TYPEA"), ("coinB", "T_COINFLIP_I_TYPEB")]
    for key, name in coins:
        entries.append(entry(key, COIN_BOX, (1, 1), shrink(find(name).crop((x, y, x + w, y + h)), (128, 128)), opaque=False))
    entries.append(entry("swirl", (0, 0, 1000, 1000), (1, 1), shrink(find("T_TRICKEFFECT_CONFUSE_A00"), (512, 512)), opaque=False))

    out, blobs, offset = b"EVP1" + struct.pack("<II", 1, len(entries)), b"", 4 + 4 + 4 + len(entries) * (32 + 2 * 10 + 8)
    for name, (x, y, w, h), (cols, rows), (tw, th), fmt, data in entries:
        out += struct.pack("<32sHHHHHHHHHHII", name.encode(), x, y, w, h, cols, rows, tw, th, fmt, 0, offset, len(data))
        blobs += data
        offset += len(data)
    with open(arguments.out, "wb") as f:
        f.write(out + blobs)
    print(f"make_cardfx: {arguments.out}: {len(entries)} pictures, {(len(out) + len(blobs)) / 1024:.0f} KB")


if __name__ == "__main__":
    main()
