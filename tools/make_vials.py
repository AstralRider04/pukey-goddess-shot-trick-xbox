# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes title/data/vials.bin: the two patterns in the scoreboard's liquid, from M_BoardLiquid's compiled shader (docs/look.md).

  - The veins: lines where a warped noise crosses a whole number. The liquid's noise turns (VeinSpin) and rises (VeinRise) as one, so on the
    tube's skin, laid flat, it is a picture that slides: 64 across for once round the tube, 256 up for PERIOD cm, one byte a texel. (The
    noise also changes slowly by itself, VeinSpeed: not here.)
  - The flow: T_BoardLiquid_FlowNoise as the shade it makes, 64 x 64, one byte a texel, 255 being FLOW_TOP.

Run with: tools/.venv/Scripts/python.exe -I tools/make_vials.py
"""
from pathlib import Path

import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
RADIUS, WIDE, TALL, PERIOD, JOIN = 1.04, 64, 256, 26.0, 5.0  # cm; the last JOIN cm fade into the next turn of the picture
SCALE, STRETCH, WARP, FREQUENCY, WIDTH = 1.2, 4.5, 1.3, 2.4, 1.8
PIXEL = 1 / 11.0  # a pixel of the PC's 1080-line screen on the board, cm: the lines' width is in pixels
FINE = 4


def hashed(x, y, z):
    h = (x.astype(np.uint32) * np.uint32(0x9E3779B9)) ^ (y.astype(np.uint32) * np.uint32(0x85EBCA6B)) ^ (z.astype(np.uint32) * np.uint32(0xC2B2AE35))
    h = (h ^ (h >> np.uint32(16))) * np.uint32(0x7FEB352D)
    h = (h ^ (h >> np.uint32(15))) * np.uint32(0x846CA68B)
    h ^= h >> np.uint32(16)
    return (h & np.uint32(0xFFFFFF)) / 16777215.0


def value(p):
    low = np.floor(p)
    part = p - low
    part = part * part * (3 - 2 * part)
    low = low.astype(np.int64)
    out = 0
    for corner in range(8):
        step = [corner & 1, corner >> 1 & 1, corner >> 2 & 1]
        weight = np.prod([part[..., i] if step[i] else 1 - part[..., i] for i in range(3)], 0)
        out = out + weight * hashed(*[(low[..., i] + step[i]) & 0xFFFFFFFF for i in range(3)])
    return out


def noise(p):
    return (0.5 * value(p) + 0.25 * value(p * 2.03) + 0.125 * value(p * 4.07)) * 8 / 7


def warped(p):
    for _ in range(2):
        moved = np.stack([noise(p0) for p0 in (p, p + [17.1, 31.7, 11.3], p + [47.2, 7.9, 23.5])], -1) * WARP if _ == 0 else \
            np.stack([noise(p1) for p1 in (p + moved, p + moved + [17.1, 31.7, 11.3], p + moved + [47.2, 7.9, 23.5])], -1) * WARP
    return noise(p + moved) * FREQUENCY


def veins(start):
    angle = (np.arange(WIDE * FINE) + 0.5) / (WIDE * FINE) * 2 * np.pi
    height = start + (np.arange(TALL * FINE) + 0.5) / (TALL * FINE) * PERIOD
    z, a = np.meshgrid(height, angle, indexing="ij")
    p = np.stack([np.sin(a) * RADIUS, np.cos(a) * RADIUS, z / STRETCH], -1) / SCALE
    v = warped(p)
    across = np.abs(np.roll(v, -1, 1) - np.roll(v, 1, 1)) / 2 * PIXEL / (2 * np.pi * RADIUS / (WIDE * FINE))
    up = np.abs(np.gradient(v, axis=0)) * PIXEL / (PERIOD / (TALL * FINE))
    step = np.maximum(across + up, 1e-4)
    part = v - np.floor(v)
    line = (1 - np.minimum(np.minimum(part, 1 - part) / (step * WIDTH), 1)) * np.minimum(0.75 / step, 1)
    return line.reshape(TALL, FINE, WIDE, FINE).mean((1, 3))


def main():
    here, before = veins(0), veins(-PERIOD)
    z = (np.arange(TALL) + 0.5) / TALL * PERIOD
    k = np.clip((z - (PERIOD - JOIN)) / JOIN, 0, 1)[:, None]
    picture = here * (1 - k) + before * k  # (its top runs into its own bottom)
    flow = np.asarray(Image.open(ROOT / "assets/ui_tex/board/T_BoardLiquid_FlowNoise.png").convert("RGB").getchannel("R").resize((64, 64), Image.BOX)).astype(float) / 255
    shade = (1 + 2 * (flow - 0.5) * 0.25) ** (1 / 2.2)  # (the material's shade is on light, the picture's on the screen's values)
    out = ROOT / "title/data/vials.bin"
    out.write_bytes(np.round(picture * 255).astype(np.uint8).tobytes() + np.round(shade / shade.max() * 255).astype(np.uint8).tobytes())
    print(f"{out}: {out.stat().st_size} bytes; FLOW_TOP {shade.max():.3f}; veins: mean {picture.mean():.3f}, most {picture.max():.3f}")
    Image.fromarray(np.round(picture[::-1] * 255).astype(np.uint8)).resize((256, 1024)).save(ROOT / "assets/compare/vial_veins.png")


main()
