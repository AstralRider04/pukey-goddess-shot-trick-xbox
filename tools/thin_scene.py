# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Thins the models of a finished scene by how close the player gets to each: the shape (and the place of its pictures and light) moves
no further than PIXELS of a 480p screen, seen from the nearest place to stand or to play from. Vertices are left out, never moved, so
the light stays as it was baked. Light added over the rest, and the collision, stay whole.

The marks made by hand name triangles of the whole scene: matchbar.pkl is made from the whole bar first, then both are thinned.

usage: thin_scene.py WHOLE_BAR.pkl PARTS.pkl DUMP.json IN.pkl OUT.pkl [IN.pkl OUT.pkl ...]
  WHOLE_BAR.pkl  its floor says where one can stand
  PARTS.pkl      cook.py's parts.pkl, DUMP.json what it was cooked from: they say which model a triangle belongs to
Needs build/reduce (tools/simplify/reduce.cpp; tools/convert.py builds it)."""
import json, os, pickle, struct, subprocess, sys, tempfile
import numpy as np
from scipy.spatial import cKDTree
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_matchbar, nodraw, thin  # noqa: E402

PIXELS = 4.0
FINER = {"SM_Goblet1": 0.5,  # (dark streaks in its glass at 4)
         "SM_Hourglass01": 1.5, "SM_Parchment": 1.5, "British_Old_Empire_Money_16th_-_Set": 1.5}
PIXEL = 2 * np.tan(np.radians(80 / 2)) * 9 / 16 / 480  # metres a pixel covers, a metre away, at the widest view (80 degrees, 16:9)
CLOSEST = 0.3                                          # metres: the walker's radius
COMES_CLOSE = {"DrinkBoard": 1.0}                      # metres: the chain shelf hangs under the roof and comes down in a match
GRID = 0.1                                             # metres between the places to stand
REDUCE = os.path.join(thin.ROOT, "build", "reduce")


def places(path):
    """Where the player's eyes can be."""
    scene = nodraw.Scene(path)
    collision = np.frombuffer(scene.bytes(b"COLL")[4:], "<f4").reshape(-1, 3, 3)
    spawn = np.array(struct.unpack_from("<3f", scene.bytes(b"SPWN")))
    walking = nodraw.walkable_eyes(nodraw.Collision(collision), [spawn, np.array(nodraw.DOOR_EYE)], GRID)
    return np.array(walking + [np.array(eye) for eye in (nodraw.SEAT_EYE, nodraw.STOOL_EYE, *make_matchbar.POSES)])


class Models:
    """Which part of the cooked scene a triangle comes from, and that part's name and mesh."""
    def __init__(self, parts_path, dump_path):
        with open(parts_path, "rb") as f:
            parts = pickle.load(f)[0]
        with open(dump_path, encoding="utf-8") as f:
            meshes = {c["name"].split(".", 1)[-1]: c["mesh"].split("/")[-1].split(".")[0] for c in json.load(f)["meshes"] if c.get("mesh")}
        self.names = [part["component"] for part in parts]
        self.meshes = [meshes.get(part["name"], "") for part in parts]
        missing = set(FINER) - set(self.meshes)
        if missing:
            raise SystemExit(f"no such models in {dump_path}: {', '.join(sorted(missing))}")
        centres = [p["position"][p["indices"]].mean(1) for part in parts for p in part["prims"]]
        owners = [i for i, part in enumerate(parts) for _ in part["prims"]]
        self.owner = np.repeat(owners, [len(c) for c in centres])
        self.tree = cKDTree(np.concatenate(centres))

    def of(self, corners):
        distance, nearest = self.tree.query(corners.mean(1), workers=4)
        if distance.max() > 0.002:
            raise SystemExit(f"{int((distance > 0.002).sum())} triangles belong to no model: the parts are another cook's")
        return self.owner[nearest]


def in_metres(uv, where, triangles, draw_of_triangle, draw_of_vertex, count):
    """Texture coordinates in metres on the surface: scaled draw by draw by how far a step in them goes."""
    def sides(values):
        return np.bincount(draw_of_triangle, np.linalg.norm(values[triangles[:, [1, 2, 0]]] - values[triangles], axis=2).sum(1), count)
    length, step = sides(where), sides(uv)
    return uv * np.where(step > 1e-6, length / np.maximum(step, 1e-6), 0)[draw_of_vertex, None].astype("f4")


def reduce(models):
    """[(error, vertices, triangles)] -> the triangles left of each."""
    with tempfile.TemporaryDirectory(dir=os.path.join(thin.ROOT, "build")) as work:
        source, target = os.path.join(work, "in.bin"), os.path.join(work, "out.bin")
        with open(source, "wb") as f:
            f.write(struct.pack("<I", len(models)))
            for error, vertices, triangles in models:
                f.write(struct.pack("<fII", error, len(vertices), triangles.size) + vertices.astype("<f4").tobytes() + triangles.astype("<u4").tobytes())
        run = subprocess.run(["wsl", "-d", "Ubuntu", "--", *map(thin.wsl_path, (REDUCE, source, target))], capture_output=True, text=True,
                             stdin=subprocess.DEVNULL, env=dict(os.environ, MSYS_NO_PATHCONV="1"))
        if run.returncode:
            raise RuntimeError(run.stderr)
        with open(target, "rb") as f:
            data = f.read()
    left, at = [], 0
    for _ in models:
        size = struct.unpack_from("<I", data, at)[0]
        left.append(np.frombuffer(data, "<u4", size, at + 4).astype(np.int64).reshape(-1, 3))
        at += 4 + 4 * size
    return left


