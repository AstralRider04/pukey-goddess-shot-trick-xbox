# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes SCENE.glow from SCENE.pkl: the things the player can use, each as one light mesh for the outline round it. DrawSceneGlow
(title/src/graphics/scene.cpp) draws a thing some thirty times a frame, and only its shape matters there: the parts are joined, and flat parts and gentle
curves get fewer triangles, no further than MOST from the real shape. Open edges are kept. From one
side a thing shows a third of itself: in the bar each has VIEWS lists of its triangles, what is seen from the places to stand in each twelfth of
the circle round it. Each list is in parts of up to PART triangles, so that those off the screen are not drawn, in an order that uses the
console's vertex cache well. Make it again when SCENE.pkl changes.

Usage: make_glow.py title/data/bar.pkl [title/data/restroom.pkl ...]

File (little endian): "GLW3", u32 things; for each: f32 low[3], high[3] (the box in title/src/game/search.cpp, which names it), f32 origin[3], scale[3],
u32 vertices, indices, parts, then VIEWS times u32 first part, parts (the view is floor((atan2(x, z) / pi + 1) / 2 x VIEWS), x and z from the
origin to the eye); the parts (f32 low[3], high[3], u32 first index, indices); the vertices (i16 x, y, z, 0); the indices (u16, padded
to 4 bytes)."""
import math, os, re, struct, sys
from concurrent.futures import ProcessPoolExecutor
import numpy as np
import pymeshlab, trimesh
import nodraw

MOST = 0.003     # metres, for all but a thousandth of the surface (a pixel is 2.5 mm at 1.5 m)
MARGIN = 0.01    # how far a thing's draws may stand out of its box
PART = 1000      # triangles
CACHE = 16       # vertices
VIEWS = 12
OVER = 5         # degrees: a view also has what is seen from this far outside it


def boxes():
    """The outlines' boxes: the spots' second pair in title/src/game/search.cpp, and the restroom's door."""
    path = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "title", "src", "game", "search.cpp")
    source = open(path, encoding="utf-8").read()
    table = re.search(r"const Spot SPOTS\[SPOT_COUNT\] = \{(.*?)\n\};", source, re.S)[1]
    number = r"(-?[\d.]+)f?"
    triple = r"\{" + r",\s*".join([number] * 3) + r"\}"
    found = []
    for line in table.splitlines():
        corners = [tuple(map(float, m)) for m in re.findall(triple, line.split("//")[0])]
        if len(corners) == 4 and corners[2] != corners[3]:
            found.append(corners[2:])
    found.append([tuple(map(float, re.search(name + r"\[3\] = " + triple, source).groups())) for name in ("EXIT_LOW", "EXIT_HIGH")])
    return found


def parts_of(draws, low, high):
    """A thing's draws, which follow each other in the file: of the runs inside the box the one with the biggest volume."""
    inside = (draws["box"][:, :3] >= np.array(low) - MARGIN).all(1) & (draws["box"][:, 3:] <= np.array(high) + MARGIN).all(1)
    best, chosen, at = 0.0, [], 0
    while at < len(draws):
        end = at
        while end < len(draws) and inside[end]:
            end += 1
        if end > at:
            size = np.maximum(draws["box"][at:end, 3:].max(0) - draws["box"][at:end, :3].min(0), 0.02)
            if size.prod() > best:
                best, chosen = size.prod(), list(range(at, end))
        at = end + 1
    return chosen


def cuts(scene, materials, draws, chosen, uvs, owner):
    """Whether the texture of a masked part cuts something out of it."""
    records = scene.textures()
    for d in chosen:
        texture, flags, cut = materials[draws["material"][d]][:3]
        if not flags & 1 or texture < 0:
            continue
        alpha = np.asarray(nodraw.decode_texture(scene, records[texture]))[..., 3]
        t = uvs[owner == d]
        mix = np.random.default_rng(1).dirichlet((1, 1, 1), 64)
        at = np.einsum("kc,tcx->tkx", mix, t).reshape(-1, 2)
        x, y = (np.floor(at[:, 0] * alpha.shape[1]).astype(int) % alpha.shape[1], np.floor(at[:, 1] * alpha.shape[0]).astype(int) % alpha.shape[0])
        if (alpha[y, x] < cut * 255).mean() > 0.002:
            return True
    return False


VS = """#version 430
in vec3 position; uniform mat4 vp; void main() { gl_Position = vp * vec4(position, 1); }"""
FS = """#version 430
out uint id; void main() { id = uint(gl_PrimitiveID) + 1u; }"""
COUNT = """#version 430
layout(local_size_x = 16, local_size_y = 16) in; layout(r32ui, binding = 0) uniform readonly uimage2D ids; layout(std430, binding = 1) buffer Seen { uint seen[]; };
void main() { uint id = imageLoad(ids, ivec2(gl_GlobalInvocationID.xy)).r; if (id > 0u) seen[id - 1u] = 1u; }"""


