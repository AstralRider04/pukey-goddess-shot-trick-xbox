# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes title/data/soul.pkl, the pictures of the soul screens, in make_event's "EVP1" format:

  icon0 .. icon11   the souls' menu icons (WB_SoulResult_SoulIcon; the MenuIconFlipbook's first drawing of each kind of
                    soul), exported from your own copy of the game into assets/agent_so/tex (the Exporter's --texture of
                    /Game/Bacchus/Art/Character/Ghost/Texture_Menu/<T_GHOST_A_..._Menu>/<..._Menu>_0001), 64 x 64 DXT5;
  aura              the blue aura of the soul spots (NS_AnimeAura_Noise_Hard_Blue on BP_InteractObjectReward's OutlineActor)
                    as four flame tongues in a 256 x 128 sheet. The effect itself is a GPU fluid simulation, which this
                    cannot be; the sheet is made here (no game picture), its colours from the effect's colour curve
                    (CA_HardBlue: blue (0, 0, 1) at the edge to (0.5, 0.475, 1) inside, hard edged, alpha 0.75 falling to 0).

    python tools/make_soul.py

Not committed (title/data is ignored).
"""
import argparse
import os
import struct
import sys

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_event import entry  # noqa: E402
from make_ui import ROOT  # noqa: E402

TEX = os.path.join(ROOT, "assets", "agent_so", "tex")
# The icon files in the order search.cpp's soul_result.cpp numbers them (IconKind).
ICONS = ["T_GHOST_A_Menu", "T_GHOST_A_01_NormalTrick_Menu", "T_GHOST_A_02_PassiveNormal_Menu", "T_GHOST_A_00_SilverKey_Menu",
         "T_GHOST_A_00_GoldKey_Menu", "T_GHOST_A_01_SpecialTrick_050_Menu", "T_GHOST_A_01_SpecialTrick_060_Menu",
         "T_GHOST_A_01_SpecialTrick_070_Menu", "T_GHOST_A_01_SpecialTrick_080_Menu", "T_GHOST_A_01_SpecialTrick_090_Menu",
         "T_GHOST_A_01_SpecialTrick_100_Menu", "T_GHOST_A_01_SpecialTrick_110_Menu", "T_GHOST_A_02_PassiveSpecial_Menu"]
FRAME_W, FRAME_H, FRAMES = 64, 128, 4


def flame(phase, seed):
    """One flame tongue, FRAME_W x FRAME_H RGBA: a body narrowing to a point that sways, cut hard (no soft edge), in three bands
    of the colour curve: the rim, the middle and the core."""
    rng = np.random.default_rng(seed)
    ys, xs = np.mgrid[0:FRAME_H, 0:FRAME_W].astype(np.float32)
    v = 1 - ys / (FRAME_H - 1)                      # 0 at the foot, 1 at the tip
    sway = 8 * v * np.sin(4.2 * v + phase) + 3 * v * v * np.sin(9 * v + 2 * phase)
    centre = FRAME_W / 2 + sway
    width = 17 * (1 - v) ** 0.7 * (1 + 0.22 * np.sin(8 * v + phase * 1.7) + 0.1 * np.sin(17 * v + phase * 0.6))
    # A rough edge: the width jitters a little along the height, the same on both sides.
    jitter = np.convolve(rng.normal(0, 1, FRAME_H + 8), np.ones(5) / 5, "same")[4:4 + FRAME_H][:, None] * 1.6
    half = np.maximum(width + jitter, 0)
    d = np.abs(xs - centre)
    inside = d < half
    depth = np.where(inside, 1 - d / np.maximum(half, 1e-3), 0)            # 0 at the edge, 1 on the axis
    depth = depth * np.clip(1.15 - v, 0, 1) ** 0.5                            # fading toward the tip
    out = np.zeros((FRAME_H, FRAME_W, 4), np.float32)
    bands = [(0.0, (0.0, 0.0, 1.0, 0.78)), (0.32, (0.25, 0.25, 1.0, 0.72)), (0.62, (0.5, 0.475, 1.0, 0.62))]
    for start, colour in bands:
        out[inside & (depth > start)] = colour
    out[..., :3] = out[..., :3] ** (1 / 2.2)                                   # the curve is linear; the texture is sRGB
    # The foot fades in so the tongues start softly on the prop.
    out[..., 3] *= np.clip(v / 0.12, 0, 1)
    return Image.fromarray(np.clip(out * 255 + 0.5, 0, 255).astype(np.uint8), "RGBA")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", default=os.path.join(ROOT, "title", "data", "soul.pkl"))
    parser.add_argument("--preview", help="also write the aura sheet as a PNG here")
    arguments = parser.parse_args()

    entries = []
    for i, name in enumerate(ICONS):
        icon = Image.open(os.path.join(TEX, name + "_0001.png")).convert("RGBA")
        # Drawn at 96 x 108 units (43 x 48 pixels on the 640 x 480 screen): 64 x 64 holds it.
        entries.append(entry(f"icon{i}", (0, 0, 256, 256), (1, 1), icon.resize((64, 64), Image.LANCZOS), opaque=False))
    sheet = Image.new("RGBA", (FRAME_W * FRAMES, FRAME_H), (0, 0, 0, 0))
    for i in range(FRAMES):
        sheet.paste(flame(i * 1.9, 100 + i), (i * FRAME_W, 0))
    entries.append(entry("aura", (0, 0, FRAME_W * FRAMES, FRAME_H), (FRAMES, 1), sheet, opaque=False))
    if arguments.preview:
        backdrop = Image.new("RGBA", sheet.size, (20, 20, 30, 255))
        backdrop.alpha_composite(sheet)
        backdrop.resize((sheet.size[0] * 2, sheet.size[1] * 2), Image.NEAREST).save(arguments.preview)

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
    print(f"make_soul: {arguments.out}: {len(entries)} pictures, {len(out) / 1024:.0f} KB")


if __name__ == "__main__":
    main()
