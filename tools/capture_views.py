# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""The PC captures' cameras as the CAPTURE_TEST build's views (title/src/graphics/capture_views.inc), and its screenshots scored against them.

  capture_views.py write CAPTURES_DIR SHOT...            the header; shots in the order of the areas (bar, femme, stairs, restroom, corridor)
  capture_views.py score CAPTURES_DIR SHEET.png SCREENSHOT... -- SHOT...   each shot's nearest screenshot, its error (0 to 255) and a side by side

The console's picture is 4:3 with the PC's horizontal field of view, so the PC's 16:9 picture is its middle 360 of 480 rows."""
import json, math, os, sys

AREAS = ["walk_", "walk-femme_", "walk-stairs_", "walk-restroom_", "walk-corridor_"]


def write(captures, shots):
    cameras = {c["shot"]: c for c in map(json.loads, open(os.path.join(captures, "cameras.jsonl"), encoding="utf-8"))}
    area = [next(i for i, prefix in enumerate(AREAS) if s.startswith(prefix)) for s in shots]
    assert area == sorted(area), "the shots must follow the areas' order"
    lines = []
    for s, a in zip(shots, area):
        c = cameras[s]
        lines.append(f'{{{a}, {{{c["x"] / 100:.4f}f, {c["z"] / 100:.4f}f, {c["y"] / 100:.4f}f}}, {-math.radians(c["yaw"] + 90):.5f}f, '
                     f'{math.radians(c["pitch"]):.5f}f, "{s}"}},\n')
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "title", "src", "graphics", "capture_views.inc")
    open(out, "w", encoding="utf-8", newline="\n").writelines(lines)
    print(f"{len(shots)} views")


def score(captures, sheet_path, screenshots, shots):
    import numpy as np
    from PIL import Image, ImageDraw
    mine = [Image.open(p).convert("RGB").resize((640, 480)).crop((0, 60, 640, 420)) for p in screenshots]
    flat = [np.asarray(m).astype(np.float32) for m in mine]
    sheet = Image.new("RGB", (1290, 364 * len(shots))); draw = ImageDraw.Draw(sheet); total = []
    for row, s in enumerate(shots):
        pc = Image.open(os.path.join(captures, s + ".png")).convert("RGB").resize((640, 360), Image.BOX)
        reference = np.asarray(pc).astype(np.float32)
        mask = np.ones((360, 640), bool); mask[20:60, 380:] = False  # the round's banner
        errors = [float(np.abs(f - reference)[mask].mean()) for f in flat]
        k = int(np.argmin(errors)); total.append(errors[k])
        bias = (flat[k] - reference)[mask].mean(0)
        print(f"{s}: error {errors[k]:.2f} (the PC's level {reference.mean():.1f}), bias {bias[0]:+.1f} {bias[1]:+.1f} {bias[2]:+.1f}, {os.path.basename(screenshots[k])}")
        sheet.paste(pc, (0, row * 364)); sheet.paste(mine[k], (650, row * 364))
        draw.text((8, row * 364 + 6), f"PC  {s}", fill="white"); draw.text((658, row * 364 + 6), "XBOX (xemu)", fill="white")
    sheet.save(sheet_path); print(f"mean error {np.mean(total):.2f}")


if __name__ == "__main__":
    if sys.argv[1] == "write":
        write(sys.argv[2], sys.argv[3:])
    else:
        cut = sys.argv.index("--")
        score(sys.argv[2], sys.argv[3], sys.argv[4:cut], sys.argv[cut + 1:])
