# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Captures the rooms from the running game for the bake: cleans the scene (tools/capture_clean.lua), then at each spot of
tools/capture_spots.json views through the free camera (tools/capture_view.lua) in 14 directions (4 headings at 3 tilts, straight up
and down) and has the engine write its picture of the 3D view, with the camera it was drawn with; then puts everything back. Stand in
the bar, free to walk, when it starts (tools/convert.py does that by itself). A run that was stopped goes on where it was.

    python tools/capture_tour.py GAME_DIR OUT_DIR [--only PREFIX,PREFIX...] [--size 1920x1080]"""
import argparse
import json
import os
import shutil
import sys
import time

from PIL import Image, ImageStat

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import running_game  # noqa: E402

CLEAN = 'CLEAN = true; OFF = { "Frost", "PP_Outline" }; THIN = { "SRSOutline" }; PPC_OFF = { "SRS_Fog", "LevelLook" }; HIDE_MATERIALS = { "T2DArrayAnimation" }'
DIRECTIONS = [(pitch, yaw) for pitch in (-55, 0, 55) for yaw in (0, 90, 180, 270)] + [(-89, 0), (89, 0)]


def spots():
    with open(os.path.join(running_game.TOOLS, "capture_spots.json"), encoding="utf-8") as f:
        return json.load(f)


def tour(game, out, size="1920x1080", only=None):
    os.makedirs(out, exist_ok=True)
    path = os.path.join(out, "cameras.jsonl")
    taken = set()
    if os.path.exists(path):
        with open(path, encoding="utf-8") as f:
            taken = {json.loads(line)["shot"] for line in f}
    wanted = [(f"{prefix}_{s:02d}_{d:02d}", place, view) for prefix, places in spots().items() if only is None or prefix in only
              for s, place in enumerate(places) for d, view in enumerate(DIRECTIONS)]
    left = [w for w in wanted if w[0] not in taken or not os.path.exists(os.path.join(out, w[0] + ".png"))]
    print(f"{len(wanted)} pictures, {len(left)} to take", flush=True)
    if not left:
        return
    print(game.script("capture_clean.lua", CLEAN), flush=True)
    black = 0
    try:
        with open(path, "a", encoding="utf-8") as cameras:
            for n, (name, (x, y, z), (pitch, yaw)) in enumerate(left):
                game.script("capture_view.lua", f"VIEW = {{ {x}, {y}, {z}, {pitch}, {yaw}, 90 }}")
                time.sleep(0.4)  # the view's exposure and its streamed textures settle
                fields = game.script("capture_shot.lua", f'SHOT = "{name}"; SIZE = "{size}"').split()
                source, seen = os.path.join(running_game.SCREENSHOTS, name + ".png"), -1
                for _ in range(400):  # written whole: its size no longer changes
                    now = os.path.getsize(source) if os.path.exists(source) else 0
                    if now and now == seen:
                        break
                    seen = now
                    time.sleep(0.05)
                target = os.path.join(out, name + ".png")
                shutil.move(source, target)
                with Image.open(target) as picture:
                    if picture.size != tuple(map(int, size.split("x"))):
                        raise SystemExit(f"{name}: the picture is {picture.size}, not {size}")
                    black = black + 1 if max(high for _, high in ImageStat.Stat(picture.convert("RGB").reduce(8)).extrema) < 6 else 0
                if black >= 5:
                    raise SystemExit(f"{name}: five black pictures in a row. The game is not drawing (is its window minimised?)")
                camera = dict(zip(("x", "y", "z", "pitch", "yaw", "roll", "fov", "aspect"), map(float, fields[2:10])))
                turn = (camera["yaw"] - yaw + 180) % 360 - 180
                if abs(camera["pitch"] - pitch) > 0.5 or (abs(pitch) < 89 and abs(turn) > 0.5):
                    raise SystemExit(f"{name} was drawn at pitch {camera['pitch']} yaw {camera['yaw']}, not {pitch} {yaw}")
                camera["shot"] = name
                cameras.write(json.dumps(camera) + "\n")
                cameras.flush()
                if (n + 1) % 14 == 0:
                    print(f"{n + 1} of {len(left)}", flush=True)
    finally:
        print(game.script("capture_view.lua", "RESTORE = true"), flush=True)
        print(game.script("capture_clean.lua", "CLEAN = false"), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("game")
    parser.add_argument("out")
    parser.add_argument("--size", default="1920x1080")
    parser.add_argument("--only", help="the prefixes of tools/capture_spots.json to take")
    arguments = parser.parse_args()
    tour(running_game.Game(arguments.game), arguments.out, arguments.size, arguments.only and arguments.only.split(","))


if __name__ == "__main__":
    main()
