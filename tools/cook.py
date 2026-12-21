# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Cooks the building for the console: one scene file (.pkl) per area, and the bake each needs.

The player sits in the bar; the other areas are only seen in their own scenes (the corridor, the search after a loss and
the stairs on the way back from it, the back room only from its door), never from the bar. So
each area is cooked on its own, with its own detail and memory budget: the bar at full detail, the rest lighter. An area
is the triangles inside its region, and those its own captures saw (the bar's arches show a little past its walls).

1. The visible components (tools/bake.py's list), each mesh thinned with meshoptimizer (tools/thin.py) to a 5 mm error at
   its largest placement, placed in world space (glTF metres, Y up).
2. Which triangles are seen from the places in tools/capture_spots.json: every view drawn with triangle numbers.
3. Lightmap UVs from xatlas for the seen triangles only, packed onto 2048² pages at 2 cm a texel (1 cm near the seat);
   triangles no capture saw draw with one constant light instead.
4. The light on those pages, worked out from the lights in the dump (tools/light.py). An area with "pictures" takes it from captures of
   the game (tools/bake.py): all of it, or only the surfaces the game draws by a formula.
5. Colour textures shrunk to what their surfaces need on a 480p screen (at most 512²) and compressed to DXT1 (DXT5 where
   the material cuts holes by alpha), with mipmaps; the lightmap pages as DXT1.
6. Collision: the components larger than a small prop, thinned to 2 cm, as world-space triangles.

The scene file (little-endian): "PKL1", u32 version, u32 section count, then per section a u32 tag, u32 offset, u32
size; the sections:
  TEXR: per texture u32 format (1 DXT1, 5 DXT5), u16 width, u16 height, u16 levels, u16 0, u32 offset, u32 size
        (levels in order, largest first, rows from v = 0)
  MATL: per material i16 texture (-1: none), u16 flags (1 alpha-tested, 2 two-sided), f32 alpha cut, u8 r g b a
  LMAP: u32 page count, per page i16 texture; f32 the constant light for unseen triangles (the lightmap's scale: 2);
        u32 1: the pages hold the light's square root (absent in older files: the light itself)
  VERT: per vertex i16 x y z, i16 0, i16 u v (colour), i16 s t (lightmap): 16 bytes; each value is its draw's origin
        plus the number times its draw's scale (the GPU's matrices undo it)
  INDX: u16 indices, each draw's from its own first vertex
  DRAW: per draw u16 material, i16 lightmap page (-1: unseen), u32 first vertex, u32 vertex count, u32 first index,
        u32 index count, f32 box min x y z, max x y z, f32 position origin x y z, scale x y z, f32 colour uv origin u v,
        scale u v, f32 lightmap uv origin s t, scale s t (100 bytes)
  COLL: u32 triangle count, f32 x y z three times each
  SPWN: f32 eye position x y z, f32 yaw (radians, about +Y, 0 looking down -Z), f32 eye height, f32 radius
usage: cook.py DUMP.json EXPORT_DIR MATERIALS.json CAPTURES_DIR OUT_DIR"""
import argparse, json, math, os, pickle, struct, subprocess, sys
from collections import defaultdict
import numpy as np
import moderngl
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from scene import GLTF_TO_UE, UE_TO_GLTF, world_matrix, mesh_file, short, material_key as key_of
import bake, capture_tour, glb, thin
from textures import open_texture

COLLIDE_ERROR = 0.02     # m, for collision
# Components the player walks through in the game: the talk stool (InteractObject's StaticMeshActor_10, its collision
# IgnoreOnlyPawn). The other counter chairs (LV_Sandbox_MainGame_Prop) use the mesh's own BlockAll and stop the player.
NO_COLLISION = {"LV_Sandbox_MainGame_InteractObject:PersistentLevel.StaticMeshActor_10.StaticMeshComponent0"}
SMALL_PROP = 0.4         # m: components whose box is smaller than this on every side do not collide
VIEW = (1920, 1080)  # what is seen from each spot of tools/capture_spots.json decides which triangles get light
PAGE = 2048
NEAR_SEAT = np.array([0.0, 1.86, 0.0])  # the player's eyes at the table, glTF metres
NEAR = 4.0
SCREEN_TEXEL_NEAR, SCREEN_TEXEL_FAR = 0.004, 0.008  # m a colour texel should cover near the seat and elsewhere
# Pictures the player looks straight at (the drawing beside the knight, 0.63 m across, was 64 texels wide: black lines on a
# flat colour show every DXT block at that size) get at least this many texels across.
MIN_SIDE = {"T_SPECIALART_000": 512, "T_SPECIALART_010": 512, "T_SPECIALART_020": 512}


# The wing off the bar's right-hand arches (the crates, its pictures, the door you come in by), seen through the arches:
# a quadrilateral seen from above, glTF x and z, corners in order.
RIGHT_WING = [(1.75, -4.4), (4.45, -5.8), (7.6, -0.3), (5.0, 1.25)]


def in_quad(points, corners, margin):
    """Inside a convex quadrilateral (glTF x and z), widened by margin metres."""
    corners = np.array(corners)
    centre = corners.mean(0)
    inside = np.ones(len(points), bool)
    for i in range(len(corners)):
        a, b = corners[i], corners[(i + 1) % len(corners)]
        d = (b - a) / np.linalg.norm(b - a)
        side = (points[:, 0] - a[0]) * d[1] - (points[:, 2] - a[1]) * d[0]
        centre_side = (centre[0] - a[0]) * d[1] - (centre[1] - a[1]) * d[0]
        inside &= side * np.sign(centre_side) > -margin
    return inside


def bar_region(points, margin):
    """The bar: inside its walls (a trapezoid seen from above, glTF x and z) or in the wing off its right-hand arches,
    widened by margin metres."""
    room = bar_room(points, margin)
    wing = in_quad(points, RIGHT_WING, margin) & (points[:, 1] > -0.6 - margin) & (points[:, 1] < 7.0 + margin)
    return room | wing


def bar_room(points, margin):
    """Inside the bar's walls (a trapezoid seen from above, glTF x and z), widened by margin metres."""
    inside = (points[:, 1] > -0.6 - margin) & (points[:, 1] < 7.0 + margin)
    inside &= (points[:, 2] > -6.3 - margin) & (points[:, 2] < 3.3 + margin)
    for a, b in (((-1.9, -5.8), (-5.9, 2.6)), ((1.0, -5.8), (5.8, 2.6))):  # the left and right walls
        a, b = np.array(a), np.array(b)
        d = (b - a) / np.linalg.norm(b - a)
        side = (points[:, 0] - a[0]) * d[1] - (points[:, 2] - a[1]) * d[0]
        seat_side = (0 - a[0]) * d[1] - (0 - a[1]) * d[0]
        inside &= side * np.sign(seat_side) > -margin
    return inside


def spots_region(spots):
    """Within 2.5 m (across) of the area's capture spots, from 3 m below the lowest eye to 3 m above the highest."""
    spots = np.array([(x / 100, z / 100, y / 100) for x, y, z in spots])
    lo, hi = spots.min(0) - (2.5, 3.0, 2.5), spots.max(0) + (2.5, 3.0, 2.5)
    def region(points, margin):
        return np.all((points > lo - margin) & (points < hi + margin), axis=1)
    return region


def touches(region, triangles, margin):
    """Which triangles (N x 3 x 3) have a corner or their centre in the region: a big floor triangle reaches in with
    its centre far away."""
    inside = region(triangles.mean(1), margin)
    for k in range(3):
        inside |= region(triangles[:, k], margin)
    return inside


def ue_yaw(degrees):
    """The title's yaw (about +Y, 0 looking down -Z) for a UE yaw."""
    return -math.radians(degrees + 90)


# sharp: how far past its usual density a texture may go while the area's textures fit (the small areas have room to spare).
# Per area: its captures, its region, how fine its geometry, lightmap and textures are, its memory for them, and where
# the player starts (eye in glTF metres, UE yaw).
AREAS = {
    # The bar's captures, and the first two of the corridor's: they stand in the right wing by the entrance door and
    # look back across it (the bar's own never look into the wing).
    # (Spots 04 and 07 of the tour were inside solid pieces: black pictures, which smeared the floor and the walls.)
    "bar": dict(pool=True, shots=["walk_", "tour_", "wing_00_", "wing_01_"], region=bar_region, thin=0.0015, texel=0.01, near=2.0, pages=5, textures=14 << 20, cap=1024,
                spawn=((0.0, 1.86, -0.013), -90.0),
                # The wing's far side, across the entrance door: the corridor past it is not in the bar (no floor).
                walls=[((4.45, -5.8), (7.6, -0.3))]),
    # ("also": meshes outside the region that are kept where they are seen from it, here those of the bar through the arch)
    "corridor": dict(also=["SM_Picture", "Door", "Sword"], sharp=4.0, shots=["walk-corridor_"] + [f"wing_{i:02d}_" for i in range(0, 6)], thin=0.0015, texel=0.01, near=1.0, pages=3, textures=12 << 20,
                     cap=1024, spawn=((9.0, 1.65, -1.2), 180.0),
                     spots=[(620, -120, 165), (900, -120, 165), (1200, -120, 165), (1550, -120, 165), (1200, -450, 165), (1550, -600, 165)]),
    "femme": dict(pictures="all", sharp=4.0, shots=["walk-femme_"], thin=0.0015, texel=0.01, near=1.0, pages=3, textures=12 << 20,
                  cap=1024, spawn=((-5.6, 1.65, -3.0), 180.0), spots=[(-560, -300, 165), (-750, -420, 165), (-650, -600, 165)]),
    "stairs": dict(sharp=4.0, shots=["walk-stairs_"], thin=0.0015, texel=0.01, near=1.0, pages=3, textures=12 << 20,
                   cap=1024, spawn=((-6.7, 0.6, -1.1), 210.0),
                   spots=[(-670, -110, 60), (-820, -200, -80), (-965, -280, -215), (-1140, -380, -380)]),
    "restroom": dict(pictures="some", sharp=4.0, shots=["walk-restroom_"], thin=0.0015, texel=0.01, near=1.0, pages=3, textures=12 << 20,
                     cap=1024, spawn=((-14.2, -4.0, -6.0), 0.0), spots=[(-1300, -650, -400), (-1420, -600, -400), (-1350, -540, -400)]),
}
# What --full changes.
FULL = dict(thin=0.0005, texel=0.0075, pages=16, textures=1 << 30, cap=2048)
for _area in AREAS.values():
    if "region" not in _area:
        _area["region"] = spots_region(_area["spots"])


def material_keys(component, prims, slots):
    return [bake.material_key(component, p["material"], slots) for p in prims]


def one_each(comps):
    """The components without the copies: the game has some meshes twice in the same place (the lower bottles and the light
    planes in two sub-levels, the shelf's outline over the shelf). Drawn both, one hides the other: the captures' light went
    to one copy and the console showed the other, black. The copy with the fewest outline materials stays."""
    places, order = {}, []
    for c in comps:
        place = c["mesh"], tuple(np.round(world_matrix(c["transform"]).ravel(), 1) + 0.0)
        outlines = sum("M_Outline" in (m or "") for m in c.get("materials", []))
        if place not in places:
            order.append(place)
        if place not in places or outlines < places[place][0]:
            places[place] = outlines, c
    return [places[place][1] for place in order]


def load_parts(dump, export_dir, slots_by_mesh, area):
    """Each visible component reaching into the area: its primitives thinned to the area's error, in world space, with
    their material keys."""
    comps = one_each(c for c in bake.components(dump, None) if os.path.exists(mesh_file(export_dir, c["mesh"])))
    scales = defaultdict(list)
    for c in comps:
        scales[mesh_file(export_dir, c["mesh"])].append(np.linalg.norm(world_matrix(c["transform"])[:3, :3], axis=0).max())
    drawn, collide, parts, sources = {}, {}, [], {}
    for c in comps:
        path = mesh_file(export_dir, c["mesh"])
        to_world = UE_TO_GLTF @ world_matrix(c["transform"]) @ GLTF_TO_UE
        if path not in sources:
            sources[path] = glb.read(path)
        raw = np.concatenate([p["position"] for p in sources[path]]) @ to_world[:3, :3].T + to_world[:3, 3]
        if not area["region"](raw[::max(1, len(raw) // 4000)], 1.0).any() and not area["region"](
                np.array([raw.min(0), raw.max(0), (raw.min(0) + raw.max(0)) / 2]), 1.0).any() and not any(
                name in c["mesh"] for name in area.get("also", [])):
            continue  # nowhere near the area
        if path not in drawn:
            drawn[path] = thin.thin(sources[path], area["thin"] / max(scales[path]))
            collide[path] = thin.thin(sources[path], COLLIDE_ERROR / max(scales[path]))
        normal_matrix = np.linalg.inv(to_world[:3, :3]).T
        mirrored = np.linalg.det(to_world[:3, :3]) < 0
        def place(prims):
            out = []
            for p in prims:
                q = dict(p)
                q["position"] = p["position"] @ to_world[:3, :3].T + to_world[:3, 3]
                n = p["normal"] @ normal_matrix.T
                q["normal"] = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
                q["indices"] = p["indices"][:, ::-1].copy() if mirrored else p["indices"]  # keep the winding facing out
                out.append(q)
            return out
        prims = place(drawn[path])
        keys = material_keys(c, prims, slots_by_mesh.get(c["mesh"], []))
        everything = np.concatenate([p["position"] for p in prims])
        lo, hi = everything.min(0), everything.max(0)
        parts.append({"component": short(c["name"]), "name": c["name"].split(".", 1)[-1], "prims": prims, "keys": keys, "collide": place(collide[path]),
                      "box": (lo, hi), "near": area["near"] > 1 and bool(np.linalg.norm((lo + hi) / 2 - NEAR_SEAT) < NEAR)})
    return parts


ID_VS = bake.DEPTH_VS
ID_FS = """
#version 330
uniform sampler2D colour_map; uniform float clip, base; uniform bool masked, two_sided;
in float depth; in vec2 tex_uv; in float facing; out float o;
void main() {
    if (!two_sided && facing < 0.0) discard;
    if (masked && texture(colour_map, tex_uv).a < clip) discard;
    o = base + float(gl_PrimitiveID);
}
"""


def seen_triangles(ctx, parts, table, material_dir, cameras, size):
    """Per part and primitive, which triangles any capture saw (drawn at half the captures' size)."""
    program = ctx.program(vertex_shader=ID_VS, fragment_shader=ID_FS)
    w, h = size[0] // 2, size[1] // 2
    fbo = ctx.framebuffer(color_attachments=[ctx.texture((w, h), 1, dtype="f4")], depth_attachment=ctx.depth_texture((w, h)))
    textures, white = {}, ctx.texture((1, 1), 4, bytes([255] * 4))
    def texture_for(key):
        name = table.get(key, {}).get("map")
        if name and name not in textures:
            image = Image.open(os.path.join(material_dir, name)).convert("RGBA")
            t = ctx.texture(image.size, 4, image.tobytes()); t.build_mipmaps(); t.repeat_x = t.repeat_y = True
            textures[name] = t
        return textures.get(name, white)
    draws, base = [], 1
    for i, part in enumerate(parts):
        for j, p in enumerate(part["prims"]):
            data, numbers = bake.flat(p["position"], p["indices"], p["uv0"])
            vbo, ibo = ctx.buffer(data.tobytes()), ctx.buffer(numbers.tobytes())
            vao = ctx.vertex_array(program, [(vbo, "3f 3f 2f", "position", "normal", "uv0")], ibo)
            draws.append((i, j, base, len(p["indices"]), vao, part["keys"][j]))
            base += len(p["indices"])
    seen = np.zeros(base, bool)
    for cam in cameras:
        fbo.use(); fbo.clear(0, 0, 0, 0, depth=1.0); ctx.enable(moderngl.DEPTH_TEST)
        eye, fwd, right, up, tan_half = bake.camera_basis(cam)
        for name, value in (("eye", eye), ("fwd", fwd), ("right", right), ("up", up)):
            program[name] = tuple(float(v) for v in value)
        program["tan_half"] = float(tan_half); program["aspect"] = float(cam.get("aspect", w / h))
        program["world"] = tuple(float(v) for v in GLTF_TO_UE.T.flatten())
        for i, j, first, count, vao, key in draws:
            entry = table.get(key, {})
            texture_for(key).use(0); program["colour_map"] = 0
            program["masked"] = entry.get("blend") == 1; program["clip"] = float(entry.get("clip") or 0.333)
            program["two_sided"] = bool(entry.get("two_sided")); program["base"] = float(first)
            vao.render()
        ctx.disable(moderngl.DEPTH_TEST)
        ids = np.frombuffer(fbo.read(components=1, dtype="f4"), dtype="f4").astype(np.int64)
        seen[np.unique(ids[ids > 0])] = True
    result = {}
    for i, j, first, count, vao, key in draws:
        result[i, j] = seen[first:first + count]
    return result


def lay_out(parts, seen, area):
    """xatlas over every part's seen triangles, at the area's texel (finer by its near factor near the seat), coarser if
    that would take more than its pages; returns per part its pieces per lightmap page and its unseen triangles."""
    import xatlas
    near = area["near"]
    surface = 0.0
    for i, part in enumerate(parts):
        for j, p in enumerate(part["prims"]):
            t = p["position"][p["indices"][seen[i, j]]]
            if len(t):
                surface += 0.5 * np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1).sum() * (near ** 2 if part["near"] else 1)
    texel = max(area["texel"], math.sqrt(surface / (area["pages"] * PAGE * PAGE * 0.85)))
    for _ in range(4):
        atlas, inputs = xatlas.Atlas(), []
        _lay_out_once(xatlas, atlas, inputs, parts, seen, near, texel)
        if atlas.atlas_count <= area["pages"]:
            break
        texel *= 1.1 * math.sqrt(atlas.atlas_count / area["pages"])
    print(f"lightmap: {atlas.atlas_count} pages of {atlas.width}x{atlas.height}, texel {texel * 100:.2f} cm "
          f"({texel * 100 / near:.2f} near the seat), {atlas.utilization}", flush=True)
    return _pieces(atlas, inputs, parts, seen)


def _lay_out_once(xatlas, atlas, inputs, parts, seen, near, texel):
    for i, part in enumerate(parts):
        positions, faces, owners, offset = [], [], [], 0
        for j, p in enumerate(part["prims"]):
            keep = np.nonzero(seen[i, j])[0]
            if len(keep):
                positions.append(p["position"] * (near if part["near"] else 1.0))
                faces.append(p["indices"][keep] + offset)
                owners.append(np.stack([np.full(len(keep), j), keep], 1))
            offset += len(p["position"])
        if faces:
            all_positions = np.concatenate([p["position"] for p in part["prims"]]) * (near if part["near"] else 1.0)
            atlas.add_mesh(all_positions.astype("f4"), np.concatenate(faces).astype("u4"))
            inputs.append((i, np.concatenate(owners), np.cumsum([0] + [len(p["position"]) for p in part["prims"]])))
    pack = xatlas.PackOptions()
    pack.resolution = PAGE; pack.padding = 4; pack.texels_per_unit = 1.0 / texel; pack.bilinear = True
    chart = xatlas.ChartOptions()  # no chart wider than most of a page (a floor at 5 mm a texel is not)
    chart.max_chart_area = (PAGE * 0.6 * texel) ** 2
    chart.max_boundary_length = PAGE * 0.6 * texel * 4
    atlas.generate(chart_options=chart, pack_options=pack)


def _pieces(atlas, inputs, parts, seen):
    pieces = defaultdict(list)   # part -> [(page, prim index, positions, normals, uv0, uv1, triangles)]
    for m, (i, owners, offsets) in enumerate(inputs):
        vmapping, faces, uvs = atlas[m]
        page_of_vertex, _ = atlas.get_mesh_vertex_assignment(m)
        prim_of_vertex = np.searchsorted(offsets, vmapping, side="right") - 1
        part = parts[i]
        for page in np.unique(page_of_vertex):
            if page >= atlas.atlas_count:
                print(f"  {parts[i]['component']}: a chart on no page, drawn without a lightmap", flush=True)
                continue
            for j in range(len(part["prims"])):
                mask = (page_of_vertex[faces[:, 0]] == page) & (prim_of_vertex[faces[:, 0]] == j)
                if not mask.any():
                    continue
                f = faces[mask]
                used, local = np.unique(f, return_inverse=True)
                src = vmapping[used] - offsets[j]
                p = part["prims"][j]
                pieces[i].append({"page": int(page), "prim": j, "position": p["position"][src], "normal": p["normal"][src],
                                  "uv0": p["uv0"][src], "uv1": uvs[used].astype("f4"), "indices": local.reshape(-1, 3).astype(np.uint32)})
    unseen = {}
    for i, part in enumerate(parts):
        for j, p in enumerate(part["prims"]):
            hidden = np.nonzero(~seen[i, j])[0]
            if len(hidden):
                unseen[i, j] = p["indices"][hidden]
    return pieces, unseen, atlas.atlas_count


def dds_blocks(image, fmt):
    """DXT data of one level: DXT1 from tools/dxt.py (half the error of Pillow's), DXT5 through Pillow's DDS writer."""
    if fmt == "DXT1":
        import dxt
        return dxt.encode_dxt1(np.asarray(image.convert("RGB")))
    import io
    buffer = io.BytesIO()
    image.save(buffer, format="DDS", pixel_format=fmt)
    data = buffer.getvalue()
    header = 4 + 124 + (20 if data[84:88] == b"DX10" else 0)
    return data[header:]


def compress(image, fmt, mipmaps=True):
    """All levels of a DXT texture, largest first."""
    levels, level = [], image
    while True:
        levels.append(dds_blocks(level, fmt))
        if not mipmaps or min(level.size) <= 4:
            break
        level = level.resize((max(level.size[0] // 2, 4), max(level.size[1] // 2, 4)), Image.LANCZOS)
    return levels


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("dump"); parser.add_argument("export_dir"); parser.add_argument("materials")
    parser.add_argument("captures"); parser.add_argument("out")
    parser.add_argument("--areas", default=",".join(AREAS), help="the areas to cook (default all): " + ", ".join(AREAS))
    parser.add_argument("--skip-bake", action="store_true", help="use the bake already in OUT/AREA/bake")
    parser.add_argument("--nodraw", metavar="VISIBLE.npz", help="drop the triangles nobody can see (tools/nodraw.py) from the cooked file, "
                        "from this file's mask, which is made first if there is none")
    parser.add_argument("--pack-lightmaps", action="store_true", help="then pack the lightmap pages tighter (tools/lmpack.py: whole blocks moved, nothing "
                        "changes in how it draws), after --nodraw for the bar")
    parser.add_argument("--reuse", action="store_true", help="reuse OUT/AREA/parts.pkl (the thinned parts and what was seen)")
    parser.add_argument("--full", action="store_true", help="no limits of the console's: the finest lightmap, the pictures' own sizes, "
                        "to see how near the PC the bake itself comes (tools/compare.py) before anything is made smaller")
    args = parser.parse_args()
    if args.full:
        for area in AREAS.values():
            area.update(FULL)
    os.makedirs(args.out, exist_ok=True)
    dump = json.load(open(args.dump, encoding="utf-8"))
    table = json.load(open(args.materials, encoding="utf-8"))
    material_dir = os.path.dirname(os.path.abspath(args.materials))
    live_path = os.path.join(os.path.dirname(args.dump), "materials_table.json")
    slots_by_mesh = json.load(open(live_path, encoding="utf-8")).get("mesh_slots", {})
    cameras = [dict(zip("xyz", place), pitch=pitch, yaw=yaw, roll=0.0, fov=90.0, aspect=VIEW[0] / VIEW[1], shot=f"{prefix}_{s:02d}_{d:02d}")
               for prefix, places in capture_tour.spots().items() for s, place in enumerate(places) for d, (pitch, yaw) in enumerate(capture_tour.DIRECTIONS)]
    ctx = moderngl.create_standalone_context(require=430)
    for name in args.areas.split(","):
        print(f"--- {name}", flush=True)
        cook_area(name, AREAS[name], args, ctx, dump, table, material_dir, slots_by_mesh, cameras)


def cook_area(area_name, area, args, ctx, dump, table, material_dir, slots_by_mesh, cameras):
    out = os.path.join(args.out, area_name)
    os.makedirs(out, exist_ok=True)
    cache = os.path.join(out, "parts.pkl")  # the thinned parts and what the captures saw, for cooking again quickly
    if args.reuse and os.path.exists(cache):
        parts, seen = pickle.load(open(cache, "rb"))
    else:
        found = load_parts(dump, args.export_dir, slots_by_mesh, area)
        shots = [c for c in cameras if any(c["shot"].startswith(prefix) for prefix in area["shots"])]
        seen_all = seen_triangles(ctx, found, table, material_dir, shots, VIEW)
        # The area: its triangles inside its region, and those its captures saw.
        parts, seen = [], {}
        for i, part in enumerate(found):
            prims, keys, masks = [], [], []
            for j, p in enumerate(part["prims"]):
                keep = seen_all[i, j] | touches(area["region"], p["position"][p["indices"]], 0.5)
                if keep.any():
                    q = dict(p); q["indices"] = p["indices"][keep]
                    prims.append(q); keys.append(part["keys"][j]); masks.append(seen_all[i, j][keep])
            if not prims:
                continue
            collide = []
            for p in part["collide"]:
                keep = touches(area["region"], p["position"][p["indices"]], 2.5)
                if keep.any():
                    q = dict(p); q["indices"] = p["indices"][keep]; collide.append(q)
            for j, mask in enumerate(masks):
                seen[len(parts), j] = mask
            parts.append(dict(part, prims=prims, keys=keys, collide=collide))
        pickle.dump((parts, seen), open(cache, "wb"))
    print(f"{len(parts)} parts, {sum(len(p['indices']) for part in parts for p in part['prims'])} triangles", flush=True)
    total = sum(len(v) for v in seen.values()); print(f"{sum(int(v.sum()) for v in seen.values())} of {total} triangles seen", flush=True)
    pieces, unseen, pages = lay_out(parts, seen, area)

    # The bake, onto the laid-out pages.
    bake_dir = os.path.join(out, "bake")
    if not args.skip_bake:
        meshes, items = {}, []
        for i, part in enumerate(parts):
            for k, piece in enumerate(pieces[i]):
                path = f"part{i}/{part['component']}#{k}"  # names repeat across the sub-levels: the part number keeps them apart
                meshes[path] = [{"position": piece["position"], "normal": piece["normal"], "uv0": piece["uv0"],
                                 "uv1": piece["uv1"], "indices": piece["indices"], "material": ""}]
                items.append({"component": part["component"], "path": path, "world": GLTF_TO_UE,
                              "keys": [part["keys"][piece["prim"]]], "page": piece["page"]})
        prepared = os.path.join(out, "prepared.pkl")
        pickle.dump({"meshes": meshes, "items": items, "pages": pages}, open(prepared, "wb"))
        tools = os.path.dirname(os.path.abspath(__file__))
        source, pictures = [args.dump, args.export_dir, args.materials], area.get("pictures")
        def run(tool, *arguments):
            subprocess.run([sys.executable, "-I", os.path.join(tools, tool), *arguments, "--prepared", prepared, "--atlas", str(PAGE)], check=True)
        if pictures:
            from_pictures = bake_dir if pictures == "all" else os.path.join(out, "pictures")
            run("bake.py", *source, args.captures, from_pictures, "--check", "0", "--shots-from", ",".join(area["shots"]))
        if pictures != "all":
            run("light.py", *source, bake_dir, "--spots", ",".join(area["shots"]), *(["--pictures", from_pictures] if pictures else []),
                *(["--pool", os.path.join(out, "pool.png")] if area.get("pool") else []))

    # Colour textures: the size each needs, from its surfaces' texel density, then within the budget.
    need = defaultdict(float)
    for i, part in enumerate(parts):
        for j, p in enumerate(part["prims"]):
            name = table.get(part["keys"][j], {}).get("map")
            if not name or not len(p["indices"]):
                continue
            t = p["position"][p["indices"]]; u = p["uv0"][p["indices"]].astype(np.float64)
            surface = 0.5 * np.linalg.norm(np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]), axis=1)
            a, b = u[:, 1] - u[:, 0], u[:, 2] - u[:, 0]
            uv_area = 0.5 * np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0])
            if surface.sum() <= 0 or uv_area.sum() <= 0:
                continue
            metres_per_uv = math.sqrt(surface.sum() / uv_area.sum())
            need[name] = max(need[name], metres_per_uv / (SCREEN_TEXEL_NEAR if part["near"] else SCREEN_TEXEL_FAR))
    sources = {name: open_texture(material_dir, name) for name in need}
    def sizes(scale):
        out = {}
        for texture, texels in need.items():
            full = max(sources[texture].size)
            side = 2 ** int(round(math.log2(max(texels * scale, 16))))
            side = max(side, MIN_SIDE.get(os.path.splitext(os.path.basename(texture))[0], 0))
            out[texture] = max(16, min(side, area["cap"], full))
        return out
    def masked(name):
        return any(table[k].get("map") == name and table[k].get("blend") == 1 for k in table)
    def cost(chosen):
        return sum(s * s * (1 if masked(n) else 0.5) * 4 / 3 for n, s in chosen.items())
    scale = area.get("sharp", 1.0)
    while cost(chosen := sizes(scale)) > area["textures"]:
        scale *= 0.8
    print(f"{len(chosen)} colour textures, {cost(chosen) / 2**20:.1f} MB (scale {scale:.2f})", flush=True)

    from concurrent.futures import ProcessPoolExecutor
    encoders = ProcessPoolExecutor(min(6, os.cpu_count() or 1))  # (each texture on its own core)
    textures, texture_index = [], {}
    for name, side in sorted(chosen.items()):
        image = sources[name].convert("RGBA")
        aspect = image.size[0] / image.size[1]
        # Both sides powers of two (the GPU draws a mipmapped DXT texture of any other size wrongly: a 512 x 288 picture came
        # out as a flat colour); the picture is stretched to it, its UVs still cover the whole of it.
        near_pow2 = lambda v: 2 ** max(2, int(round(math.log2(max(v, 4)))))
        w, h = (side, near_pow2(side / aspect)) if aspect >= 1 else (near_pow2(side * aspect), side)
        image = image.resize((w, h), Image.LANCZOS)
        fmt = "DXT5" if masked(name) and image.getchannel("A").getextrema()[0] < 255 else "DXT1"
        if fmt == "DXT1":
            image = image.convert("RGB")
        texture_index[name] = len(textures)
        textures.append((5 if fmt == "DXT5" else 1, w, h, encoders.submit(compress, image, fmt)))
    lightmap_textures, seen_light = [], []
    for page in range(pages):
        image = Image.open(os.path.join(bake_dir, f"lightmap{page}.png")).convert("RGB").transpose(Image.FLIP_TOP_BOTTOM)
        lightmap_textures.append(len(textures))
        textures.append((1, image.size[0], image.size[1], encoders.submit(compress, image, "DXT1", mipmaps=False)))
        seen_light.append((np.asarray(image).reshape(-1, 3) / 255.0) ** 2)
    textures = [(fmt, w, h, job.result()) for fmt, w, h, job in textures]
    encoders.shutdown()
    unseen_light = float(np.median(np.concatenate(seen_light))) if seen_light else 0.5

    # Materials.
    keys = sorted({k for part in parts for k in part["keys"]})
    material_index = {k: n for n, k in enumerate(keys)}
    json.dump(keys, open(os.path.join(out, "names.json"), "w", encoding="utf-8"))  # for tools/compare.py --names
    materials = []
    for k in keys:
        entry = table.get(k, {})
        colour = [int(max(0, min(1, c)) * 255) for c in bake.lightable(entry)] + [255]
        flags = (1 if entry.get("blend") == 1 else 0) | (2 if entry.get("two_sided") else 0)
        materials.append(struct.pack("<hHf4B", texture_index.get(entry.get("map"), -1), flags, float(entry.get("clip") or 0.333), *colour))

    # Geometry, one draw per part, page and material (each under 65536 vertices).
    vertices, indices, draws = [], [], []
    vertex_count = index_count = 0
    # Positions are numbered over the whole area (0.3 mm steps across 20 m) and lightmap UVs over the page, so those
    # matrices never change; colour UVs (which repeat) over each draw's own range.
    everything = np.concatenate([p["position"] for part in parts for p in part["prims"]])
    position_origin = (everything.min(0) + everything.max(0)) / 2
    position_scale = np.maximum((everything.max(0) - everything.min(0)) / 2, 1e-3) / 32767
    def quantise(values, origin, scale):
        return np.clip(np.round((values - origin) / scale), -32767, 32767).astype("<i2")
    def add_draw(material, page, position, uv0, uv1, triangles):
        nonlocal vertex_count, index_count
        for start in range(0, len(triangles), 20000):
            tri = triangles[start:start + 20000]
            used, local = np.unique(tri, return_inverse=True)
            u = uv0[used].astype(np.float64)
            uv_origin = (u.min(0) + u.max(0)) / 2
            uv_scale = np.maximum((u.max(0) - u.min(0)) / 2, 1e-6) / 32767
            v = np.zeros((len(used), 8), "<i2")
            v[:, 0:3] = quantise(position[used], position_origin, position_scale)
            v[:, 4:6] = quantise(u, uv_origin, uv_scale)
            v[:, 6:8] = quantise(uv1[used], 0.5, 0.5 / 32767)
            vertices.append(v.tobytes()); indices.append(local.astype("<u2").tobytes())
            lo, hi = position[used].min(0), position[used].max(0)
            draws.append(struct.pack("<HhIIII6f14f", material, page, vertex_count, len(used), index_count, local.size, *lo, *hi,
                                     *position_origin, *position_scale, *uv_origin, *uv_scale, 0.5, 0.5, 0.5 / 32767, 0.5 / 32767))
            vertex_count += len(used); index_count += local.size
    for i, part in enumerate(parts):
        for piece in pieces[i]:
            add_draw(material_index[part["keys"][piece["prim"]]], piece["page"], piece["position"], piece["uv0"],
                     piece["uv1"], piece["indices"])
        for j, p in enumerate(part["prims"]):
            if (i, j) in unseen:
                add_draw(material_index[part["keys"][j]], -1, p["position"], p["uv0"], np.zeros((len(p["position"]), 2), "f4"),
                         unseen[i, j])
    index_bytes = b"".join(indices)
    index_bytes += b"\0" * (-len(index_bytes) % 4)

    # Collision.
    triangles = []
    for part in parts:
        lo, hi = part["box"]
        if (hi - lo).max() < SMALL_PROP or part["name"] in NO_COLLISION:
            continue
        for p in part["collide"]:
            triangles.append(p["position"][p["indices"]].reshape(-1, 9))
    for (x0, z0), (x1, z1) in area.get("walls", []):  # invisible walls, floor to well over the head
        bottom, top = -1.0, 5.0
        a, b, c, d = (x0, bottom, z0), (x1, bottom, z1), (x1, top, z1), (x0, top, z0)
        triangles.append(np.array([a + b + c, a + c + d], "f4"))
    triangles = np.concatenate(triangles).astype("<f4")

    # The file.
    texture_records = []
    for fmt, w, h, levels in textures:
        texture_records.append((fmt, w, h, len(levels), b"".join(levels)))
    (eye, yaw) = area["spawn"]
    spawn = struct.pack("<6f", *eye, ue_yaw(yaw), 1.86, 0.3)
    payload = {
        b"MATL": b"".join(materials),
        b"LMAP": struct.pack("<I", pages) + b"".join(struct.pack("<h", t) for t in lightmap_textures) + (b"\0\0" if pages % 2 else b"") + struct.pack("<fI", unseen_light, 1),
        b"VERT": b"".join(vertices),
        b"INDX": index_bytes,
        b"DRAW": b"".join(draws),
        b"COLL": struct.pack("<I", len(triangles)) + triangles.tobytes(),
        b"SPWN": spawn,
    }
    order = [b"TEXR", b"MATL", b"LMAP", b"VERT", b"INDX", b"DRAW", b"COLL", b"SPWN", b"TDAT"]
    header_size = 12 + 12 * len(order)
    texr_size = 20 * len(texture_records)
    offset = header_size
    layout = {}
    for tag in order[:-1]:
        size = texr_size if tag == b"TEXR" else len(payload[tag])
        layout[tag] = (offset, size); offset += size; offset += -offset % 16
    tdat_start = offset
    records, data, at = [], [], tdat_start
    for fmt, w, h, levels, blob in texture_records:
        records.append(struct.pack("<IHHHHII", fmt, w, h, levels, 0, at, len(blob)))
        data.append(blob + b"\0" * (-len(blob) % 16)); at += len(blob) + (-len(blob) % 16)
    payload[b"TEXR"] = b"".join(records)
    layout[b"TDAT"] = (tdat_start, at - tdat_start)
    path = os.path.join(args.out, f"{area_name}.pkl")
    with open(path, "wb") as f:
        f.write(b"PKL1" + struct.pack("<II", 2, len(order)))
        for tag in order:
            f.write(tag + struct.pack("<II", *layout[tag]))
        for tag in order[:-1]:
            f.seek(layout[tag][0]); f.write(payload[tag])
        f.seek(tdat_start); f.write(b"".join(data))
    report = {tag.decode(): round(layout[tag][1] / 2**20, 2) for tag in order}
    print(f"{path}: {os.path.getsize(path) / 2**20:.1f} MB {report}; {len(draws)} draws, {vertex_count} vertices, "
          f"{index_count // 3} triangles, {len(triangles)} collision triangles, unseen light {unseen_light:.2f}")
    if args.nodraw and area_name == "bar":
        import nodraw  # the bar only: it is the one the player walks around in
        if not os.path.exists(args.nodraw):
            nodraw.analyse_file(path, args.nodraw)
        nodraw.apply(path, args.nodraw, path + ".nodraw")
        os.replace(path + ".nodraw", path)
    if args.pack_lightmaps and area_name == "bar" and not args.nodraw:
        print("the bar's lightmaps are not packed here: tools/nodraw.py needs this file's triangle order; run tools/lmpack.py on its result")
    elif args.pack_lightmaps:
        import lmpack  # (the bar: after the triangles nobody sees are gone, which take no room then)
        lmpack.pack(path, path + ".packed")
        os.replace(path + ".packed", path)


if __name__ == "__main__":
    main()
