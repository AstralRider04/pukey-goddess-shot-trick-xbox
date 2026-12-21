# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Femme's lip sync (title/src/game/mouth.cpp) from the PC game's DA_FamMouthTable and her voice files:

    tools/.venv/Scripts/python.exe -I tools/make_mouth.py --out X/mouth.bin

Reads assets/mouth (made with tools/exporter): json/DA_FamMouthTable.json, tex/T_FamMouth_*.png, voice/<line>.json (the SoundWaves).

How the game does it (BCS_FamLipSyncComponent, 0x144da5cf0 and 0x144da7140): the line's cooked loudness curve at the time it is playing, over the
curve's highest value. A small open mouth from 0.15 up (closed again under 0.10), a large one from 0.5 (small again under 0.4), each shape kept for
at least 1/12 s. The shape's picture lies over her movie, its height by the movie's frame. All of that is worked out here, a list of changes a line.

mouth.bin: "MTH1", the numbers of pictures, clips and lines (u32 each); the pictures (64 x 64, RGBA, premultiplied); the clips; the lines.
"""
import argparse
import json
import pathlib
import struct

import numpy as np
from PIL import Image

ASSETS = pathlib.Path(__file__).resolve().parent.parent / "assets" / "mouth"
CLIPS = {f"STANDBY_A_TYPEA_{n:02d}": f"fidle{n}" for n in (1, 2, 3, 4, 5, 6, 8, 9, 10, 11, 14, 15)}  # those our packs have (battle.pkl, ui.pkl, faces.pkl), by their names
SMALL_OPEN, SMALL_CLOSE, LARGE_OPEN, LARGE_CLOSE, HOLD = 0.15, 0.10, 0.50, 0.40, 1 / 12  # the data asset's defaults (0x144cf03b0); it sets none
SIZE, FRAMES, RATE = 64, 48, 60


def picture(name):
    image = np.asarray(Image.open(ASSETS / "tex" / f"{name}.png").convert("RGBA"), np.float32) / 255
    image = np.dstack([image[..., :3] * image[..., 3:], image[..., 3]])
    planes = [np.asarray(Image.fromarray(image[..., c], "F").resize((SIZE, SIZE), Image.BOX if max(image.shape) > 2 * SIZE else Image.BILINEAR)) for c in range(4)]
    return (np.clip(np.dstack(planes), 0, 1) * 255 + 0.5).astype(np.uint8).tobytes()


def changes(curve):
    times, levels = np.array([p["TimeSec"] for p in curve]), np.array([p["Amplitude"] for p in curve])
    if len(curve) == 0 or levels.max() <= 0:
        return []
    out, state, since = [], 0, -1.0
    for tick in range(int(times[-1] * RATE) + 2):
        now = tick / RATE
        level = min(np.interp(now, times, levels) / levels.max(), 1)
        if now - since < HOLD:
            continue
        if state == 0:
            new = 2 if level >= LARGE_OPEN else int(level >= SMALL_OPEN)
        elif state == 1:
            new = 2 if level >= LARGE_OPEN else int(level >= SMALL_CLOSE)
        else:
            new = 0 if level < SMALL_CLOSE else 1 + int(level >= LARGE_CLOSE)
        if new != state:
            out.append((round(now * 100), new))
            state, since = new, now
    if state != 0:
        out.append((round(times[-1] * 100) + 2, 0))
    return out


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--out", required=True)
    out = pathlib.Path(parser.parse_args().out)
    table = json.loads((ASSETS / "json" / "DA_FamMouthTable.json").read_text("utf-8"))[0]["Properties"]
    assert not any(key != "Clips" for key in table), "the table sets thresholds of its own"
    pictures, clips = [], b""
    for clip in table["Clips"]:
        if clip["ClipName"] not in CLIPS:
            continue
        assert clip["FrameCount"] == FRAMES and clip["SourceImageSize"] == {"X": 3840, "Y": 2160}
        clips += CLIPS[clip["ClipName"]].encode().ljust(8, b"\0")
        for shape in (clip["SmallOpen"], clip["LargeOpen"]):
            names = [t["ObjectName"].split("'")[1] for t in [shape["Texture"], *shape["ExtraTextures"]]]
            first = len(pictures)
            pictures += names
            size, lift = shape["TextureSize"], shape["TexturePosition"]["Y"] - shape["ImagePosition"]["Y"]
            clips += struct.pack("<4H", shape["TexturePosition"]["X"], size["X"], size["Y"], 0)
            clips += struct.pack(f"<{FRAMES}H", *[y + lift for y in shape["FrameOffsetY"]])
            clips += bytes(first + v for v in (shape["FrameVariants"] or [0] * FRAMES))
    lines, count, total = b"", 0, 0
    for file in sorted((ASSETS / "voice").glob("*.json")):
        wave = next(e for e in json.loads(file.read_text("utf-8")) if e["Type"] == "SoundWave")
        steps = changes(wave["Properties"].get("CookedEnvelopeTimeData") or [])
        assert len(file.stem) < 40 and all(t < 1 << 14 for t, _ in steps), file.stem
        lines += file.stem.encode().ljust(40, b"\0") + struct.pack("<I", len(steps)) + struct.pack(f"<{len(steps)}H", *[t << 2 | s for t, s in steps])
        count, total = count + 1, total + len(steps)
        if not steps:
            print("no curve:", file.stem)
    out.write_bytes(b"MTH1" + struct.pack("<3I", len(pictures), len(clips) // (8 + 2 * (8 + 3 * FRAMES)), count) + b"".join(map(picture, pictures)) + clips + lines)
    print(f"{out}: {len(pictures)} pictures, {count} lines, {total} changes, {out.stat().st_size} bytes")


main()
