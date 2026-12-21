# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes title/data/look.bin: the colour tables and the smoke of the levels' looks (DA_LevelLook_L2 to _L4).

The game's tables are 64 x 64 x 64, laid out as 8 x 8 tiles (red across, green down, blue by tile). Here each is 32 x 32 x 32, RGBA, blue
slowest, its texel i holding the table's value at (i + 0.5) / 32: the GPU reads a 3D texture at the colour itself, with no half-texel step.

What the material does besides the table is read from its compiled shader (docs/look.md). All of it is on the screen's values, in this order:
  - BasePreGain / FamPreGain: the colour times this;
  - SatCopy (amount, scale, offset) with its tint and offset: a blurred copy of the picture, enlarged 2.9 %, laid over it by the "hue" blend
    that much. Here the copy is the pixel itself (no blur, no enlarging), so it goes into the table;
  - the table;
  - Smoke (amount, speed, warp, the picture's mean): SmokeTint x amount x the picture, added (look.cpp warps it);
  - Grain (amount, size, colour): a still noise by the "overlay" blend. Its mean goes into the table; what is left is drawn by look.cpp.

  - Level 3: ScreenPink laid over by "overlay" before the table, through a picture of the windows and shelves; after it Smoke2 (the same smoke,
    only behind Femme) and the marbled edges. Level 4: a picture of coloured blobs by "overlay" and a curve in 14 steps before the table; after
    it the raw picture as a mosaic round the edge.

What lies over the picture before the table changes from place to place. look.cpp lays it over the picture itself, from a small grid of how far each
place moves a colour: level 3's pink and level 4's blobs.

While walking round the bar other settings hold (MI_PP_LevelLook_L*_Search): the place's table is mixed by LutMix at levels 2 and 3. At level 4
Femme takes no table: she keeps the picture's colours x FamOriginalGrade (its fourth value the saturation).

The file: ten tables (L2 in a match, then walking: place, Femme; L3 the same; L4: place, Femme), the smoke (256 x 128, one byte), the grain (128 x 128, RGBA), the edges (256 x 256, RGBA, multiplied by their alpha), the pink's and
the blobs' moves (33 x 19 of three bytes each, from the top left). Then the ten tables again at 16 x 16 x 16: an eighth of the memory to read from, which the
console is much quicker with. Their values are fitted, not sampled, so that what lies between them comes out right.

Run with: tools/.venv/Scripts/python.exe -I tools/make_look.py
"""
import json
from pathlib import Path

import numpy as np
from PIL import Image
from scipy import sparse
from scipy.sparse.linalg import lsqr

ROOT = Path(__file__).resolve().parent.parent
PICTURES = ROOT / "assets/ui_tex/levellook"
MATERIALS = ROOT / "assets/ui_json/levellook"
SIZE = 32
SMALL = 16
SMOKE = (256, 128)
GRAIN = 128
GRID = (33, 19)


def overlay(base, top):
    return np.where(base <= 0.5, 2 * base * top, 1 - 2 * (1 - base) * (1 - top))


def hue(base, top):
    """The "hue" blend: top's hue with base's saturation and lightness."""
    weights = np.array([0.3, 0.59, 0.11])
    low, high = top.min(-1, keepdims=True), top.max(-1, keepdims=True)
    spread = base.max(-1, keepdims=True) - base.min(-1, keepdims=True)
    out = np.where(high - low > 1e-6, (top - low) * spread / np.maximum(high - low, 1e-6), 0)
    light = (base @ weights)[..., None]
    out = out + light - (out @ weights)[..., None]
    low = out.min(-1, keepdims=True)
    out = np.where(low < 0, light + (out - light) * light / np.maximum(light - low, 1e-6), out)
    high = out.max(-1, keepdims=True)
    out = np.where(high > 1, light + (out - light) * (1 - light) / np.maximum(high - light, 1e-6), out)
    return np.clip(out, 0, 1)


def grain_picture(p):
    """As it falls on a 480-line screen (a texel is a 1080-line screen's pixel there): about its mean, half grey being no change."""
    g = np.asarray(Image.open(PICTURES / "T_LevelLook_Grain.png").convert("L")).astype(float) / 255
    moved = [np.roll(g, (-round(v * 1024), -round(u * 1024)), (0, 1)) for u, v in ((0.168945, 0.299805), (0.409180, 0.069336), (0.059570, 0.491211))]
    amount, _, colour = p["Grain"][:3]
    noise = np.stack([g + (m - g) * colour for m in moved], -1)
    small = np.stack([np.asarray(Image.fromarray(noise[..., c].astype(np.float32)).resize((341, 455), Image.BOX)) for c in range(3)], -1)
    small = small[:GRAIN, :GRAIN]
    data = np.full((GRAIN, GRAIN, 4), 255, np.uint8)
    # Blended as 2 x the screen x this: 0.5 + amount x (noise - mean).
    data[..., :3] = np.round(np.clip(0.5 + amount * (small - small.mean()), 0, 1) * 255)
    return g.mean(), data


def parameters(level, walking=False):
    out = parameters(level) if walking else {}
    for export in json.loads((MATERIALS / f"MI_PP_LevelLook_L{level}{'_Search' if walking else ''}.json").read_text(encoding="utf-8")):
        properties = export.get("Properties") or {}
        for kind in ("ScalarParameterValues", "VectorParameterValues"):
            for value in properties.get(kind, []):
                v = value["ParameterValue"]
                out[value["ParameterInfo"]["Name"]] = [v[c] for c in "RGBA"] if isinstance(v, dict) else v
        for value in (properties.get("StaticParametersRuntime") or {}).get("StaticSwitchParameters", []):
            out[value["ParameterInfo"]["Name"]] = value["Value"]
    return out


def steps(v):
    """Level 4's curve, then 14 steps."""
    x = np.clip(v, 0, 1) * 255
    part = lambda low, wide: np.clip((x - low) / wide, 0, 1)
    y = np.floor(63 * part(33, 18) - 5 * part(51, 45) + 70 * part(96, 31) + 70 * part(127, 63) + 57 * part(190, 65)) / 255
    return np.clip(np.floor(np.clip(y, 0, 1) * 14) / 13, 0, 1)


def grid_of(name, channels):
    picture = Image.open(PICTURES / f"T_LevelLook_{name}.png").convert(channels)
    out = []
    for band in picture.split():
        a = np.asarray(band).astype(float) / 255
        high, wide = a.shape
        ys, xs = np.linspace(0, high - 1, GRID[1]), np.linspace(0, wide - 1, GRID[0])
        reach = high // GRID[1] // 2
        out.append([[a[max(0, int(y) - reach):int(y) + reach + 1, max(0, int(x) - reach):int(x) + reach + 1].mean() for x in xs] for y in ys])
    return np.array(out).transpose(1, 2, 0)


def moves(colour, alpha):
    """How far an overlay moves a picture's colour c, per channel: it is c + min(c, 1 - c) x alpha x (2 x colour - 1). 127.5 is none."""
    return np.round(((2 * colour - 1) * alpha + 1) / 2 * 255)


def edges(p):
    a = np.asarray(Image.open(PICTURES / "T_LevelLook_Smoke_L3.png").convert("RGB").resize((256, 256), Image.BOX)).astype(float) / 255
    white, marble = a[..., :1] * p["EdgeOpacity"][0], a[..., 1:2] * p["EdgeOpacity"][1]
    low, high = np.array(p["EdgeMarbleLow"][:3]), np.array(p["EdgeMarbleHigh"][:3])
    colour = np.array(p["EdgeWhite"][:3]) * white * (1 - marble) + (low + (high - low) * a[..., 2:]) * marble
    return np.round(np.concatenate([colour, 1 - (1 - white) * (1 - marble)], -1) * 255).astype(np.uint8)


def table(level, which, p, grain):
    flat = np.asarray(Image.open(PICTURES / f"T_LevelLook_LUT_L{level}_{which}.png").convert("RGB")).astype(float) / 255
    cube = np.empty((64, 64, 64, 3))
    for blue in range(64):
        y, x = blue // 8 * 64, blue % 8 * 64
        cube[blue] = flat[y:y + 64, x:x + 64]
    axis = (np.arange(SIZE) + 0.5) / SIZE
    b, g, r = np.meshgrid(axis, axis, axis, indexing="ij")
    colour = np.stack([r, g, b], -1)
    data = np.full((SIZE, SIZE, SIZE, 4), 255, np.uint8)
    if which == "Fam" and p.get("PartStrength", [0] * 4)[3] >= 0.5:
        *tint, saturation = p["FamOriginalGrade"]
        colour = np.clip(colour * np.array(tint), 0, 1)
        light = (colour @ np.array([0.2126, 0.7152, 0.0722]))[..., None]
        data[..., :3] = np.round(np.clip(light + (colour - light) * saturation, 0, 1) * 255)
        return data
    if which == "BG":
        colour = np.clip(colour * p.get("BasePreGain", 1), 0, 1)
    if p.get("UseCurvePosterize"):
        colour = steps(colour)
    if which == "Fam" and p.get("UseFamPreGain"):
        colour = np.clip(colour * p.get("FamPreGain", 1), 0, 1)
    if p.get("UseSatCopy"):
        copy = np.clip(colour * np.array(p["SatCopyTint"][:3]) + np.array(p["SatCopyOffset"][:3]), 0, 1)
        colour = colour + (hue(colour, copy) - colour) * p["SatCopy"][0]
    at = colour * 63
    low = np.minimum(at.astype(int), 62)
    part = at - low
    out = np.zeros_like(colour)
    for corner in range(8):
        step = np.array([corner & 1, corner >> 1 & 1, corner >> 2 & 1])
        weight = np.prod(np.where(step, part, 1 - part), -1)
        i = low + step
        out += weight[..., None] * cube[i[..., 2], i[..., 1], i[..., 0]]
    if which == "BG":
        out = colour + (out - colour) * p.get("LutMix", 1)
    if p.get("UseGrain"):
        out += (overlay(out, grain) - out) * p["Grain"][0]
    data[..., :3] = np.round(np.clip(out, 0, 1) * 255)
    return data


def reading(colours, size):
    """What the GPU takes of each value of a size-cubed table for these colours, as a matrix."""
    at = np.clip(colours * size - 0.5, 0, size - 1)
    low = np.minimum(at.astype(int), size - 2)
    part = at - low
    rows, columns, weights = [], [], []
    for corner in range(8):
        step = np.array([corner & 1, corner >> 1 & 1, corner >> 2 & 1])
        weights.append(np.prod(np.where(step, part, 1 - part), -1))
        rows.append(np.arange(len(colours)))
        columns.append((low + step) @ np.array([1, size, size * size]))
    return sparse.csr_matrix((np.concatenate(weights), (np.concatenate(rows), np.concatenate(columns))), (len(colours), size ** 3))


def fitting():
    """The colours to fit the small tables by (the bar's are dark and not far from grey, a third are any), and the matrices for them."""
    random = np.random.default_rng(1)
    light = random.random((60000, 1)) ** 2.5
    colours = np.clip(np.concatenate([light * (1 + random.normal(0, 0.35, (60000, 3))), random.random((25000, 3))]), 0, 1)
    axis = (np.arange(SMALL) + 0.5) / SMALL
    b, g, r = np.meshgrid(axis, axis, axis, indexing="ij")
    small = reading(colours, SMALL)
    return (reading(colours, SIZE), small, reading(np.stack([r, g, b], -1).reshape(-1, 3), SIZE),
            sparse.vstack([small, sparse.identity(SMALL ** 3) * 0.15]).tocsr())


def smaller(large, matrices):
    """The table at SMALL cubed that reads most like the large one."""
    from_large, from_small, sampled, system = matrices
    values = large[..., :3].reshape(-1, 3).astype(float)
    start, wanted = sampled @ values, from_large @ values
    nothing = np.zeros(SMALL ** 3)
    fitted = [start[:, c] + lsqr(system, np.concatenate([wanted[:, c] - from_small @ start[:, c], nothing]), iter_lim=150)[0] for c in range(3)]
    data = np.full((SMALL ** 3, 4), 255, np.uint8)
    data[:, :3] = np.round(np.clip(np.stack(fitted, -1), 0, 255))
    off = np.abs(from_small @ data[:, :3].astype(float) - wanted)
    return data, f"{off.mean():.2f} ({np.percentile(off, 99):.1f})"


def main():
    data, small, off, matrices = b"", b"", [], fitting()
    mean, grain = grain_picture(parameters(2))
    pink = parameters(3)["ScreenPink"]
    for level, walks in ((2, (False, True)), (3, (False, True)), (4, (False,))):
        for walking in walks:
            for which in ("BG", "Fam"):
                large = table(level, which, parameters(level, walking), mean)
                data += large.tobytes()
                values, apart = smaller(large, matrices)
                small += values.tobytes()
                off.append(apart)
    s = np.asarray(Image.open(PICTURES / "T_LevelLook_Smoke_L2.png").convert("RGBA").getchannel("R").resize(SMOKE, Image.LANCZOS)).astype(float) / 255
    data += np.round(s / s.max() * 255).astype(np.uint8).tobytes() + grain.tobytes() + edges(parameters(3)).tobytes()
    blobs = grid_of("Blobs_L4", "RGBA")
    for grid in (moves(np.array(pink[:3]), grid_of("Screen_L3", "L") * pink[3]), moves(blobs[..., :3], blobs[..., 3:])):
        data += grid.astype(np.uint8).tobytes()
    data += small
    print("the small tables are off by, in 255ths (99 % within):", ", ".join(off))
    p = parameters(2)
    amount, speed, warp, middle = p["Smoke"]
    lift = 1 + p["Grain"][0] * (2 * mean - 1)  # (the grain's mean falls on the smoke too)
    haze = {f"{level}{' walking' if walking else ''}": np.round(np.array(q["Smoke2Tint"][:3]) * q["Smoke2"][0] * s.max(), 4).tolist()
            for level, walking in ((3, False), (3, True), (4, True)) for q in (parameters(level, walking),)}
    out = ROOT / "title/data/look.bin"
    out.write_bytes(data)
    print(f"{out}: {len(data)} bytes; for look.cpp: SMOKE_TINT {np.round(np.array(p['SmokeTint'][:3]) * amount * s.max() * lift, 4)}, "
          f"the others' {haze}, SMOKE_MEAN {middle / s.max():.4f}, speed {speed}, warp {warp}; the grain {grain[..., 0].std():.2f} levels")


main()
