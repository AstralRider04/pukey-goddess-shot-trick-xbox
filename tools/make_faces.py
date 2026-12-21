# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes title/data/faces.pkl, Femme's faces at the stool, and title/src/game/faces_data.hpp, which face goes with which line, from your own copy of the game:

    tools/.venv/Scripts/python.exe tools/make_faces.py --ffmpeg ffmpeg.exe --clips DIR --scripts DIR

--clips: a folder with the standing loops T_FAM_STANDBY_A_TYPEA_01.mp4 to _15.mp4 (tools/exporter --raw); --scripts: the game's event scripts (*.chobi).

The loops are one body breathing (six drawings, a new one every third of a second, the same in every clip) with another face on it: none differs from
TYPEA_03, the talk loop of ui.pkl, outside BOX. So a face is the six drawings of that box, in one picture of 2 x 3 (each 256 x 170 in a 512 x 512
texture), laid over the talk loop's drawing. "EVP1" as event.pkl, names face01 to face15, without the talk loop's own (03). With them fkey0 and
on: T_FAM_DRINK_A_KEY (CS_EVENT_060_01), cut as tools/make_battle.py cuts her clips.

The table: in a script @PlayFamAnim sets her clip and the @Dialogue lines after it are said with it.
"""
import argparse
import glob
import os
import re
import struct
import subprocess
import sys
import tempfile

import numpy as np
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_battle import femme_clip  # noqa: E402
from make_event import entry  # noqa: E402
from make_ui import HD, ROOT  # noqa: E402

BASE = 3
BOX = (1066, 258, 1490, 624)  # of the 2560 x 1440 frame
CELL = (256, 170)
# The moods of CT_MovieSource_Fam_V3 (its rows 17 to 32), and Idle_A_00, _02: TYPEA_01, _03.
MOODS = {"": 1, "Default": 1, "Smile": 2, "Grin": 3, "Yami.Smile": 4, "Happy": 5, "EyesClosed": 6, "Surprised": 7, "Sad": 8, "Serious": 9, "Yami.Serious": 10,
         "LookAway": 11, "Shy": 12, "Tears": 13, "Comical.RoundEyes": 14, "Comical.SquintEyes": 15}


def face_of(clip):
    """The number of a @PlayFamAnim's face, None if it is another clip."""
    found = re.search(r"STANDBY_A_TYPEA_(\d\d)", clip)
    if found:
        return int(found.group(1))
    found = re.match(r"Bacchus\.Anim\.Fam\.MainGame\.Idle\.?([A-Za-z.]*)$", clip)
    if found:
        return MOODS.get(found.group(1))
    return {"ASSET(DA_FamAnim_Idle_A_00)": 1, "ASSET(DA_FamAnim_Idle_A_02)": 3}.get(clip)


def lines_of(folder):
    table, clash = {}, []
    for file in sorted(glob.glob(os.path.join(folder, "*.chobi"))):
        face = None
        for text in open(file, encoding="utf8"):
            text = text.strip()
            if text.startswith("//"):
                continue
            anim = re.match(r"@Play(?:Search)?FamAnim(?:NoVoice)?\s+(\S+)", text)
            if anim:
                face = face_of(anim.group(1))
            said = re.match(r'@(?:VoiceSync)?Dialogue\s+ST\("[^"]*",\s*"([^"]+)"\)', text)
            if said and face is not None:
                key = said.group(1)
                if table.setdefault(key, face) != face:
                    clash.append((os.path.basename(file), key, table[key], face))
    for c in clash:
        print("make_faces: two faces for one line, the first kept:", *c)
    return table