def thin_scene(path, out, models, eyes):
    scene = nodraw.Scene(path)
    draws = scene.draws()
    count = len(draws)
    stored = np.frombuffer(scene.bytes(b"VERT"), "<i2").reshape(-1, 8)
    indices = np.frombuffer(scene.bytes(b"INDX"), "<u2").astype(np.int64)
    materials = np.frombuffer(scene.bytes(b"MATL"), np.dtype([("texture", "<i2"), ("flags", "<u2"), ("cut", "<f4"), ("colour", "u1", 4)]))

    where, colour, light = (np.zeros((len(stored), n), "f4") for n in (3, 2, 2))
    draw_of_vertex, triangles = np.zeros(len(stored), int), []
    for i, draw in enumerate(draws):
        its = slice(draw["first_vertex"], draw["first_vertex"] + draw["vertex_count"])
        draw_of_vertex[its] = i
        for values, columns, name in ((where, slice(0, 3), ""), (colour, slice(4, 6), "uv_"), (light, slice(6, 8), "light_")):
            values[its] = stored[its, columns] * draw[name + "scale"] + draw[name + "origin"]
        triangles.append(indices[draw["first_index"]:draw["first_index"] + draw["index_count"]].reshape(-1, 3) + draw["first_vertex"])
    draw_of = np.repeat(np.arange(count), [len(t) for t in triangles])
    triangles = np.concatenate(triangles)
    colour, light = (in_metres(uv, where, triangles, draw_of, draw_of_vertex, count) for uv in (colour, light))

    added = materials["flags"][draws["material"][draw_of]] & make_matchbar.ADDED != 0
    solid = triangles[~added]
    owner = models.of(where[solid])
    vertices_of, work = [], []
    for part in np.unique(owner):
        used, local = np.unique(solid[owner == part], return_inverse=True)
        near = next((metres for name, metres in COMES_CLOSE.items() if name in models.names[part]), max(eyes.query(where[used])[0].min(), CLOSEST))
        vertices_of.append(used)
        work.append((FINER.get(models.meshes[part], PIXELS) * PIXEL * near, np.hstack([where[used], colour[used], light[used]]), local.reshape(-1, 3)))
    left = np.concatenate([triangles[added]] + [used[t] for used, t in zip(vertices_of, reduce(work))])

    draw_of_left = draw_of_vertex[left[:, 0]]
    order = np.argsort(draw_of_left, kind="stable")
    left, draw_of_left = left[order], draw_of_left[order]
    new_draws, new_vertices, new_indices = [], [], []
    vertex_count = index_count = 0
    for i in range(count):
        corners = left[np.searchsorted(draw_of_left, i):np.searchsorted(draw_of_left, i, "right")].reshape(-1)
        if not len(corners):
            continue
        used, first, number = np.unique(corners, return_index=True, return_inverse=True)
        by_use = np.argsort(first)  # the vertices in the order the triangles ask for them
        used = used[by_use]
        draw = draws[i].copy()
        draw["first_vertex"], draw["vertex_count"], draw["first_index"], draw["index_count"] = vertex_count, len(used), index_count, len(corners)
        draw["box"] = np.concatenate([where[used].min(0) - 1e-3, where[used].max(0) + 1e-3])
        new_draws.append(draw)
        new_vertices.append(stored[used])
        new_indices.append(np.argsort(by_use)[number].astype("<u2"))
        vertex_count += len(used)
        index_count += len(corners)

    payload = {tag: scene.bytes(tag) for tag in nodraw.ORDER if tag not in (b"TEXR", b"TDAT")}
    payload[b"VERT"] = np.concatenate(new_vertices).tobytes()
    payload[b"INDX"] = np.concatenate(new_indices).tobytes()
    payload[b"DRAW"] = np.array(new_draws, draws.dtype).tobytes()
    records = scene.bytes(b"TEXR")
    textures = []
    for at in range(0, len(records), 20):
        form, width, height, levels, _, offset, size = struct.unpack_from("<IHHHHII", records, at)
        textures.append((form, width, height, levels, scene.data[offset:offset + size]))
    nodraw.write_scene(out, payload, textures)
    print(f"{path}: {len(triangles)} -> {len(left)} triangles, {len(stored)} -> {vertex_count} vertices, {count} -> {len(new_draws)} draws")


def main(whole, parts, dump, *files):
    eyes, models = cKDTree(places(whole)), Models(parts, dump)
    for path, out in zip(files[::2], files[1::2]):
        thin_scene(path, out, models, eyes)


if __name__ == "__main__":
    if len(sys.argv) < 6 or len(sys.argv) % 2:
        sys.exit(__doc__)
    main(*sys.argv[1:])
