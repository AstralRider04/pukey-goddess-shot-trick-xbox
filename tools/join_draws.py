# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Joins the draws of a finished scene that have the same texture, lightmap page and material, so that a frame has fewer of them. The picture
stays the same: no triangle is added, moved or left out. A joined draw is sent whole when any part of it is in view, so two are joined only
where that costs less time than the draw it saves, over views from where the player stands. For a scene to walk in it also puts
the triangles of each draw in parts, and writes which of them can be seen from each piece of the floor (see_from.py).

The last step for a scene: make_glow.py and the marks made by hand need the draws as they were cooked.

usage: join_draws.py walk|match IN.pkl OUT.pkl"""
import os, struct, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import make_glow, make_matchbar, nodraw, see_from  # noqa: E402

DRAW_TIME, TRIANGLE_TIME = 14.0, 0.052  # microseconds on the console (its speed test of 2026-12-20)
MOST_VERTICES = 256 * 1024 // 16        # PIECE_VERTICES in title/src/graphics/scene.cpp
FINEST = 1 / 32                         # texels: the largest step between two texture coordinates of a joined draw
MASKED = 1
PLACES, TURNS = 120, 12                 # the views it is judged by


def views(kind, scene):
    """The planes (views x 5 x 4) of what the camera sees, widescreen, how many triangles of each
    draw can be seen from each view's place, and the floor."""
    if kind == "match":
        eyes, turns, across = [np.array(p) for p in make_matchbar.POSES], [(0.0, 0.0), (0.0, -0.26), (0.0, 0.1)], 70
        floor, reach = None, np.tile(scene.draws()["index_count"] // 3, (len(eyes), 1))
    else:
        floor, walking = see_from.look(scene)
        eyes = [walking[i] for i in np.random.default_rng(1).choice(len(walking) - 1, PLACES, replace=False)] + [walking[-1]]
        turns, across = [(2 * np.pi * i / TURNS, pitch) for i in range(TURNS) for pitch in (-0.2, 0.0)], 80
        starts = scene.draws()["first_index"] // 3
        reach = np.array([np.add.reduceat(floor.sees[floor.of(eye)], starts, dtype=int) for eye in eyes])
    side = np.tan(np.radians(across / 2))
    planes = []
    for eye in eyes:
        for yaw, pitch in turns:
            ahead = np.array([-np.sin(yaw) * np.cos(pitch), np.sin(pitch), -np.cos(yaw) * np.cos(pitch)])
            right = np.array([np.cos(yaw), 0, -np.sin(yaw)])
            up = np.cross(right, ahead)
            normals = np.array([ahead, ahead * side + right, ahead * side - right, ahead * side * 9 / 16 + up, ahead * side * 9 / 16 - up])
            planes.append(np.hstack([normals, -(normals @ eye)[:, None]]))
    return np.array(planes), np.repeat(reach, len(turns), axis=0), floor


def seen(planes, low, high):
    """Views x boxes: whether the box is at least partly in view, judged as the title does (Visible in scene.cpp)."""
    inside = np.ones((len(planes), len(low)), bool)
    for k in range(planes.shape[1]):
        n = planes[:, k]
        inside &= np.maximum(n[:, None, :3] * low, n[:, None, :3] * high).sum(2) + n[:, 3:] >= 0
    return inside


def join(members, boxes, vertices, fits, planes, reach, weights):
    """Lists of the draws to be one: the best pair first, until no pair saves time."""
    groups = [[m] for m in members]
    low, high, corners = boxes[members, :3].copy(), boxes[members, 3:].copy(), vertices[members].copy()
    reach = reach[:, members].copy()
    cost = lambda lo, hi, sent: weights @ (seen(planes, lo, hi) * ((sent > 0) * DRAW_TIME + TRIANGLE_TIME * sent))  # noqa: E731
    alone = cost(low, high, reach)
    alive = np.ones(len(members), bool)

    def gains(i):
        gain = alone[i] + alone - cost(np.minimum(low, low[i]), np.maximum(high, high[i]), reach + reach[:, [i]])
        gain[~alive | (corners + corners[i] > MOST_VERTICES)] = -np.inf
        gain[i] = -np.inf
        return gain
    table = np.array([gains(i) for i in range(len(members))])
    while True:
        i, j = np.unravel_index(np.argmax(table), table.shape)
        if table[i, j] <= 0:
            return [group for group, there in zip(groups, alive) if there]
        if not fits(groups[i] + groups[j]):
            table[i, j] = table[j, i] = -np.inf
            continue
        groups[i] += groups[j]
        low[i], high[i] = np.minimum(low[i], low[j]), np.maximum(high[i], high[j])
        reach[:, i] += reach[:, j]
        corners[i] += corners[j]
        alive[j] = False
        alone[i] = cost(low[[i]], high[[i]], reach[:, [i]])[0]
        table[j], table[:, j] = -np.inf, -np.inf
        table[i] = gains(i)
        table[:, i] = table[i]


def main(kind, path, out):
    scene = nodraw.Scene(path)
    draws = scene.draws()
    stored = np.frombuffer(scene.bytes(b"VERT"), "<i2").reshape(-1, 8)
    indices = np.frombuffer(scene.bytes(b"INDX"), "<u2")
    raw, textures = scene.bytes(b"MATL"), scene.textures()
    materials = [struct.unpack_from("<hHf4B", raw, 12 * i) for i in range(len(raw) // 12)]

    # What moves or hides by itself is found by its box (the chain shelf, a painting's canvas): it is joined with nothing outside that box.
    own = [(np.array(low) + 0.01, np.array(high) - 0.01) for low, high in make_glow.boxes()]
    own.append((np.array(make_matchbar.SHELF_LOW), np.array(make_matchbar.SHELF_HIGH)))
    inside = np.array([(draws["box"][:, :3] >= low).all(1) & (draws["box"][:, 3:] <= high).all(1) for low, high in own]).T

    uvs = [stored[d["first_vertex"]:d["first_vertex"] + d["vertex_count"], 4:6] * d["uv_scale"].astype(float) + d["uv_origin"] for d in draws]
    uvs = [uv - np.floor(uv.min(0)) for uv in uvs]  # (the pictures repeat: whole turns of them change nothing)
    uv_low, uv_high = np.array([uv.min(0) for uv in uvs]), np.array([uv.max(0) for uv in uvs])
    texels = np.array([textures[materials[m][0]][1:3] if materials[m][0] >= 0 else (0, 0) for m in draws["material"]])

    def fits(members):
        return ((uv_high[members].max(0) - uv_low[members].min(0)) / 65534 * texels[members[0]] <= FINEST).all()

    alike = {}
    numbers = np.hstack([draws[name] for name in ("origin", "scale", "light_origin", "light_scale")])
    for i, draw in enumerate(draws):
        texture, flags, cut, *colour = materials[draw["material"]]
        alike.setdefault((texture, int(draw["page"]), flags, cut if flags & MASKED else 0, tuple(colour) if texture < 0 else (), tuple(inside[i]),
                          numbers[i].tobytes()), []).append(i)
    planes, reach, floor = views(kind, scene)
    sent = seen(planes, draws["box"][:, :3].astype(float), draws["box"][:, 3:].astype(float))
    shown = sent & (reach > 0)
    weights = shown.sum(1) / shown.sum()  # the fuller a view, the more it counts
    boxes, triangles = draws["box"].astype(float), draws["index_count"] // 3
    groups = [group for members in alike.values()
              for group in join(np.array(members), boxes, draws["vertex_count"].astype(int), fits, planes, reach, weights)]
    groups.sort(key=min)

    new_draws, new_vertices, new_indices, vertex_count, index_count = [], [], [], 0, 0
    for group in groups:
        draw = draws[group[0]].copy()
        if len(group) > 1:
            low, high = uv_low[group].min(0), uv_high[group].max(0)
            draw["uv_origin"], draw["uv_scale"] = (low + high) / 2, np.maximum((high - low) / 2, 1e-6) / 32767
        count = 0
        corners = []
        for i in group:
            of = draws[i]
            vertices = stored[of["first_vertex"]:of["first_vertex"] + of["vertex_count"]].copy()
            if len(group) > 1:
                vertices[:, 4:6] = np.clip(np.round((uvs[i] - draw["uv_origin"]) / draw["uv_scale"]), -32767, 32767)
            new_vertices.append(vertices)
            corners.append(indices[of["first_index"]:of["first_index"] + of["index_count"]] + np.uint16(count))
            count += len(vertices)
        corners = np.concatenate(corners)
        draw["first_vertex"], draw["vertex_count"], draw["first_index"], draw["index_count"] = vertex_count, count, index_count, len(corners)
        draw["box"] = np.concatenate([draws["box"][group, :3].min(0), draws["box"][group, 3:].max(0)])
        new_draws.append(draw)
        new_indices.append(corners)
        vertex_count += count
        index_count += len(corners)
    new = np.array(new_draws, draws.dtype)

    payload = {tag: scene.bytes(tag) for tag in nodraw.ORDER if tag not in (b"TEXR", b"TDAT")}
    payload[b"VERT"], payload[b"DRAW"] = np.concatenate(new_vertices).tobytes(), new.tobytes()
    joined = np.concatenate(new_indices).astype("<u2").reshape(-1, 3)
    if floor is not None:
        came_from = np.concatenate([np.arange(draws[i]["first_index"] // 3, (draws[i]["first_index"] + draws[i]["index_count"]) // 3) for group in groups for i in group])
        order, ends, part_sees = see_from.parts(floor.sees[:, came_from], np.repeat(np.arange(len(new)), new["index_count"] // 3))
        joined = joined[order]
        payload[nodraw.SEEN] = floor.section(ends * 3, part_sees)
        sizes = np.diff(ends, prepend=0)
        print(f"{len(ends)} parts in {len(part_sees)} cells: from a cell {(part_sees @ sizes).mean():.0f} triangles can be seen, {(floor.sees.sum(1)).mean():.0f} at best")
    payload[b"INDX"] = joined.tobytes()
    payload[b"INDX"] += b"\0" * (-len(payload[b"INDX"]) % 4)
    nodraw.write_scene(out, payload, [(*t[:4], scene.data[t[5]:t[5] + t[6]]) for t in textures])
    before, after = reach, np.array([reach[:, group].sum(1) for group in groups]).T
    there = seen(planes, new["box"][:, :3].astype(float), new["box"][:, 3:].astype(float))
    print(f"{path}: {len(draws)} -> {len(new)} draws. In a view, on average and at most:")
    for name, count, size in (("as it was", sent, sent * triangles), ("without the hidden", shown, sent * before), ("and joined", there & (after > 0), there * after)):
        print(f"  {name:20} draws {count.sum(1).mean():4.0f} {count.sum(1).max():4}, triangles {size.sum(1).mean():7.0f} {size.sum(1).max():7}")


if __name__ == "__main__":
    if len(sys.argv) != 4 or sys.argv[1] not in ("walk", "match"):
        sys.exit(__doc__)
    main(*sys.argv[1:])