def drawings(ffmpeg, clip):
    with tempfile.TemporaryDirectory() as work:
        subprocess.run([ffmpeg, "-hide_banner", "-loglevel", "error", "-i", clip, "-vf", r"select=not(mod(n\,8))," + HD, "-fps_mode", "passthrough",
                        os.path.join(work, "f%02d.png")], check=True)
        return [Image.open(p).convert("RGB") for p in sorted(glob.glob(os.path.join(work, "f*.png")))[:6]]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--ffmpeg", default="ffmpeg")
    parser.add_argument("--clips", required=True)
    parser.add_argument("--scripts", help="the game's event scripts (*.chobi); without them the lines are those title/src/game/faces_data.hpp has")
    parser.add_argument("--out", default=os.path.join(ROOT, "title", "data", "faces.pkl"))
    parser.add_argument("--header", default=os.path.join(ROOT, "title", "src", "game", "faces_data.hpp"))
    arguments = parser.parse_args()
    if arguments.scripts:
        table = lines_of(arguments.scripts)
    else:  # the game has not held its scripts' text since 1.0.2
        with open(os.path.join(ROOT, "title", "src", "game", "faces_data.hpp"), encoding="utf-8") as f:
            table = {line: int(face) for line, face in re.findall(r'\{"(\w+)", (\d+)\}', f.read())}
    clip = lambda n: os.path.join(arguments.clips, f"T_FAM_STANDBY_A_TYPEA_{n:02d}.mp4")  # noqa: E731
    base = drawings(arguments.ffmpeg, clip(BASE))
    left, top, right, bottom = BOX
    entries = []
    for face in sorted(set(table.values()) - {BASE}):
        sheet = Image.new("RGB", (512, 512))
        for n, (image, plain) in enumerate(zip(drawings(arguments.ffmpeg, clip(face)), base)):
            changed = (np.abs(np.asarray(image, np.int16) - np.asarray(plain, np.int16)).max(axis=2) > 40)
            changed[top:bottom, left:right] = False
            assert changed.sum() < 60, f"face {face}, drawing {n}: {changed.sum()} pixels changed outside the box"
            cell = image.crop(BOX)
            green = np.asarray(cell, np.int16)
            assert ((green[..., 1] > 200) & (green[..., 0] < 90) & (green[..., 2] < 90)).sum() == 0, "the box is not all of her"
            sheet.paste(cell.resize(CELL, Image.LANCZOS), (n % 2 * CELL[0], n // 2 * CELL[1]))
        entries.append(entry(f"face{face:02d}", (left, top, right - left, bottom - top), (2, 3), sheet))
    faces, clips = len(entries), []
    femme_clip(arguments.ffmpeg, "fkey", "T_FAM_DRINK_A_KEY", False, entries, clips)
    key = clips[0]
    out, blobs, offset = b"EVP1" + struct.pack("<II", 1, len(entries)), b"", 12 + len(entries) * (32 + 2 * 10 + 8)
    for name, (x, y, w, h), (cols, rows), (tw, th), fmt, data in entries:
        out += struct.pack("<32sHHHHHHHHHHII", name.encode(), x, y, w, h, cols, rows, tw, th, fmt, 0, offset, len(data))
        blobs += data
        offset += len(data)
    with open(arguments.out, "wb") as f:
        f.write(out + blobs)
    with open(arguments.header, "w", encoding="utf8", newline="\n") as f:
        f.write("// SPDX-License-Identifier: MIT\n// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors\n\n// Made by tools/make_faces.py: which of her standing loops (T_FAM_STANDBY_A_TYPEA_nn) goes with which line, in the names' order.\n#pragma once\n\n"
                "struct LineFace {\n    const char *line;\n    int face;\n};\nconstexpr LineFace LINE_FACES[] = {\n")
        f.writelines(f'    {{"{key}", {table[key]}}},\n' for key in sorted(table))
        f.write("};\n\n// T_FAM_DRINK_A_KEY: the frames (24 a second) where the drawing changes, and the one each change shows.\n"
                f"constexpr int KEY_CLIP_CHANGES[] = {{{', '.join(map(str, key['changes']))}}};\n"
                f"constexpr int KEY_CLIP_SHOWS[] = {{{', '.join(map(str, key['shows']))}}};\n")
    print(f"make_faces: {faces} faces ({', '.join(e[0][4:] for e in entries[:faces])}), {len(out + blobs) // 1024} KB, {len(table)} lines")


main()
