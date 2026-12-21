# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Drops the triangles nobody can see from a cooked scene file (what a Hammer map does with nodraw).

analyse: walks the player's reachable floor (the title's walker rules, from the spawn and the door) in a grid, puts the eye
there at eye height (and at the seat and the stool), draws the whole scene into a cube (six faces) with a triangle number
for each pixel, and marks every triangle some pixel showed. The draw matches the title's: back faces cut for one-sided
materials, depth tested. Kept as they are: triangles of alpha-tested materials (they never hide what is behind them here,
and a hole in a grille is thin), and every triangle that shares an edge with a seen one (a sliver under a pixel).
apply: writes the scene file again without the unseen triangles, their vertices, the draws left empty, the materials and
textures nothing uses any more, and the lightmap pages cut down to the part the remaining triangles use. The vertices keep
their numbers, so the bake stays as it is.
marks: the same for the faces marked by hand in tools/viewer/pkl.html, from the file its Save marks button gives. Each mark is a
triangle's corners in metres, so it fits a map cooked again. cook.py does this itself with assets/nodraw/NAME.nodraw.json.

usage: nodraw.py analyse SCENE.pkl VISIBLE.npz [--step 0.1] [--size 768]
       nodraw.py apply SCENE.pkl VISIBLE.npz OUT.pkl
       nodraw.py marks SCENE.pkl NAME.nodraw.json OUT.pkl
       nodraw.py pack NAME.nodraw.json tools/marks/NAME.json    (for the repository)"""
import argparse, json, math, os, struct
import numpy as np

EYE_HEIGHT, RADIUS, STEP = 1.86, 0.3, 0.4
BODY = (0.55, 1.1, 1.65)
SEAT_EYE = (-0.60, 1.9615, -0.90)
STOOL_EYE = (0.0, 1.86, 0.0)
DOOR_EYE = (5.395, 0.04 + EYE_HEIGHT, 0.177)   # just in at the door (a new game starts here)
DRAW_BYTES = 100
ORDER = [b"TEXR", b"MATL", b"LMAP", b"VERT", b"INDX", b"DRAW", b"COLL", b"SPWN", b"TDAT"]
SEEN = b"SEEN"  # only where join_draws.py wrote it: the draws to be seen from each piece of the floor


class Scene:
    """A scene file's sections, as bytes."""
    def __init__(self, path):
        self.data = open(path, "rb").read()
        count = struct.unpack_from("<I", self.data, 8)[0]
        self.sections = {}
        for i in range(count):
            tag, offset, size = struct.unpack_from("<4sII", self.data, 12 + 12 * i)
            self.sections[tag] = (offset, size)

    def bytes(self, tag):
        offset, size = self.sections[tag]
        return self.data[offset:offset + size]

    def textures(self):
        raw = self.bytes(b"TEXR")
        return [struct.unpack_from("<IHHHHII", raw, 20 * i) for i in range(len(raw) // 20)]

    def draws(self):
        raw = self.bytes(b"DRAW")
        return np.frombuffer(raw, dtype=DRAW_DTYPE)


DRAW_DTYPE = np.dtype([("material", "<u2"), ("page", "<i2"), ("first_vertex", "<u4"), ("vertex_count", "<u4"), ("first_index", "<u4"),
                       ("index_count", "<u4"), ("box", "<f4", (6,)), ("origin", "<f4", (3,)), ("scale", "<f4", (3,)),
                       ("uv_origin", "<f4", (2,)), ("uv_scale", "<f4", (2,)), ("light_origin", "<f4", (2,)), ("light_scale", "<f4", (2,))])
assert DRAW_DTYPE.itemsize == DRAW_BYTES


def triangles_of(scene):
    """Every triangle in file order: its world-space corners (T x 3 x 3), the draw it is in, its corners' quantised
    positions (T x 3 x 3 integers: the same position has the same numbers across draws) and colour UVs (T x 3 x 2)."""
    draws = scene.draws()
    vertices = np.frombuffer(scene.bytes(b"VERT"), dtype="<i2").reshape(-1, 8)
    indices = np.frombuffer(scene.bytes(b"INDX"), dtype="<u2")
    corners, owners, numbers, uvs = [], [], [], []
    for d, draw in enumerate(draws):
        tri = indices[draw["first_index"]:draw["first_index"] + draw["index_count"]].reshape(-1, 3).astype(np.int64)
        v = vertices[draw["first_vertex"]:draw["first_vertex"] + draw["vertex_count"], 0:3]
        corners.append((draw["origin"] + v.astype(np.float64) * draw["scale"])[tri])
        numbers.append(v[tri])
        uvs.append((draw["uv_origin"] + vertices[draw["first_vertex"]:draw["first_vertex"] + draw["vertex_count"], 4:6].astype(np.float64) * draw["uv_scale"])[tri])
        owners.append(np.full(len(tri), d))
    return np.concatenate(corners).astype(np.float32), np.concatenate(owners), np.concatenate(numbers).astype(np.int32), np.concatenate(uvs).astype(np.float32)


# ---- where the player can stand ------------------------------------------------------------------------------------

class Collision:
    """The walker's world: its triangles, with a cell grid to find those near a point (xz)."""
    CELL = 0.5

    def __init__(self, triangles):
        self.t = triangles
        self.low = triangles[:, :, [0, 2]].min((0, 1)) - 1
        lo = np.floor((triangles[:, :, [0, 2]].min(1) - self.low) / self.CELL).astype(int)
        hi = np.floor((triangles[:, :, [0, 2]].max(1) - self.low) / self.CELL).astype(int)
        self.cells = {}
        for i in range(len(triangles)):
            for cx in range(lo[i, 0], hi[i, 0] + 1):
                for cz in range(lo[i, 1], hi[i, 1] + 1):
                    self.cells.setdefault((cx, cz), []).append(i)
        self.cells = {k: np.array(v) for k, v in self.cells.items()}

    def near(self, x, z, reach):
        c0 = np.floor((np.array([x - reach, z - reach]) - self.low) / self.CELL).astype(int)
        c1 = np.floor((np.array([x + reach, z + reach]) - self.low) / self.CELL).astype(int)
        found = [self.cells[(cx, cz)] for cx in range(c0[0], c1[0] + 1) for cz in range(c0[1], c1[1] + 1) if (cx, cz) in self.cells]
        return np.unique(np.concatenate(found)) if found else np.zeros(0, int)

    def ground(self, x, z, top):
        """The highest triangle height at (x, z) that is not above top, or None."""
        t = self.t[self.near(x, z, 0)]
        if not len(t):
            return None
        # barycentric weights of (x, z) as in walker.cpp's Ground
        d = (t[:, 1, 2] - t[:, 2, 2]) * (t[:, 0, 0] - t[:, 2, 0]) + (t[:, 2, 0] - t[:, 1, 0]) * (t[:, 0, 2] - t[:, 2, 2])
        ok = np.abs(d) > 1e-9
        d = np.where(ok, d, 1.0)
        u = ((t[:, 1, 2] - t[:, 2, 2]) * (x - t[:, 2, 0]) + (t[:, 2, 0] - t[:, 1, 0]) * (z - t[:, 2, 2])) / d
        v = ((t[:, 2, 2] - t[:, 0, 2]) * (x - t[:, 2, 0]) + (t[:, 0, 0] - t[:, 2, 0]) * (z - t[:, 2, 2])) / d
        w = 1 - u - v
        inside = ok & (u > -1e-4) & (v > -1e-4) & (w > -1e-4)
        y = u * t[:, 0, 1] + v * t[:, 1, 1] + w * t[:, 2, 1]
        y = y[inside & (y <= top)]
        return float(y.max()) if len(y) else None

    def clearance(self, x, feet, z):
        """The smallest distance from the body's three spheres' centres to a wall (a triangle seen from the side)."""
        import trimesh
        best = 9.0
        for h in BODY:
            centre = np.array([x, feet + h, z])
            idx = self.near(x, z, RADIUS + 0.3)
            if not len(idx):
                continue
            t = self.t[idx].astype(np.float64)
            q = trimesh.triangles.closest_point(t, np.tile(centre, (len(t), 1)))
            d = centre - q
            dist = np.linalg.norm(d, axis=1)
            side = np.linalg.norm(d[:, [0, 2]], axis=1)
            wall = (dist > 1e-6) & (side / np.maximum(dist, 1e-9) >= 0.3)
            if wall.any():
                best = min(best, float(dist[wall].min()))
        return best


def walkable_eyes(coll, seeds, step, margin=0.03):
    """Eye positions on a grid of step metres over everything the walker can reach from the seeds (a little farther from
    the walls than it can go: RADIUS less margin)."""
    cells, queue = {}, []
    origin = np.array(seeds[0][[0, 2]])
    def cell_of(x, z):
        return (int(round((x - origin[0]) / step)), int(round((z - origin[1]) / step)))
    for eye in seeds:
        g = coll.ground(eye[0], eye[2], eye[1] - EYE_HEIGHT + STEP)
        if g is None:
            print("seed", eye, "has no ground"); continue
        c = cell_of(eye[0], eye[2])
        if c not in cells:
            cells[c] = g; queue.append(c)
    while queue:
        c = queue.pop()
        feet = cells[c]
        for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (1, -1), (-1, 1), (-1, -1)):
            n = (c[0] + dx, c[1] + dz)
            if n in cells:
                continue
            x, z = origin[0] + n[0] * step, origin[1] + n[1] * step
            g = coll.ground(x, z, feet + STEP)
            if g is None or g < feet - 3.0:   # no ground (or off a high edge: the title puts you back at the start)
                continue
            if coll.clearance(x, g, z) < RADIUS - margin:
                continue
            cells[n] = g; queue.append(n)
    return [np.array([origin[0] + c[0] * step, g + EYE_HEIGHT, origin[1] + c[1] * step]) for c, g in cells.items()]


# ---- the cube map draw ------------------------------------------------------------------------------------------------

VS = """#version 330
uniform mat4 vp; in vec3 position; in vec2 uv; out vec2 tex_uv;
void main() { gl_Position = vp * vec4(position, 1.0); tex_uv = uv; }"""
FS = """#version 330
uniform uint base; uniform sampler2D colour_map; uniform bool masked; uniform float cut;
in vec2 tex_uv; out uint o;
void main() {
    if (masked && texture(colour_map, tex_uv).a < cut) discard;
    o = base + uint(gl_PrimitiveID) + 1u;
}"""
FACES = [((1, 0, 0), (0, 1, 0)), ((-1, 0, 0), (0, 1, 0)), ((0, 1, 0), (0, 0, 1)), ((0, -1, 0), (0, 0, -1)),
         ((0, 0, 1), (0, 1, 0)), ((0, 0, -1), (0, 1, 0))]


# Notes each triangle whose number is in the picture, and empties the picture for the next one.
COUNT = """#version 430
layout(local_size_x = 16, local_size_y = 16) in;
layout(r32ui, binding = 0) uniform uimage2D picture;
layout(std430, binding = 1) buffer Seen { uint seen[]; };
void main() {
    ivec2 at = ivec2(gl_GlobalInvocationID.xy);
    uint number = imageLoad(picture, at).r;
    if (number != 0u)
        seen[number - 1u] = 1u;
    imageStore(picture, at, uvec4(0));
}"""


def view_projection(eye, forward, up, fov_degrees=92.0, near=0.03, far=80.0):
    f = np.array(forward, float); u = np.array(up, float)
    s = np.cross(f, u); s /= np.linalg.norm(s); u = np.cross(s, f)
    view = np.eye(4); view[0, :3], view[1, :3], view[2, :3] = s, u, -f
    view[:3, 3] = -view[:3, :3] @ eye
    t = 1.0 / math.tan(math.radians(fov_degrees) / 2)
    proj = np.zeros((4, 4)); proj[0, 0] = proj[1, 1] = t
    proj[2, 2] = (far + near) / (near - far); proj[2, 3] = 2 * far * near / (near - far); proj[3, 2] = -1
    return proj @ view


def decode_texture(scene, record):
    """A DXT texture's largest level as an RGBA image, through Pillow's DDS reader."""
    import io
    from PIL import Image
    fmt, w, h, levels, _, offset, size = record
    count = ((w + 3) // 4) * ((h + 3) // 4) * (16 if fmt == 5 else 8)
    header = (b"DDS " + struct.pack("<7I", 124, 0x81007, h, w, count, 0, 1) + b"\0" * 44 +
              struct.pack("<II4s5I", 32, 4, b"DXT5" if fmt == 5 else b"DXT1", 0, 0, 0, 0, 0) + struct.pack("<5I", 0x1000, 0, 0, 0, 0))
    return Image.open(io.BytesIO(header + scene.data[offset:offset + count])).convert("RGBA")


def seen_triangles(scene, corners, uvs, draw_of, draws, materials, eyes, size, each=None):
    """Which triangles some eye's cube shows. Alpha-tested materials are drawn with their texture's alpha, as the title does
    (a little more generously). each(number, triangles) is told what every eye sees."""
    import moderngl
    ctx = moderngl.create_standalone_context(require=430)
    textures = scene.textures()
    material_of = draws["material"][draw_of]
    flat = np.ascontiguousarray(np.concatenate([corners.reshape(-1, 3), uvs.reshape(-1, 2)], axis=1), dtype="f4")
    vbo = ctx.buffer(flat.tobytes())
    program = ctx.program(vertex_shader=VS, fragment_shader=FS)
    gl_textures = {}
    groups, order, base = [], [], 0   # (vao, triangles, first number, texture or None, cut, two sided)
    for m, (texture, flags, cut, *_) in enumerate(materials):
        tri = np.nonzero(material_of == m)[0]
        if not len(tri):
            continue
        alpha = (flags & 1) != 0 and texture >= 0
        if alpha and texture not in gl_textures:
            image = decode_texture(scene, textures[texture])
            t = ctx.texture(image.size, 4, image.tobytes()); t.build_mipmaps(); t.repeat_x = t.repeat_y = True
            gl_textures[texture] = t
        index = (tri[:, None] * 3 + np.arange(3)).astype("u4")
        vao = ctx.vertex_array(program, [(vbo, "3f 2f", "position", "uv")], ctx.buffer(index.tobytes()))
        groups.append((vao, len(tri), base, gl_textures[texture] if alpha else None, cut * 0.75, (flags & 2) != 0))
        order.append(tri); base += len(tri)
    order = np.concatenate(order)
    white = ctx.texture((1, 1), 4, bytes([255] * 4))
    color = ctx.texture((size, size * 6), 1, dtype="u4")
    depth = ctx.depth_texture((size, size * 6))
    fbo = ctx.framebuffer(color_attachments=[color], depth_attachment=depth)
    fbo.use()
    ctx.enable(moderngl.DEPTH_TEST)
    seen = np.zeros(len(corners), bool)
    color.write(np.zeros((size * 6, size), "u4").tobytes())
    count_seen = ctx.compute_shader(COUNT)
    flags = ctx.buffer(reserve=4 * len(order))
    for n, eye in enumerate(eyes):
        fbo.clear(depth=1.0)
        for face, (forward, up) in enumerate(FACES):
            ctx.viewport = (0, face * size, size, size)
            program["vp"].write(np.ascontiguousarray(view_projection(eye, forward, up).T, dtype="f4").tobytes())
            program["colour_map"] = 0
            culling = None
            for vao, count, first, texture, cut, two_sided in groups:
                if culling != two_sided:
                    (ctx.disable if two_sided else ctx.enable)(moderngl.CULL_FACE)
                    culling = two_sided
                (texture or white).use(0)
                program["masked"] = texture is not None; program["cut"] = float(cut); program["base"] = first
                vao.render(moderngl.TRIANGLES, vertices=count * 3)
        flags.clear()
        color.bind_to_image(0, read=True, write=True)
        flags.bind_to_storage_buffer(1)
        ctx.memory_barrier()
        count_seen.run(-(-size // 16), -(-size * 6 // 16))
        ctx.memory_barrier()
        here = order[np.frombuffer(flags.read(), "u4") != 0]
        seen[here] = True
        if each is not None:
            each(n, here)
        if n % 200 == 0:
            print(f"  eye {n} of {len(eyes)}: {int(seen.sum())} seen", flush=True)
    return seen


def edges_of(numbers):
    """The number of each triangle's three edges, the same for the same edge, and which triangle each is of."""
    ids = np.unique(numbers.reshape(-1, 3), axis=0, return_inverse=True)[1].reshape(-1, 3).astype(np.int64)
    n = ids.max() + 1
    edges = np.concatenate([ids[:, [0, 1]], ids[:, [1, 2]], ids[:, [2, 0]]])
    edges.sort(axis=1)
    return np.unique(edges[:, 0] * n + edges[:, 1], return_inverse=True)[1], np.tile(np.arange(len(ids)), 3)


def dilate(seen, numbers, edges=None):
    """Also the triangles sharing an edge with a seen one. edges: edges_of(numbers), for many with the same triangles."""
    inverse, owner = edges or edges_of(numbers)
    touched = np.zeros(inverse.max() + 1, bool)
    touched[inverse[seen[owner]]] = True
    return seen | np.bincount(owner[touched[inverse]], minlength=len(seen)).astype(bool)


def analyse(args):
    analyse_file(args.scene, args.visible, args.step, args.size)


def analyse_file(scene_path, visible_path, step=0.1, size=768):
    scene = Scene(scene_path)
    corners, draw_of, numbers, uvs = triangles_of(scene)
    draws = scene.draws()
    matl = scene.bytes(b"MATL")
    materials = [struct.unpack_from("<hHf4B", matl, 12 * i) for i in range(len(matl) // 12)]
    coll_raw = scene.bytes(b"COLL")
    coll = np.frombuffer(coll_raw[4:], dtype="<f4").reshape(-1, 3, 3)
    spawn = np.array(struct.unpack_from("<3f", scene.bytes(b"SPWN")))
    print(f"{len(corners)} triangles in {len(draws)} draws, {len(coll)} collision triangles", flush=True)
    seeds = [spawn, np.array(DOOR_EYE)]
    eyes = walkable_eyes(Collision(coll), seeds, step)
    pts = np.array(eyes)
    print(f"{len(eyes)} grid eyes, x {pts[:, 0].min():.1f}..{pts[:, 0].max():.1f} z {pts[:, 2].min():.1f}..{pts[:, 2].max():.1f}", flush=True)
    eyes += [np.array(SEAT_EYE), np.array(STOOL_EYE), spawn, np.array(DOOR_EYE)]
    seen = seen_triangles(scene, corners, uvs, draw_of, draws, materials, eyes, size)
    keep = dilate(seen, numbers)
    area = 0.5 * np.linalg.norm(np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0]), axis=1)
    print(f"seen {int(seen.sum())}, kept with edge neighbours {int(keep.sum())} of {len(keep)}; "
          f"removed {int((~keep).sum())} triangles ({area[~keep].sum():.0f} of {area.sum():.0f} m2)")
    np.savez_compressed(visible_path, keep=keep, seen=seen, eyes=np.array(eyes), triangles=len(keep))


def reachable_collision(coll, eyes, margin):
    """Which collision triangles come within margin metres of a column of body (feet to head, every 0.3 m) over the eyes: the
    walker never touches the rest."""
    import trimesh
    from scipy.spatial import cKDTree
    points = np.array([(e[0], e[1] - EYE_HEIGHT + h, e[2]) for e in eyes for h in np.append(np.arange(0, EYE_HEIGHT, 0.3), EYE_HEIGHT)])
    tree = cKDTree(points)
    centre = coll.mean(1)
    radius = np.linalg.norm(coll - centre[:, None], axis=2).max(1)
    keep = np.zeros(len(coll), bool)
    for i in range(len(coll)):
        near = tree.query_ball_point(centre[i], radius[i] + margin)
        if not near:
            continue
        near = np.array(near)
        t = np.broadcast_to(coll[i].astype(np.float64), (len(near), 3, 3))
        q = trimesh.triangles.closest_point(t, points[near])
        keep[i] = (np.linalg.norm(q - points[near], axis=1) < margin).any()
    return keep


# ---- writing the scene again ------------------------------------------------------------------------------------------

def pow2_at_least(n, floor=16):
    return max(floor, 1 << max(0, int(n) - 1).bit_length())


def marked(scene, marks, most=0.003):
    """Which triangles the marks name: for each mark the closest one not yet taken with every corner within most metres, its corners in
    the same order round. Also how many marks fit none."""
    corners = triangles_of(scene)[0].astype(np.float64)
    near = {}
    for i, cell in enumerate(map(tuple, np.floor(corners.mean(1) / 0.01).astype(int).tolist())):
        near.setdefault(cell, []).append(i)
    out, lost = np.zeros(len(corners), bool), 0
    for mark in np.array(marks, dtype=np.float64).reshape(-1, 3, 3):
        lo, hi = (np.floor((mark.mean(0) + side) / 0.01).astype(int) for side in (-most, most))
        around = [i for x in range(lo[0], hi[0] + 1) for y in range(lo[1], hi[1] + 1) for z in range(lo[2], hi[2] + 1)
                  for i in near.get((x, y, z), ()) if not out[i]]
        off = [min(np.abs(np.roll(mark, turn, 0) - corners[i]).max() for turn in range(3)) for i in around]
        if off and min(off) < most:
            out[around[int(np.argmin(off))]] = True
        else:
            lost += 1
    return out, lost


def facing(corners):
    """The triangles' centres in tenths of a millimetre and their normals in hundredths, whole numbers: what tools/marks keeps of a face."""
    normal = np.cross(corners[:, 1] - corners[:, 0], corners[:, 2] - corners[:, 0])
    normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-12)
    return np.rint(np.concatenate([corners.mean(1) * 10000, normal * 100], 1)).astype(int)


def marked_facing(scene, marks, most=30):
    """As marked(), for a tools/marks file: the triangle not yet taken whose centre is closest, within most tenths of a millimetre, and of those as
    close the one that faces most the same way (a sliver's normal is not exact enough to ask more of it)."""
    faces = facing(triangles_of(scene)[0].astype(np.float64))
    near = {}
    for i, cell in enumerate(map(tuple, (faces[:, :3] // 100).tolist())):
        near.setdefault(cell, []).append(i)
    pairs = []
    for m, mark in enumerate(np.array(marks).reshape(-1, 6)):
        lo, hi = (mark[:3] - most) // 100, (mark[:3] + most) // 100
        around = [i for x in range(lo[0], hi[0] + 1) for y in range(lo[1], hi[1] + 1) for z in range(lo[2], hi[2] + 1)
                  for i in near.get((x, y, z), ())]
        for i in around:
            if np.abs(faces[i, :3] - mark[:3]).max() <= most:
                pairs.append((np.abs(faces[i, :3] - mark[:3]).max() + np.abs(faces[i, 3:] - mark[3:]).max() / 20, m, i))
    out, found = np.zeros(len(faces), bool), set()
    for _, m, i in sorted(pairs):  # the closest pairs first
        if m not in found and not out[i]:
            found.add(m)
            out[i] = True
    return out, len(marks) // 6 - len(found)


def pack_marks(marks_path, out_path):
    """Writes a marks file of the viewer's as the repository keeps it: where each face is and which way it faces, not its corners."""
    marks = json.load(open(marks_path, encoding="utf-8"))
    faces = facing(np.array(marks["triangles"], np.float64).reshape(-1, 3, 3)).tolist()
    with open(out_path, "w", encoding="utf-8", newline="\n") as f:
        f.write(f'{{"kind": "nodraw marks", "version": 2, "scene": "{marks["scene"]}", "faces": [\n')
        f.write(",\n".join(",".join(map(str, face)) for face in faces) + "\n]}\n")


def drop_marked(scene_path, marks_path, out_path):
    marks = json.load(open(marks_path, encoding="utf-8"))
    if marks.get("kind") != "nodraw marks":
        raise SystemExit(f"{marks_path} is not a marks file from tools/viewer/pkl.html")
    scene = Scene(scene_path)
    drop, lost = marked_facing(scene, marks["faces"]) if "faces" in marks else marked(scene, marks["triangles"])
    print(f"{marks_path}: {int(drop.sum())} triangles marked" + (f", {lost} marks fit no triangle of {scene_path}" if lost else ""))
    if drop.all():
        raise SystemExit("every triangle is marked: nothing would be left")
    remove(scene_path, scene, ~drop, out_path)


def apply(scene_path, visible_path, out_path, collision_margin=0.7):
    scene = Scene(scene_path)
    mask = np.load(visible_path)
    total = int(scene.draws()["index_count"].sum() // 3)
    if int(mask["triangles"]) != total:
        raise SystemExit(f"{visible_path} is for {int(mask['triangles'])} triangles, the scene has {total}")
    remove(scene_path, scene, mask["keep"], out_path, mask["eyes"] if "eyes" in mask.files else None, collision_margin)


def remove(scene_path, scene, keep, out_path, eyes=None, collision_margin=0.0):
    """The scene without the triangles not kept; with eyes, also without the collision out of their reach."""
    draws = scene.draws()
    vertices = np.frombuffer(scene.bytes(b"VERT"), dtype="<i2").reshape(-1, 8)
    indices = np.frombuffer(scene.bytes(b"INDX"), dtype="<u2")
    new_vertices, new_indices, new_draws = [], [], []
    vertex_count = index_count = at = 0
    for d, draw in enumerate(draws):
        n = draw["index_count"] // 3
        k = keep[at:at + n]; at += n
        if not k.any():
            continue
        tri = indices[draw["first_index"]:draw["first_index"] + draw["index_count"]].reshape(-1, 3)[k].astype(np.int64)
        used, local = np.unique(tri, return_inverse=True)
        v = vertices[draw["first_vertex"] + used]
        world = draw["origin"] + v[:, 0:3].astype(np.float64) * draw["scale"]
        out = draw.copy()
        out["first_vertex"], out["vertex_count"], out["first_index"], out["index_count"] = vertex_count, len(used), index_count, local.size
        out["box"] = np.concatenate([world.min(0), world.max(0)]).astype("f4")
        new_vertices.append(v); new_indices.append(local.astype("<u2")); new_draws.append(out)
        vertex_count += len(used); index_count += local.size
    new_draws = np.array(new_draws, dtype=DRAW_DTYPE)
    print(f"draws {len(draws)} -> {len(new_draws)}, vertices {len(vertices)} -> {vertex_count}, triangles {int(draws['index_count'].sum() // 3)} -> {index_count // 3}")

    # Materials and textures still used.
    matl = scene.bytes(b"MATL")
    materials = [bytearray(matl[12 * i:12 * i + 12]) for i in range(len(matl) // 12)]
    textures = scene.textures()
    lmap = scene.bytes(b"LMAP")
    pages = struct.unpack_from("<I", lmap)[0]
    page_texture = list(struct.unpack_from(f"<{pages}h", lmap, 4))
    light_tail = lmap[4 + pages * 2 + (2 if pages % 2 else 0):]  # the unseen light, and whether the pages hold square roots
    used_materials = sorted(set(int(m) for m in new_draws["material"]))
    used_pages = sorted(set(int(p) for p in new_draws["page"] if p >= 0))
    texture_of_material = {m: struct.unpack_from("<h", materials[m])[0] for m in used_materials}
    used_textures = sorted({t for t in texture_of_material.values() if t >= 0} | {page_texture[p] for p in used_pages})
    texture_map = {t: i for i, t in enumerate(used_textures)}
    material_map = {m: i for i, m in enumerate(used_materials)}
    page_map = {p: i for i, p in enumerate(used_pages)}
    new_draws["material"] = [material_map[int(m)] for m in new_draws["material"]]
    new_draws["page"] = [page_map[int(p)] if p >= 0 else -1 for p in new_draws["page"]]

    # Lightmap pages cut to what the remaining vertices use (a power of two each way, the draws' matrices adjusted).
    tdat = scene.bytes(b"TDAT")
    base = scene.sections[b"TDAT"][0]
    blobs = {}
    for t in used_textures:
        fmt, w, h, levels, _, offset, size = textures[t]
        blobs[t] = [fmt, w, h, levels, tdat[offset - base:offset - base + size]]
    cut = {}
    for p in used_pages:
        t = page_texture[p]
        fmt, w, h, levels, data = blobs[t]
        ranges = []
        for draw in new_draws[new_draws["page"] == page_map[p]]:
            v = vertices_of(draw, new_vertices, new_draws)
            st = draw["light_origin"] + v[:, 6:8].astype(np.float64) * draw["light_scale"]
            ranges.append(np.concatenate([st.min(0), st.max(0)]))
        r = np.array(ranges)
        lo, hi = r[:, :2].min(0) * (w, h), r[:, 2:].max(0) * (w, h)
        margin = 6
        x0 = max(0, int(math.floor((lo[0] - margin) / 4)) * 4); y0 = max(0, int(math.floor((lo[1] - margin) / 4)) * 4)
        x1 = min(w, int(math.ceil((hi[0] + margin) / 4)) * 4); y1 = min(h, int(math.ceil((hi[1] + margin) / 4)) * 4)
        nw, nh = min(w, pow2_at_least(x1 - x0)), min(h, pow2_at_least(y1 - y0))
        x0 = min(x0, w - nw); y0 = min(y0, h - nh)
        if (nw, nh) != (w, h) and levels == 1 and fmt == 1:
            blocks = np.frombuffer(data, dtype=np.uint8).reshape(h // 4, w // 4, 8)
            blobs[t] = [fmt, nw, nh, 1, blocks[y0 // 4:(y0 + nh) // 4, x0 // 4:(x0 + nw) // 4].tobytes()]
            cut[page_map[p]] = (x0, y0, nw, nh, w, h)
    for i in range(len(new_draws)):
        page = int(new_draws["page"][i])
        if page in cut:
            x0, y0, nw, nh, w, h = cut[page]
            s = new_draws["light_scale"][i].astype(np.float64); o = new_draws["light_origin"][i].astype(np.float64)
            f = np.array([w / nw, h / nh]); shift = np.array([x0 / nw, y0 / nh])
            new_draws["light_scale"][i] = s * f
            new_draws["light_origin"][i] = o * f - shift
    before = sum(b[4].__len__() for b in (blobs[t] for t in used_textures))
    print(f"textures {len(textures)} -> {len(used_textures)}, lightmap pages {pages} -> {len(used_pages)}; pages cut: " +
          ", ".join(f"{k}: {v[4]}x{v[5]} -> {v[2]}x{v[3]}" for k, v in cut.items()) + f"; texture data {before / 2**20:.2f} MB")

    out_materials = []
    for m in used_materials:
        e = materials[m]
        t = struct.unpack_from("<h", e)[0]
        struct.pack_into("<h", e, 0, texture_map[t] if t >= 0 else -1)
        out_materials.append(bytes(e))
    out_lmap = struct.pack("<I", len(used_pages)) + b"".join(struct.pack("<h", texture_map[page_texture[p]]) for p in used_pages)
    out_lmap += (b"\0\0" if len(used_pages) % 2 else b"") + light_tail
    index_bytes = b"".join(i.tobytes() for i in new_indices)
    index_bytes += b"\0" * (-len(index_bytes) % 4)
    payload = {b"MATL": b"".join(out_materials), b"LMAP": out_lmap, b"VERT": np.concatenate(new_vertices).tobytes(), b"INDX": index_bytes,
               b"DRAW": new_draws.tobytes(), b"COLL": scene.bytes(b"COLL"), b"SPWN": scene.bytes(b"SPWN")}
    if collision_margin > 0 and eyes is not None:
        coll_raw = scene.bytes(b"COLL")
        coll = np.frombuffer(coll_raw[4:], dtype="<f4").reshape(-1, 3, 3)
        near = reachable_collision(coll, eyes, collision_margin)
        payload[b"COLL"] = struct.pack("<I", int(near.sum())) + coll[near].tobytes()
        print(f"collision triangles {len(coll)} -> {int(near.sum())} (within {collision_margin} m of where the player can be)")
    write_scene(out_path, payload, [blobs[t] for t in used_textures])
    names = os.path.join(os.path.splitext(scene_path)[0], "names.json")  # the materials left, for tools/compare.py --names
    if os.path.exists(names):
        every = json.load(open(names, encoding="utf-8"))
        json.dump([every[m] for m in used_materials], open(os.path.splitext(out_path)[0] + "_names.json", "w", encoding="utf-8"))


def vertices_of(draw, new_vertices, new_draws):
    return new_vertices[int(np.nonzero(new_draws["first_vertex"] == draw["first_vertex"])[0][0])]


def write_scene(path, payload, textures):
    """The scene file (cook.py's layout) with these sections and textures [format, width, height, levels, bytes]."""
    order = ORDER[:-1] + [SEEN] * (SEEN in payload) + ORDER[-1:]
    header_size = 12 + 12 * len(order)
    offset = header_size
    layout = {}
    for tag in order[:-1]:
        size = 20 * len(textures) if tag == b"TEXR" else len(payload[tag])
        layout[tag] = (offset, size); offset += size; offset += -offset % 16
    tdat_start = offset
    records, data, at = [], [], tdat_start
    for fmt, w, h, levels, blob in textures:
        records.append(struct.pack("<IHHHHII", fmt, w, h, levels, 0, at, len(blob)))
        data.append(blob + b"\0" * (-len(blob) % 16)); at += len(blob) + (-len(blob) % 16)
    payload[b"TEXR"] = b"".join(records)
    layout[b"TDAT"] = (tdat_start, at - tdat_start)
    with open(path, "wb") as f:
        f.write(b"PKL1" + struct.pack("<II", 2, len(order)))
        for tag in order:
            f.write(tag + struct.pack("<II", *layout[tag]))
        for tag in order[:-1]:
            f.seek(layout[tag][0]); f.write(payload[tag])
        f.seek(tdat_start); f.write(b"".join(data))
    print(f"{path}: {at / 2**20:.2f} MB " + str({t.decode(): round(layout[t][1] / 2**20, 2) for t in order}))


def main():
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="command", required=True)
    a = sub.add_parser("analyse"); a.add_argument("scene"); a.add_argument("visible")
    a.add_argument("--step", type=float, default=0.1, help="metres between eyes"); a.add_argument("--size", type=int, default=768, help="pixels a cube face")
    b = sub.add_parser("apply"); b.add_argument("scene"); b.add_argument("visible"); b.add_argument("out"); b.add_argument("--collision-margin", type=float, default=0.7, help="metres; 0 keeps all collision")
    c = sub.add_parser("marks"); c.add_argument("scene"); c.add_argument("marks"); c.add_argument("out")
    e = sub.add_parser("pack"); e.add_argument("marks"); e.add_argument("out")
    args = parser.parse_args()
    if args.command == "analyse":
        analyse(args)
    elif args.command == "marks":
        drop_marked(args.scene, args.marks, args.out)
    elif args.command == "pack":
        pack_marks(args.marks, args.out)
    else:
        apply(args.scene, args.visible, args.out, args.collision_margin)


if __name__ == "__main__":
    main()
