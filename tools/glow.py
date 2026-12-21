# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""The light a lightmap cannot hold: the lamp's pool over the stool lifts the dark lines between the floor's tiles, and black times any
light is black. tools/light.py --pool works out what is missing there; this adds its picture to a cooked scene as one more draw over the
floor (material flag 4: added, no depth written).

usage: glow.py PICTURE.png FILE.pkl ... (written in place)"""
import os, struct, sys
import numpy as np
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compare
from cook import compress
from light import POOL_CENTRE, POOL_HALF
import nodraw

HEIGHT = 0.003  # metres above the floor
ADDED = 4


def apply(path, picture):
    """The file again with the picture, its material and its draw (two triangles) at their ends."""
    scene = nodraw.Scene(path)
    part = {tag: scene.bytes(tag) for tag in scene.sections if tag not in (b"TEXR", b"TDAT")}
    textures = [(f, w, h, n, scene.data[at:at + size]) for f, w, h, n, _, at, size in scene.textures()]
    materials = np.frombuffer(part[b"MATL"], compare.MATERIAL)
    assert not (materials["flags"] & ADDED).any(), f"{path} has a glow already"
    levels = compress(picture, "DXT1")
    textures.append((1, *picture.size, len(levels), b"".join(levels)))
    part[b"MATL"] += struct.pack("<hHf4B", len(textures) - 1, ADDED, 0.0, 255, 255, 255, 255)
    first_vertex, first_index = len(part[b"VERT"]) // 16, len(part[b"INDX"]) // 2
    part[b"VERT"] += b"".join(struct.pack("<8h", u, 0, v, 0, u, v, 0, 0) for u, v in ((0, 0), (0, 1), (1, 1), (1, 0)))
    part[b"INDX"] += struct.pack("<6H", 0, 1, 2, 0, 2, 3)
    low = POOL_CENTRE[0] - POOL_HALF, HEIGHT, POOL_CENTRE[1] - POOL_HALF
    part[b"DRAW"] += struct.pack("<HhIIII6f14f", len(materials), -1, first_vertex, 4, first_index, 6, *low, low[0] + 2 * POOL_HALF, HEIGHT, low[2] + 2 * POOL_HALF,
                                 *low, 2 * POOL_HALF, 1, 2 * POOL_HALF, 0, 0, 1, 1, 0, 0, 1, 1)
    order = list(scene.sections)  # (TDAT last, as cook.py writes them)
    assert order[-1] == b"TDAT"
    part[b"TEXR"], at, places = b"\0" * 20 * len(textures), 12 + 12 * len(order), {}
    for tag in order[:-1]:
        places[tag] = at; at += len(part[tag]); at += -at % 16
    start, records, blobs = at, [], []
    for fmt, w, h, n, blob in textures:
        records.append(struct.pack("<IHHHHII", fmt, w, h, n, 0, at, len(blob)))
        blobs.append(blob + b"\0" * (-len(blob) % 16)); at += len(blobs[-1])
    part[b"TEXR"], part[b"TDAT"], places[b"TDAT"] = b"".join(records), b"".join(blobs), start
    with open(path + ".new", "wb") as f:
        f.write(scene.data[:8] + struct.pack("<I", len(order)))
        for tag in order:
            f.write(tag + struct.pack("<II", places[tag], len(part[tag])))
        for tag in order:
            f.seek(places[tag]); f.write(part[tag])
    os.replace(path + ".new", path)
    print(f"{path}: glow added, {os.path.getsize(path) / 2**20:.1f} MB")


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    for file in sys.argv[2:]:
        apply(file, Image.open(sys.argv[1]).convert("RGB"))
