# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes title/data/paintings.pkl, the movies that loop in the three paintings of the series
(CS_Search_Painting_*: T_SPECIALART_000, 010 and 020, and 030), in make_event's "EVP1" format:
"past0_000" and on, 12 pictures a second (the movies have 24), 512 x 512 DXT1 each. The title reads them one at a time. The movies
come from your own copy of the game (tools/ue_pak.py extract PAK OUT --oodle DLL SPECIALART).

    python tools/make_paintings.py --ffmpeg ffmpeg --movies OUT
"""
import argparse
import os
import struct
import subprocess
import sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_event import entry  # noqa: E402
from make_ui import ROOT  # noqa: E402

MOVIES = ("T_SPECIALART_000", "T_SPECIALART_010", "T_SPECIALART_020", "T_SPECIALART_030")
SIDE, FPS = 512, 12
MOST = {"T_SPECIALART_030": 48}  # shown for three seconds only


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--movies", required=True)
    parser.add_argument("--out", default=os.path.join(ROOT, "title", "data", "paintings.pkl"))
    arguments = parser.parse_args()
    entries = []
    for n, name in enumerate(MOVIES):
        raw = subprocess.run([arguments.ffmpeg, "-v", "error", "-i", os.path.join(arguments.movies, name + ".mp4"), "-vf",
                              f"select='not(mod(n,{24 // FPS}))',scale={SIDE}:{SIDE}:flags=lanczos:in_color_matrix=bt709", "-fps_mode", "passthrough",
                              "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], check=True, capture_output=True).stdout
        size = SIDE * SIDE * 3
        count = min(len(raw) // size, MOST.get(name, 9999))
        for i in range(count):
            picture = Image.frombytes("RGB", (SIDE, SIDE), raw[i * size:(i + 1) * size])
            entries.append(entry(f"past{n}_{i:03d}", (0, 0, 1920, 1080), (1, 1), picture))
        print(f"make_paintings: {name}: {count} pictures")
    offset = 4 + 4 + 4 + len(entries) * (32 + 2 * 10 + 8)
    with open(arguments.out, "wb") as f:
        f.write(b"EVP1" + struct.pack("<II", 1, len(entries)))
        for name, (x, y, w, h), (columns, rows), (tw, th), fmt, data in entries:
            f.write(struct.pack("<32sHHHHHHHHHHII", name.encode(), x, y, w, h, columns, rows, tw, th, fmt, 0, offset, len(data)))
            offset += len(data)
        for e in entries:
            f.write(e[5])
    print(f"make_paintings: {arguments.out}: {offset / 1048576:.1f} MB")


if __name__ == "__main__":
    main()