def seen_from(corners, eyes, size=1024):
    """Which triangles some eye sees, both sides of them, with nothing but the thing itself in the way."""
    import moderngl
    ctx = moderngl.create_standalone_context(require=430)
    program, count = ctx.program(vertex_shader=VS, fragment_shader=FS), ctx.compute_shader(COUNT)
    vao = ctx.vertex_array(program, [(ctx.buffer(corners.astype("f4").tobytes()), "3f", "position")])
    ids = ctx.texture((size, size), 1, dtype="u4")
    fbo = ctx.framebuffer([ids], ctx.depth_texture((size, size)))
    marks = ctx.buffer(np.zeros(len(corners), "u4").tobytes())
    fbo.use(); ctx.enable(moderngl.DEPTH_TEST); ids.bind_to_image(0, read=True, write=False); marks.bind_to_storage_buffer(1)
    points = np.unique(corners.reshape(-1, 3), axis=0)
    middle = (points.min(0) + points.max(0)) / 2
    for eye in eyes:
        ahead = middle - eye
        ahead /= np.linalg.norm(ahead)
        way = points - eye
        widest = math.degrees(np.arccos(np.clip((way @ ahead) / np.linalg.norm(way, axis=1), -1, 1)).max())
        views = [(ahead, (0, 1, 0), 2 * widest + 2)] if widest < 60 else [(*face, 92.0) for face in nodraw.FACES]
        for forward, up, angle in views:
            fbo.clear(depth=1.0)
            program["vp"].write(np.ascontiguousarray(nodraw.view_projection(eye, forward, up, angle).T, dtype="f4").tobytes())
            vao.render(moderngl.TRIANGLES)
            ctx.memory_barrier()
            count.run(size // 16, size // 16)
    ctx.memory_barrier()
    return np.frombuffer(marks.read(), "u4") > 0


def standing_places(scene):
    collision = np.frombuffer(scene.bytes(b"COLL")[4:], dtype="<f4").reshape(-1, 3, 3)
    spawn, door = np.array(struct.unpack_from("<3f", scene.bytes(b"SPWN"))), np.array(nodraw.DOOR_EYE)
    return nodraw.walkable_eyes(nodraw.Collision(collision), [spawn, door], 0.1) + [np.array(nodraw.SEAT_EYE), np.array(nodraw.STOOL_EYE), spawn, door]


def views_of(points, faces, origin, eyes):
    """What of the faces each view shows; all of them where nobody stands."""
    numbers = np.round(points / 1e-5).astype(np.int64)[faces]
    places = np.array(eyes)
    angle = np.degrees(np.arctan2(places[:, 0] - origin[0], places[:, 2] - origin[2]))
    lists = []
    for view in range(VIEWS):
        middle = (view + 0.5) * 360 / VIEWS - 180
        here = np.abs((angle - middle + 180) % 360 - 180) <= 180 / VIEWS + OVER
        lists.append(faces[nodraw.dilate(seen_from(points[faces], places[here]), numbers)] if here.any() else faces)
    return lists


def ordered(faces):
    """The faces in an order in which many corners are still in the vertex cache (Tipsify: Sander, Nehab and Barczak 2007)."""
    names, local = np.unique(faces, return_inverse=True)
    faces = local.reshape(-1, 3).tolist()
    around = [[] for _ in names]
    for number, face in enumerate(faces):
        for v in face:
            around[v].append(number)
    live, stamp, done = [len(a) for a in around], [0] * len(names), [False] * len(faces)
    ended, out, time, next_one, fan = [], [], CACHE + 1, 0, 0
    while fan >= 0:
        near = []
        for number in around[fan]:
            if not done[number]:
                done[number] = True
                out.append(faces[number])
                for v in faces[number]:
                    ended.append(v); near.append(v)
                    live[v] -= 1
                    if time - stamp[v] > CACHE:
                        stamp[v] = time
                        time += 1
        left = [v for v in near if live[v] > 0]
        fan = max(left, key=lambda v: time - stamp[v] if time - stamp[v] + 2 * live[v] <= CACHE else 0, default=-1)
        while fan < 0 and ended:
            v = ended.pop()
            fan = v if live[v] > 0 else -1
        while fan < 0 and next_one < len(names):
            fan = next_one if live[next_one] > 0 else -1
            next_one += 1
    return names[np.array(out)]


def parts_for(points, faces):
    """The faces cut in two along their longest side until no part has more than PART."""
    if len(faces) <= PART:
        return [ordered(faces)]
    middles = points[faces].mean(1)
    order = np.argsort(middles[:, np.ptp(middles, axis=0).argmax()], kind="stable")
    return parts_for(points, faces[order[:len(order) // 2]]) + parts_for(points, faces[order[len(order) // 2:]])


def apart(a, b):
    """How far mesh a is from mesh b's surface, all but a thousandth of it."""
    points = np.concatenate([a.vertices, a.sample(20000, seed=1)])
    return float(np.percentile(np.abs(trimesh.proximity.closest_point(b, points)[1]), 99.9))


def light_mesh(corners):
    points, index = np.unique(np.round(corners.reshape(-1, 3), 5), axis=0, return_inverse=True)
    faces = index.reshape(-1, 3)
    faces = faces[(faces[:, 0] != faces[:, 1]) & (faces[:, 1] != faces[:, 2]) & (faces[:, 0] != faces[:, 2])]
    real = trimesh.Trimesh(points, faces, process=False)
    best, off = real, 0.0
    low, high = 0.0, 1.0  # the part of the triangles that goes: halved in
    for _ in range(6 if len(faces) > 400 else 0):
        part = (low + high) / 2
        work = pymeshlab.MeshSet()
        work.add_mesh(pymeshlab.Mesh(points, faces))
        work.meshing_decimation_quadric_edge_collapse(targetfacenum=int(len(faces) * (1 - part)), preserveboundary=True, boundaryweight=3.0,
                                                      planarquadric=True, qualitythr=0.1)
        tried = trimesh.Trimesh(work.current_mesh().vertex_matrix(), work.current_mesh().face_matrix(), process=False)
        wrong = max(apart(real, tried), apart(tried, real)) if len(tried.faces) else 1.0
        if wrong <= MOST:
            best, off, low = tried, wrong, part
        else:
            high = part
    return best, off


def main(paths):
    with ProcessPoolExecutor(8) as pool:  # (a minute's work for the mirror: the things at once)
        for path in paths:
            convert(path, pool)


def convert(path, pool):
    scene = nodraw.Scene(path)
    draws, raw = scene.draws(), scene.bytes(b"MATL")
    materials = [struct.unpack_from("<hHf4B", raw, 12 * i) for i in range(len(raw) // 12)]
    corners, owner, _, uvs = nodraw.triangles_of(scene)[:4]
    eyes = standing_places(scene) if os.path.basename(path) == "bar.pkl" else None
    things, work = [], []
    for low, high in boxes():
        chosen = parts_of(draws, low, high)
        if not chosen:
            continue
        mine = np.isin(owner, chosen)
        if cuts(scene, materials, draws, chosen, uvs, owner):
            print(f"{low}: {len(chosen)} draws, {int(mine.sum())} triangles, with holes cut: left as it is")
            continue
        triangles = int(mine.sum())
        work.append((low, high, len(chosen), triangles, pool.submit(light_mesh, corners[mine].astype(np.float64))))
    for low, high, draw_count, triangles, done in work:
        mesh, off = done.result()
        p, f = np.asarray(mesh.vertices, float), np.asarray(mesh.faces)
        origin = (p.min(0) + p.max(0)) / 2
        scale = np.maximum(p.max(0) - p.min(0), 1e-4) / 65534
        lists = views_of(p, f, origin, eyes) if eyes is not None and len(f) > 400 else [f] * VIEWS
        table, indices, ranges, at, count = b"", [], [], 0, 0
        for number, faces in enumerate(lists):
            if number and faces is lists[number - 1]:
                ranges.append(ranges[-1])
                continue
            parts = parts_for(p, faces)
            ranges.append((count, len(parts)))
            for part in parts:
                corner = p[part.ravel()]
                table += struct.pack("<6f2I", *corner.min(0), *corner.max(0), at, part.size)
                at += part.size
                indices.append(part.ravel())
            count += len(parts)
        print(f"{low}: {draw_count} draws, {triangles} triangles -> {len(f)}, {off * 1000:.2f} mm off; by view {[len(faces) for faces in lists]}")
        indices = np.concatenate(indices)
        used, first = np.unique(indices, return_index=True)  # the vertices in the order they are first used
        order = used[np.argsort(first)]
        place = np.zeros(len(p), int)
        place[order] = np.arange(len(order))
        v = np.zeros((len(order), 4), "<i2")
        v[:, :3] = np.clip(np.round((p[order] - origin) / scale), -32767, 32767)
        i = place[indices].astype("<u2").tobytes()
        things.append(struct.pack("<12f3I", *low, *high, *origin, *scale, len(order), len(indices), count) +
                      struct.pack(f"<{2 * VIEWS}I", *np.ravel(ranges)) + table + v.tobytes() + i + b"\0" * (-len(i) % 4))
    out = os.path.splitext(path)[0] + ".glow"
    with open(out, "wb") as o:
        o.write(b"GLW3" + struct.pack("<I", len(things)) + b"".join(things))
    print(out, os.path.getsize(out), "bytes")


if __name__ == "__main__":
    main(sys.argv[1:])
