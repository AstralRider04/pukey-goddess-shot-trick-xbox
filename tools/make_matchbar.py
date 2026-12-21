# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""The bar as a match sees it: bar.pkl without what none of the match's cameras can see (its triangles, and the textures, lightmap pages and vertices only
they used). The title loads it for the length of a match, so that the match has that memory. Run it on the whole bar, after every change of it,
and then thin_scene.py on both: the marks made by hand name triangles of the whole one.
usage: make_matchbar.py assets/cooked/bar_whole.pkl assets/cooked/matchbar_whole.pkl"""
import hashlib, os, struct, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import lmpack, nodraw

# title/src/game/battle.cpp's places of the camera (BOTTLE, LOCKED, SEAT, CLOSE in 16:9 and in 4:3, BAR, TIP, the pick's offset from LOCKED and from SEAT, a lean's
# furthest, the look at the scoreboard). It looks along -Z, level or up to 15 degrees down, 70 degrees across.
POSES = [(0, 1.70, 0.40), (0, 1.648, 0.207), (0, 1.65, 0.02), (-0.55, 1.90, -0.98), (-0.36, 1.90, -0.98), (0, 1.50, 0.20), (0, 1.635, -0.25),
         (0, 1.448, 0.007), (0, 1.45, -0.18), (0, 1.65, 0.21), (0.60, 1.75, -0.63)]
MOVES = [(0, 1), (1, 2), (2, 3), (2, 4), (5, 2), (0, 6), (2, 8)]  # it goes from one to the other
# What the scan may not judge by its place in the file: the shelf of the bottles (battle.cpp's SHELF_LOW and SHELF_HIGH), which comes down from out of
# sight in a match, and light added over what is drawn already. They hide nothing from the scan, and all of them stays.
SHELF_LOW, SHELF_HIGH, ADDED = (-0.33, 3.0, -1.47), (0.33, 4.75, -1.33), 4
SHAKE = (-0.10, 0, 0.10)                                         # (and a few centimetres up and down, to be safe)


def eyes():
    places = [np.array(p) for p in POSES]
    places += [np.array(POSES[a]) * (1 - t) + np.array(POSES[b]) * t for a, b in MOVES for t in np.linspace(0, 1, 9)[1:-1]]
    return [p + (x, y, 0) for p in places for x in SHAKE for y in (-0.04, 0, 0.04)]


def faces():
    """Square views of 92 degrees: wider and taller than both screens' at every tilt."""
    out = []
    for yaw in (0.0, -0.12, 0.12):
        for pitch in (0.0, -0.31):
            forward = (np.sin(yaw) * np.cos(pitch), np.sin(pitch), -np.cos(yaw) * np.cos(pitch))
            out.append((forward, (np.sin(yaw) * -np.sin(pitch), np.cos(pitch), np.cos(yaw) * np.sin(pitch))))
    return out


def main(path, out):
    scene = nodraw.Scene(path)
    corners, draw_of, numbers, uvs = nodraw.triangles_of(scene)[:4]
    cache = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "assets", "matchbar_seen.npz")  # (minutes of work: kept while bar.pkl's triangles stay the same)
    mark = hashlib.sha1(corners.tobytes()).hexdigest()
    seen = None
    if os.path.exists(cache):
        held = np.load(cache)
        seen = held["seen"] if str(held["mark"]) == mark else None
    raw, draws, draw_of = scene.bytes(b"MATL"), scene.draws(), np.asarray(draw_of)
    materials = [struct.unpack_from("<hHf4B", raw, 12 * i) for i in range(len(raw) // 12)]
    always = (draws["box"][:, :3] >= SHELF_LOW).all(1) & (draws["box"][:, 3:] <= SHELF_HIGH).all(1)
    always |= np.array([materials[m][1] & ADDED != 0 for m in draws["material"]])
    always = always[draw_of]
    if seen is None:
        nodraw.FACES = faces()
        seen = always.copy()
        seen[~always] = nodraw.seen_triangles(scene, corners[~always], uvs[~always], draw_of[~always], draws, materials, eyes(), 1600)
        np.savez_compressed(cache, seen=seen, mark=mark)
    keep = nodraw.dilate(seen, numbers)
    print(f"{int(seen.sum())} triangles seen, {int(keep.sum())} kept with their neighbours, of {len(keep)}")
    loose = out + ".loose"
    nodraw.remove(path, scene, keep, loose, np.zeros((1, 3)), 1e-6)  # (and without the collision: nobody walks in a match)
    marks = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "tools", "marks", "matchbar.json")
    if os.path.exists(marks):  # the faces marked by hand in the viewer
        nodraw.drop_marked(loose, marks, loose)
    lmpack.pack(loose, out)  # the light of what is left, moved together in whole blocks
    os.remove(loose)


if __name__ == "__main__":
    main(*sys.argv[1:3])
