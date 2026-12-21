# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes title/data/drunk.bin, the two small tables of the drunk effect (title/src/graphics/drunk.cpp), from your own copy of the game.

    python tools/make_drunk.py

T_DrunkPostProcessMask (assets/ui_tex/toast, 3840 x 2160, white at the edges, black in the middle) is boxed down to 64 x 36,
and T_WaterNormal (128 x 128, BC5; export it with the exporter's --texture /Game/_Fab/ExampleContent/Effects/Textures/T_WaterNormal
into assets/agent_dk/) is kept whole as its x and y (signed bytes, 127 = 1). Both are smooth, and the game reads them on the
CPU at the points of a coarse grid. Not committed: the file is the game's (title/data is gitignored); this script is.

Format: "DRK1", mask width, height, normal width, height (one byte each), the mask (rows from the top), the normal (x, y pairs).
"""
import os
import struct
import sys

import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MASK = os.path.join(ROOT, "assets", "ui_tex", "toast", "T_DrunkPostProcessMask.png")
NORMAL = os.path.join(ROOT, "assets", "agent_dk", "T_WaterNormal.png")
OUT = os.path.join(ROOT, "title", "data", "drunk.bin")
MW, MH = 64, 36


def main():
    mask = np.asarray(Image.open(MASK).convert("RGB"), dtype=np.float32).mean(axis=2)
    h, w = mask.shape
    small = mask.reshape(MH, h // MH, MW, w // MW).mean(axis=(1, 3))
    mask_bytes = np.clip(np.rint(small), 0, 255).astype(np.uint8)
    normal = np.asarray(Image.open(NORMAL).convert("RGB"), dtype=np.float32)[..., :2] / 255.0 * 2 - 1
    nh, nw = normal.shape[:2]
    normal_bytes = np.clip(np.rint(normal * 127), -127, 127).astype(np.int8)
    with open(OUT, "wb") as f:
        f.write(b"DRK1" + struct.pack("4B", MW, MH, nw, nh))
        f.write(mask_bytes.tobytes())
        f.write(normal_bytes.tobytes())
    print(f"{OUT}: mask {MW}x{MH} (centre {mask_bytes[MH // 2, MW // 2]}, corner {mask_bytes[0, 0]}), normal {nw}x{nh} "
          f"(mean {normal.mean(axis=(0, 1))}, std {normal.std(axis=(0, 1))})")


if __name__ == "__main__":
    sys.exit(main())
