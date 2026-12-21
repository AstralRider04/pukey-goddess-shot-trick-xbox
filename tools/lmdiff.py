# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Draws two scene files from the captures' cameras and says how much the pictures differ (for tools/lmpack.py: the same scene
with its lightmap pages packed again must draw the same).

usage: lmdiff.py A.pkl B.pkl CAPTURES --shots PREFIXES [--limit N] [--save DIR]"""
import argparse, json, os, sys
import numpy as np
import moderngl
from PIL import Image
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import compare


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("a"); parser.add_argument("b"); parser.add_argument("captures")
    parser.add_argument("--shots", required=True); parser.add_argument("--limit", type=int); parser.add_argument("--save")
    args = parser.parse_args()
    cameras = [c for c in map(json.loads, open(os.path.join(args.captures, "cameras.jsonl"), encoding="utf-8")) if c["shot"].startswith(tuple(args.shots.split(",")))]
    if args.limit and args.limit < len(cameras):
        cameras = [cameras[i] for i in np.linspace(0, len(cameras) - 1, args.limit).astype(int)]
    ctx = moderngl.create_standalone_context(require=430)
    W, H = Image.open(os.path.join(args.captures, cameras[0]["shot"] + ".png")).size
    render = [compare.renderer(ctx, compare.load(ctx, path), W, H) for path in (args.a, args.b)]
    rows = []
    for cam in cameras:
        a, b = (r(cam)[0].astype(int) for r in render)
        d = np.abs(a - b).max(2)
        rows.append((cam["shot"], float(np.abs(a - b).mean()), float((d > 8).mean() * 100), int(d.max()), a.astype("u1"), b.astype("u1"), d))
    print(f"{len(rows)} pictures: mean difference {np.mean([r[1] for r in rows]):.4f} of 255, "
          f"pixels differing by more than 8: mean {np.mean([r[2] for r in rows]):.4f}% worst {max(r[2] for r in rows):.4f}%, largest difference {max(r[3] for r in rows)}")
    rows.sort(key=lambda r: -r[2])
    print("worst:", ", ".join(f"{r[0]} {r[2]:.3f}% (max {r[3]})" for r in rows[:6]))
    if args.save:
        os.makedirs(args.save, exist_ok=True)
        for r in rows[:4]:
            heat = np.repeat(np.clip(r[6] * 8, 0, 255).astype("u1")[..., None], 3, 2)
            Image.fromarray(np.concatenate([r[4], r[5], heat], 1)).resize((W * 3 // 2, H // 2), Image.BOX).save(os.path.join(args.save, r[0] + ".png"))


if __name__ == "__main__":
    main()
