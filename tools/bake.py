# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Bakes the game's own look into lightmaps: projects the captures of the running game (tools/capture_tour.py) onto the
scene (tools/scene.py's components) and divides out each surface's colour texture, so that colour texture x lightmap
draws what the game drew there, its lights, shading and grade included, from any point of view.

Each component gets a tile of one atlas, by its area, addressed by its mesh's lightmap UVs (the second UV set, or a new
one from xatlas where that set overlaps). On the GPU, per capture: the scene's depth from the capture's camera, then
every tile drawn in lightmap space, each texel projected into the capture and, where the depth says it was seen, its
colour and the colour texture's colour there added up with a weight that favours head-on, near and central views.
The lightmap is the ratio of the two sums, in display (sRGB-encoded) values as the console's combiners multiply them.

With --glb, also writes the baked scene for the viewer (tools/viewer/baked.html): one primitive per material, in
world space (glTF metres, Y up), the second UV set already placed in the atlas, its colour textures referenced beside it.

Writes OUT/lightmapN.png per atlas page (the ratio over 2, so 0.5 is 1), OUT/lightmap.json (per component its tile and UV source, the
UV sets that are new) and OUT/check_*.png (the bake drawn from capture cameras beside the captures).

usage: bake.py DUMP.json EXPORT_DIR MATERIALS.json CAPTURES_DIR OUT_DIR [--texel 2.5] [--atlas 4096] [--check N]"""
import argparse, json, math, os, sys
import numpy as np
import moderngl
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from scene import GLTF_TO_UE, UE_TO_GLTF, rotation, world_matrix, mesh_file, short, material_key as key_of
import glb
from textures import open_texture

HIDDEN_IN_CAPTURES = ("MI_Fam_Movie", "ChromaKey", "T2DArrayAnimation")
PAD = 4  # texels of gutter around each tile
SPECKLE_SIZE = 5     # texels: the neighbourhood a texel's light is compared with
SPECKLE_RATIO = 1.8  # brighter than this many times its neighbourhood's median: speckle
SPARSE_SIGMA = 6.0  # texels (2.5 cm each): how far a sparsely seen surface averages its seen light
SEAT = np.array([0.0, 0.0, 186.0])  # the player's eyes at the table (UE cm)
NEAR_PLANE = 10.0  # cm: the game draws nothing closer to the camera than this (measured: 10 fits the captures best)
NEAR = 400.0  # pieces this close to the seat get twice the lightmap density


def components(dump, materials):
    """The visible components as the captures saw them, each with its world matrix (UE) and mesh."""
    for c in dump["meshes"]:
        if not c.get("mesh") or not c.get("visible") or c.get("hidden_in_game") or c.get("owner_hidden"):
            continue
        if c.get("render_in_main_pass") is False or c.get("visible_in_scene_capture_only") or "ForCustomDepth" in (c.get("name") or ""):
            continue
        if "LookPlayerCamera" in (c.get("owner") or "") or any(h in m for m in c.get("materials", []) for h in HIDDEN_IN_CAPTURES):
            continue
        yield c


def material_key(component, default, slots):
    mats = component.get("materials", [])
    names = [s["material"].split(".")[-1] for s in slots]
    index = names.index(default) if default in names else (0 if len(mats) == 1 else -1)
    return key_of(mats[index]) if 0 <= index < len(mats) and mats[index] else ""


def lightable(entry):
    """A material's plain colour, none of its channels under a half: the lightmap (up to twice the colour) can then make any
    colour of it (the restroom window's ice is a dark blue that the game lights up to white clouds)."""
    return tuple(max(0.5, float(v)) for v in (entry.get("colour") or [1, 1, 1])[:3])


def flat(position, indices, *others):
    """The triangles' corners one after another (position, the triangle's own normal, then the other arrays), and their
    numbers. The meshes' own normals bend round corners (a stairwell wall's point half away from it), so a camera in front
    of such a wall looked to be behind it; the console goes by the corners' order, and so do these."""
    corners = position[indices.reshape(-1)].astype("f4")
    t = corners.reshape(-1, 3, 3)
    normal = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-12)
    data = np.hstack([corners, np.repeat(normal, 3, 0)] + [a[indices.reshape(-1)] for a in others]).astype("f4")
    return data, np.arange(len(data), dtype="u4")


def uv_overlap(ctx, uv, indices):
    """The share of covered lightmap texels more than one triangle covers, whether the set leaves [0, 1], and the share
    of texels it covers at all (a mesh without lightmap UVs has them all at zero)."""
    size = 256
    target = ctx.framebuffer(color_attachments=[ctx.texture((size, size), 1, dtype="f4")])
    program = ctx.program(vertex_shader="#version 330\nin vec2 uv; void main() { gl_Position = vec4(uv * 2.0 - 1.0, 0, 1); }",
                          fragment_shader="#version 330\nout float c; void main() { c = 1.0; }")
    vbo = ctx.buffer(uv.astype("f4").tobytes())
    ibo = ctx.buffer(indices.astype("u4").tobytes())
    vao = ctx.vertex_array(program, [(vbo, "2f", "uv")], ibo)
    target.use(); target.clear()
    ctx.enable(moderngl.BLEND); ctx.blend_func = moderngl.ONE, moderngl.ONE
    vao.render()
    ctx.disable(moderngl.BLEND)
    counts = np.frombuffer(target.read(components=1, dtype="f4"), dtype="f4")
    for o in (vao, vbo, ibo, program, target):
        o.release()
    covered = (counts >= 1).sum()
    outside = uv.min() < -0.001 or uv.max() > 1.001
    return ((counts > 1).sum() / max(covered, 1)), outside, covered / counts.size


def new_uvs(primitives):
    """One lightmap UV set across a mesh's primitives from xatlas; vertices are split where its seams need."""
    import xatlas
    offsets = np.cumsum([0] + [len(p["position"]) for p in primitives])
    position = np.concatenate([p["position"] for p in primitives]).astype("f4")
    faces = np.concatenate([p["indices"] + offsets[i] for i, p in enumerate(primitives)])
    atlas = xatlas.Atlas()
    atlas.add_mesh(position, faces.astype("u4"))
    options = xatlas.PackOptions(); options.padding = 2; options.resolution = 512
    atlas.generate(pack_options=options)
    vmapping, new_faces, uvs = atlas[0]
    face_start = np.cumsum([0] + [len(p["indices"]) for p in primitives])
    out = []
    for i, p in enumerate(primitives):
        f = new_faces[face_start[i]:face_start[i + 1]]
        used = np.unique(f)
        remap = np.full(len(vmapping), -1, np.int64); remap[used] = np.arange(len(used))
        source = vmapping[used] - offsets[i]
        q = {k: p[k][source] for k in ("position", "normal", "uv0")}
        q.update(uv1=uvs[used].astype("f4"), indices=remap[f].astype("u4"), material=p["material"])
        out.append(q)
    return out


def camera_basis(cam):
    r = rotation(cam["pitch"], cam["yaw"], cam["roll"])
    return np.array([cam["x"], cam["y"], cam["z"]]), r[0], r[1], r[2], math.tan(math.radians(cam["fov"]) / 2)


DEPTH_VS = """
#version 330
uniform mat4 world; uniform vec3 eye, fwd, right, up; uniform float tan_half, aspect;
in vec3 position; in vec3 normal; in vec2 uv0;
out float depth; out vec2 tex_uv; out float facing;
void main() {
    vec3 p = (world * vec4(position, 1.0)).xyz; vec3 d = p - eye; float z = dot(d, fwd);
    depth = z; tex_uv = uv0; facing = dot(normalize(mat3(world) * normal), -d);
    // perspective with the captures' near plane, far 100 m
    float n = NEAR_PLANE, f = 10000.0;
    gl_Position = vec4(dot(d, right) / tan_half, dot(d, up) / tan_half * aspect, (z * (f + n) - 2.0 * f * n) / (f - n), z);
}
""".replace("NEAR_PLANE", str(float(NEAR_PLANE)))
DEPTH_FS = """
#version 330
uniform sampler2D colour_map; uniform float clip; uniform bool masked, two_sided;
in float depth; in vec2 tex_uv; in float facing; out float o;
void main() {
    if (!two_sided && facing < 0.0) discard;  // back faces are not drawn, as in the game
    if (masked && texture(colour_map, tex_uv).a < clip) discard;
    o = depth;
}
"""

ID_FS = """
#version 330
uniform sampler2D colour_map; uniform float clip, id; uniform bool masked, two_sided;
in float depth; in vec2 tex_uv; in float facing; out float o;
void main() {
    if (!two_sided && facing < 0.0) discard;
    if (masked && texture(colour_map, tex_uv).a < clip) discard;
    o = id;
}
"""

BAKE_VS = """
#version 330
uniform mat4 world; uniform vec4 tile;  // tile: x, y, w, h in atlas [0, 1]
in vec3 position; in vec3 normal; in vec2 uv0; in vec2 uv1;
out vec3 p_world; out vec3 n_world; out vec2 tex_uv;
void main() {
    p_world = (world * vec4(position, 1.0)).xyz;
    n_world = normalize(mat3(world) * normal);
    tex_uv = uv0;
    vec2 a = tile.xy + uv1 * tile.zw;
    gl_Position = vec4(a * 2.0 - 1.0, 0.0, 1.0);
}
"""
BAKE_FS = """
#version 330
uniform vec3 eye, fwd, right, up; uniform float tan_half, aspect;
uniform sampler2D capture, depth_map, colour_map;
uniform vec3 colour; uniform bool has_map, two_sided, masked; uniform float clip;
in vec3 p_world; in vec3 n_world; in vec2 tex_uv;
layout(location = 0) out vec4 seen; layout(location = 1) out vec4 base;
void main() {
    vec3 d = p_world - eye; float z = dot(d, fwd);
    if (z < 2.0) discard;
    vec2 ndc = vec2(dot(d, right) / tan_half, dot(d, up) / tan_half * aspect) / z;
    if (abs(ndc.x) > 0.98 || abs(ndc.y) > 0.98) discard;
    vec2 st = vec2(ndc.x * 0.5 + 0.5, 0.5 - ndc.y * 0.5);
    float recorded = texture(depth_map, vec2(st.x, 1.0 - st.y)).r;
    if (abs(recorded - z) > 1.0 + 0.01 * z) discard;  // something else was in front
    vec3 n = normalize(n_world); vec3 v = -normalize(d);
    float facing = dot(n, v); if (two_sided) facing = abs(facing);
    if (facing < 0.15) discard;
    vec4 albedo = has_map ? texture(colour_map, tex_uv) : vec4(colour, 1.0);
    if (masked && albedo.a < clip) discard;
    float centre = 1.0 - 0.5 * dot(ndc, ndc) / 2.0;
    float w = facing * facing * centre / (1.0 + z / 300.0);
    seen = vec4(texture(capture, st).rgb * w, w);
    base = vec4(albedo.rgb * w, w);
}
"""

# The prepared scene's bake keeps every capture's sample of a texel apart and takes their middle: glossy surfaces (the
# tiles) show each camera other reflections, and a mean of them all is a smear of ghosts no camera ever saw.
SAMPLES = 96  # captures kept per texel
PAGES_AT_ONCE = 5  # their memory is 1.6 GB a page: more pages are gathered in several passes over the captures
GATHER_FS = BAKE_FS.replace("#version 330", "#version 430").replace("void main() {", """
layout(std430, binding = 0) buffer Counts { uint counts[]; };
layout(std430, binding = 1) buffer Samples { uint samples[]; };
uniform int side;
void main() {""").replace("seen = vec4(", """
    int texel = int(gl_FragCoord.y) * side + int(gl_FragCoord.x);
    uint slot = atomicAdd(counts[texel], 1u);
    if (slot < SAMPLESu) samples[texel * SAMPLES + int(slot)] = packUnorm4x8(vec4(texture(capture, st).rgb, sqrt(min(w, 1.0))));
    seen = vec4(""").replace("SAMPLES", str(SAMPLES)).replace("Samples { uint samples", "Samples { uint samples")
MIDDLE_CS = """
#version 430
layout(local_size_x = 16, local_size_y = 16) in;
layout(std430, binding = 0) readonly buffer Counts { uint counts[]; };
layout(std430, binding = 1) readonly buffer Kept { uint samples[]; };
layout(rgba32f, binding = 2) writeonly uniform image2D result;
uniform int side; uniform vec2 window;
void main() {
    ivec2 at = ivec2(gl_GlobalInvocationID.xy); int texel = at.y * side + at.x;
    int n = int(min(counts[texel], SAMPLESu));
    if (n == 0) { imageStore(result, at, vec4(0)); return; }
    vec4 s[SAMPLES]; float key[SAMPLES]; float total = 0.0;
    for (int i = 0; i < n; i++) {
        vec4 v = unpackUnorm4x8(samples[texel * SAMPLES + i]); v.a = max(v.a * v.a, 1e-5);
        float k = dot(v.rgb, vec3(0.2126, 0.7152, 0.0722)); total += v.a;
        int j = i; for (; j > 0 && key[j - 1] > k; j--) { s[j] = s[j - 1]; key[j] = key[j - 1]; }
        s[j] = v; key[j] = k;
    }
    // The mean of what lies between the window's shares of the weight, darkest first.
    float lo = window.x * total, hi = window.y * total, at_weight = 0.0; vec3 sum = vec3(0); float kept = 0.0;
    for (int i = 0; i < n; i++) {
        float part = max(min(at_weight + s[i].a, hi) - max(at_weight, lo), 0.0);
        sum += s[i].rgb * part; kept += part; at_weight += s[i].a;
    }
    imageStore(result, at, vec4(sum / max(kept, 1e-9) * total, total));
}
""".replace("SAMPLES", str(SAMPLES))

SHOW_VS = DEPTH_VS.replace("out float facing;", "out float facing; out vec2 lm_uv;") \
    .replace("in vec2 uv0;", "in vec2 uv0; in vec2 uv1; uniform vec4 tile;") \
    .replace("depth = z; tex_uv = uv0;", "depth = z; tex_uv = uv0; lm_uv = tile.xy + uv1 * tile.zw;")
SHOW_FS = """
#version 330
uniform sampler2D colour_map, lightmap; uniform vec3 colour; uniform bool has_map, masked, two_sided; uniform float clip;
in float depth; in vec2 tex_uv; in float facing; in vec2 lm_uv; out vec4 o;
void main() {
    if (!two_sided && facing < 0.0) discard;
    vec4 albedo = has_map ? texture(colour_map, tex_uv) : vec4(colour, 1.0);
    if (masked && albedo.a < clip) discard;
    vec3 light = texture(lightmap, lm_uv).rgb * 2.0;  // unlit parts too: the game tints and grades them
    o = vec4(albedo.rgb * light, 1.0);
}
"""


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("dump"); parser.add_argument("export_dir"); parser.add_argument("materials")
    parser.add_argument("captures"); parser.add_argument("out")
    parser.add_argument("--texel", type=float, default=2.5, help="cm per lightmap texel")
    parser.add_argument("--atlas", type=int, default=4096)
    parser.add_argument("--pages", type=int, default=1, help="atlas pages the tiles may spill onto before they shrink")
    parser.add_argument("--check", type=int, default=4, help="how many captures to redraw for comparison")
    parser.add_argument("--glb", help="write the baked scene here (beside the materials' texture folder)")
    parser.add_argument("--shots", nargs="*", default=[], help="captures to redraw by name, besides")
    parser.add_argument("--prepared", help="a scene the cooker laid out (tools/cook.py): its parts, already in world space "
                        "with their lightmap UVs placed on atlas pages, instead of the dump's meshes")
    parser.add_argument("--window", default="0.35,0.65", help="with --prepared: the share of a texel's samples, darkest first, whose mean "
                        "is its colour (0.45,0.55 about the median, 0,1 the plain mean; above the middle scored best, as what comes "
                        "between a camera and a surface only darkens it); several, with ; between, "
                        "bake each into OUT/w0, OUT/w1 ... from one gathering")
    parser.add_argument("--shots-from", default="", help="only the captures whose names start with these prefixes, comma separated")
    parser.add_argument("--holdout", default="", help="capture name prefixes left out of the bake, to score it on (tools/compare.py)")
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)
    dump = json.load(open(args.dump, encoding="utf-8"))
    table = json.load(open(args.materials, encoding="utf-8"))
    live_path = os.path.join(os.path.dirname(args.dump), "materials_table.json")
    slots_by_mesh = json.load(open(live_path, encoding="utf-8")).get("mesh_slots", {}) if os.path.exists(live_path) else {}
    material_dir = os.path.dirname(os.path.abspath(args.materials))

    ctx = moderngl.create_standalone_context(require=430)
    ctx.disable(moderngl.CULL_FACE)

    # Meshes, with lightmap UVs that do not overlap.
    meshes, uv_source = {}, {}
    items = []
    prepared = None
    if args.prepared:
        import pickle
        prepared = pickle.load(open(args.prepared, "rb"))
        meshes = prepared["meshes"]
        uv_source = {path: "cook" for path in meshes}
        items = prepared["items"]
    for c in ([] if prepared else components(dump, table)):
        path = mesh_file(args.export_dir, c["mesh"])
        if not os.path.exists(path):
            continue
        if path not in meshes:
            prims = glb.read(path)
            uv = np.concatenate([p["uv1"] for p in prims]); offs = np.cumsum([0] + [len(p["uv1"]) for p in prims])
            faces = np.concatenate([p["indices"] + offs[i] for i, p in enumerate(prims)])
            overlap, outside, fill = uv_overlap(ctx, uv, faces)
            if overlap > 0.03 or outside or fill < 0.05:
                prims = new_uvs(prims); uv_source[path] = f"xatlas (overlap {overlap:.0%}, fill {fill:.0%}{', outside' if outside else ''})"
            else:
                uv_source[path] = "mesh"
            for p in prims:
                tri = p["position"][p["indices"]]
                p["area"] = 0.5 * np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1).sum()
                u = p["uv1"][p["indices"]].astype(np.float64); a, b = u[:, 1] - u[:, 0], u[:, 2] - u[:, 0]
                p["uv_area"] = 0.5 * np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]).sum()
            meshes[path] = prims
        world = world_matrix(c["transform"]) @ GLTF_TO_UE
        scale = abs(np.linalg.det(world[:3, :3])) ** (2 / 3)  # area scale (m² in the glb to cm² here)
        area = sum(p["area"] for p in meshes[path]) * scale
        slots = slots_by_mesh.get(c["mesh"], [])
        keys = [material_key(c, p["material"], slots) for p in meshes[path]]
        uv_area = max(sum(p["uv_area"] for p in meshes[path]), 1e-6)
        near = np.linalg.norm(world[:3, 3] - SEAT) < NEAR
        items.append({"component": short(c["name"]), "path": path, "world": world, "area": area, "uv_area": uv_area,
                      "near": bool(near), "keys": keys})
    print(f"{len(items)} components, {len(meshes)} meshes, {sum(1 for v in uv_source.values() if v != 'mesh')} given new lightmap UVs", flush=True)

    # Textures.
    textures = {}
    def texture_for(key):
        entry = table.get(key, {})
        name = entry.get("map")
        if name and name not in textures:
            image = open_texture(material_dir, name).convert("RGBA")  # glTF UVs start at the image's top row, as its bytes do
            t = ctx.texture(image.size, 4, image.tobytes()); t.build_mipmaps(); t.repeat_x = t.repeat_y = True
            t.filter = (moderngl.LINEAR_MIPMAP_LINEAR, moderngl.LINEAR); t.anisotropy = 8.0
            textures[name] = t
        return textures.get(name)
    white = ctx.texture((1, 1), 4, bytes([255, 255, 255, 255]))

    def put(program, name, value):  # uniforms a shader does not use are compiled away
        if name in program:
            program[name] = value

    def material_uniforms(program, key, unit):
        entry = table.get(key, {})
        t = texture_for(key)
        (t or white).use(unit)
        put(program, "colour_map", unit)
        put(program, "has_map", t is not None)
        put(program, "colour", lightable(entry))
        put(program, "masked", entry.get("blend") == 1)
        put(program, "clip", float(entry.get("clip") or 0.333))
        put(program, "two_sided", bool(entry.get("two_sided")))
        put(program, "unlit", bool(entry.get("unlit")))

    depth_prog = ctx.program(vertex_shader=DEPTH_VS, fragment_shader=DEPTH_FS)
    bake_prog = ctx.program(vertex_shader=BAKE_VS, fragment_shader=BAKE_FS)
    show_prog = ctx.program(vertex_shader=SHOW_VS, fragment_shader=SHOW_FS)
    buffers = {}
    for path, prims in meshes.items():
        for j, p in enumerate(prims):
            data = np.hstack([p["position"].astype("f4"), p["normal"].astype("f4"), p["uv0"], p["uv1"]]).astype("f4")
            vbo = ctx.buffer(data.tobytes()); ibo = ctx.buffer(p["indices"].astype("u4").tobytes())
            buffers[path, j] = {"depth_buffers": type("Buffers", (), {"vbo": vbo, "ibo": ibo}),
                "depth": ctx.vertex_array(depth_prog, [(vbo, "3f 3f 2f 8x", "position", "normal", "uv0")], ibo),
                "bake": ctx.vertex_array(bake_prog, [(vbo, "3f 3f 2f 2f", "position", "normal", "uv0", "uv1")], ibo),
                "show": ctx.vertex_array(show_prog, [(vbo, "3f 3f 2f 2f", "position", "normal", "uv0", "uv1")], ibo)}

    def set_camera(program, cam, aspect):
        eye, fwd, right, up, tan_half = camera_basis(cam)
        for name, value in (("eye", eye), ("fwd", fwd), ("right", right), ("up", up)):
            put(program, name, tuple(float(v) for v in value))
        put(program, "tan_half", float(tan_half)); put(program, "aspect", float(aspect))

    def matrix(world):
        return tuple(float(v) for v in world.T.flatten())

    def tile_uniform(i):
        x, y, w, h, _ = rects[i]
        return (x / args.atlas, y / args.atlas, w / args.atlas, h / args.atlas)

    cameras = [json.loads(line) for line in open(os.path.join(args.captures, "cameras.jsonl"), encoding="utf-8")]
    if args.shots_from:
        cameras = [c for c in cameras if c["shot"].startswith(tuple(args.shots_from.split(",")))]
    if args.holdout:
        cameras = [c for c in cameras if not c["shot"].startswith(tuple(args.holdout.split(",")))]
    first = Image.open(os.path.join(args.captures, cameras[0]["shot"] + ".png"))
    W, H = first.size
    depth_fbo = ctx.framebuffer(color_attachments=[ctx.texture((W, H), 1, dtype="f4")], depth_attachment=ctx.depth_texture((W, H)))
    seen_tex = ctx.texture((args.atlas, args.atlas), 4, dtype="f4"); base_tex = ctx.texture((args.atlas, args.atlas), 4, dtype="f4")
    accum = ctx.framebuffer(color_attachments=[seen_tex, base_tex])
    accum.use(); accum.clear()

    def draw_depth(cam):
        depth_fbo.use(); depth_fbo.clear(1e9, 1e9, 1e9, 1e9, depth=1.0)
        ctx.enable(moderngl.DEPTH_TEST); ctx.disable(moderngl.BLEND)
        set_camera(depth_prog, cam, cam.get("aspect", W / H))
        for it in items:
            depth_prog["world"] = matrix(it["world"])
            for j, key in enumerate(it["keys"]):
                material_uniforms(depth_prog, key, 0)
                buffers[it["path"], j]["depth"].render()
        ctx.disable(moderngl.DEPTH_TEST)

    if prepared:
        pages = prepared["pages"]
        rects = [(0, 0, args.atlas, args.atlas, it["page"]) for it in items]
        visible = np.ones(len(items), bool); factor = 1.0
    # Which components any capture saw at all: each capture's view drawn small with component numbers.
    id_prog = ctx.program(vertex_shader=DEPTH_VS, fragment_shader=ID_FS)
    small = (W // 4, H // 4)
    id_fbo = ctx.framebuffer(color_attachments=[ctx.texture(small, 1, dtype="f4")], depth_attachment=ctx.depth_texture(small))
    id_arrays = {key: ctx.vertex_array(id_prog, [(va.vbo, "3f 3f 2f 8x", "position", "normal", "uv0")], va.ibo)
                 for key, va in ((k, v["depth_buffers"]) for k, v in buffers.items())}
    visible = np.zeros(len(items), bool) if not prepared else visible
    for cam in ([] if prepared else cameras):
        id_fbo.use(); id_fbo.clear(0, 0, 0, 0, depth=1.0); ctx.enable(moderngl.DEPTH_TEST)
        set_camera(id_prog, cam, cam.get("aspect", W / H))
        for i, it in enumerate(items):
            id_prog["world"] = matrix(it["world"]); id_prog["id"] = float(i + 1)
            for j, key in enumerate(it["keys"]):
                material_uniforms(id_prog, key, 0)
                id_arrays[it["path"], j].render()
        ctx.disable(moderngl.DEPTH_TEST)
        ids = np.frombuffer(id_fbo.read(components=1, dtype="f4"), dtype="f4").astype(np.int64)
        visible[np.unique(ids[ids > 0]) - 1] = True
    if not prepared:
        print(f"{visible.sum()} of {len(items)} components seen by a capture", flush=True)

    # Tiles: each side such that the part of it the UVs cover holds the area at the texel size (half the texel size near
    # the player's seat; 8 texels for one no capture saw), shelf-packed, scaled down together until they fit.
    def pack(factor):
        sizes = [max(8, min(4096, int(math.sqrt(it["area"] / it["uv_area"]) / args.texel * factor * (2 if it["near"] else 1))))
                 if visible[i] else 8 for i, it in enumerate(items)]
        order = sorted(range(len(items)), key=lambda i: -sizes[i])
        x = y = shelf = page = 0; rects = [None] * len(items)
        for i in order:
            s = sizes[i] + 2 * PAD
            if x + s > args.atlas:
                x, y, shelf = 0, y + shelf, 0
            if y + s > args.atlas:
                x, y, shelf, page = 0, 0, 0, page + 1
                if page >= args.pages:
                    return None
            rects[i] = (x + PAD, y + PAD, sizes[i], sizes[i], page); x += s; shelf = max(shelf, s)
        return rects
    if not prepared:
        factor = 1.0
        while (rects := pack(factor)) is None:
            factor *= 0.9
        pages = max(r[4] for r in rects) + 1
    print(f"{pages} atlas pages of {args.atlas}², texel {args.texel / factor:.2f} cm", flush=True)


    def bake_page(page):
        accum.use(); accum.clear()
        for n, cam in enumerate(cameras):
            image = Image.open(os.path.join(args.captures, cam["shot"] + ".png")).convert("RGB")
            capture = ctx.texture(image.size, 3, image.tobytes())
            # Mipmapped, so a texel takes the capture's mean over its own footprint, as the colour texture it is divided by
            # does: a point sample of the sharp capture over a filtered texture made noise on high-contrast pictures.
            capture.build_mipmaps(); capture.filter = (moderngl.LINEAR_MIPMAP_LINEAR, moderngl.LINEAR); capture.anisotropy = 4.0
            draw_depth(cam)
            accum.use(); ctx.viewport = (0, 0, args.atlas, args.atlas)
            ctx.enable(moderngl.BLEND); ctx.blend_func = moderngl.ONE, moderngl.ONE
            set_camera(bake_prog, cam, cam.get("aspect", W / H))
            capture.use(1); depth_fbo.color_attachments[0].use(2)
            bake_prog["capture"] = 1; bake_prog["depth_map"] = 2
            for i, it in enumerate(items):
                if rects[i][4] != page:
                    continue
                bake_prog["world"] = matrix(it["world"]); bake_prog["tile"] = tile_uniform(i)
                for j, key in enumerate(it["keys"]):
                    material_uniforms(bake_prog, key, 0)
                    buffers[it["path"], j]["bake"].render()
            ctx.disable(moderngl.BLEND)
            capture.release()
            if n % 20 == 0:
                print(f"page {page + 1}/{pages}: capture {n + 1}/{len(cameras)}", flush=True)

        seen = np.frombuffer(seen_tex.read(), dtype="f4").reshape(args.atlas, args.atlas, 4)
        base = np.frombuffer(base_tex.read(), dtype="f4").reshape(args.atlas, args.atlas, 4)
        weight = seen[..., 3:]
        if os.environ.get("BAKE_RAW"):  # for developing the filtering below: the sums as accumulated
            np.savez(os.path.join(os.environ["BAKE_RAW"], f"raw{page}.npz"), seen=seen, base=base)
        covered = weight[..., 0] > 1e-6
        seen_rgb = seen[..., :3] / np.maximum(weight, 1e-9); base_rgb = base[..., :3] / np.maximum(weight, 1e-9)
        # The ratio per channel where the surface has colour to divide by, else by luminance, else what was seen.
        lum = lambda c: c @ np.array([0.2126, 0.7152, 0.0722], "f4")
        ratio = seen_rgb / np.maximum(base_rgb, 0.04)
        dark = base_rgb.max(axis=2) < 0.04
        ratio[dark] = (lum(seen_rgb[dark]) / np.maximum(lum(base_rgb[dark]), 0.04))[:, None]
        ratio = np.clip(ratio, 0, 2)
        from scipy import ndimage
        # Speckle: a texel far brighter than the texels round it took its light from something else in a capture (a red
        # stool or a white tile in front of the counter's dark front); magnified, each shows as a bright diamond. It is
        # counted as not seen, so the average of its neighbours replaces it below.
        light = lum(ratio)
        typical = np.median(light[covered]) if covered.any() else 1.0
        local = ndimage.median_filter(np.where(covered, light, typical).astype("f4"), size=SPECKLE_SIZE)
        bright = covered & (light > SPECKLE_RATIO * local + 0.08)
        # Only lone texels (at most one bright neighbour): a thin neon line has two or more along it and stays.
        neighbours = ndimage.convolve(bright.astype("u1"), np.ones((3, 3), "u1"), mode="constant") - bright
        speckle = bright & (neighbours <= 1)
        covered = covered & ~speckle
        print(f"page {page + 1}: {int(speckle.sum())} speckled texels replaced", flush=True)
        # Sparsely seen surfaces (a face the captures mostly saw past, like the counter's front behind the stools): grown
        # out one by one, their few seen texels make a scatter of diamonds. There every texel, seen or not, takes the
        # average of the seen ones near it (a Gaussian of SPARSE_SIGMA texels, normalised by how many were seen); where
        # most texels were seen they keep their own value.
        density = ndimage.gaussian_filter(covered.astype("f4"), SPARSE_SIGMA, mode="constant")
        keep = np.clip((density - 0.15) / 0.35, 0, 1)[..., None]
        smooth = np.stack([ndimage.gaussian_filter(np.where(covered, ratio[..., ch], 0).astype("f4"), SPARSE_SIGMA, mode="constant")
                           for ch in range(3)], axis=-1) / np.maximum(density, 1e-6)[..., None]
        reached = density > 0.01
        ratio = np.where(covered[..., None], keep * ratio + (1 - keep) * smooth, np.where(reached[..., None], smooth, ratio))
        covered_or_smoothed = covered | reached
        # Gutters: grow covered texels outwards (and into texels no capture saw) a few steps.
        filled = covered_or_smoothed.copy()
        for _ in range(PAD * 3):
            grow = ndimage.binary_dilation(filled) & ~filled
            if not grow.any():
                break
            for ch in range(3):
                total = ndimage.convolve(np.where(filled, ratio[..., ch], 0), np.ones((3, 3)), mode="constant")
                count = ndimage.convolve(filled.astype("f4"), np.ones((3, 3)), mode="constant")
                ratio[..., ch] = np.where(grow, total / np.maximum(count, 1), ratio[..., ch])
            filled |= grow
        # Never seen (and too far from a seen texel to fill): the page's typical light, not full light, which in a dark
        # bar stands out.
        ratio[~filled] = np.median(ratio[covered], axis=0) if covered.any() else 1.0
        lightmap = (np.clip(ratio / 2, 0, 1) * 255 + 0.5).astype(np.uint8)
        in_tiles = np.zeros_like(covered)
        for x, y, w, h, on in rects:
            if on == page:
                in_tiles[y:y + h, x:x + w] = True
        print(f"page {page + 1}: tile texels seen by a capture: {covered[in_tiles].mean():.0%}", flush=True)
        return lightmap

    if prepared:
        lightmaps = bake_prepared(args, ctx, prepared, cameras, table, material_uniforms, set_camera, (W, H))
    else:
        lightmaps = [bake_page(page) for page in range(pages)]
    lm_texs = []
    for page, lightmap in enumerate(lightmaps):
        Image.fromarray(lightmap[::-1]).save(os.path.join(args.out, f"lightmap{page}.png"))
        t = ctx.texture((args.atlas, args.atlas), 3, lightmap.tobytes()); t.filter = (moderngl.LINEAR, moderngl.LINEAR)
        lm_texs.append(t)

    manifest = {"atlas": args.atlas, "pages": pages, "texel_cm": args.texel / factor, "scale": 2.0, "components": [
        {"component": it["component"], "mesh": os.path.relpath(it["path"], args.export_dir).replace("\\", "/"),
         "tile": rects[i], "uv": uv_source[it["path"]]} for i, it in enumerate(items)]}
    json.dump(manifest, open(os.path.join(args.out, "lightmap.json"), "w", encoding="utf-8"), indent=1)

    # Redraw some captures from the bake, beside the captures.
    show_fbo = ctx.framebuffer(color_attachments=[ctx.texture((W, H), 4)], depth_attachment=ctx.depth_texture((W, H)))
    picks = sorted(set(np.linspace(0, len(cameras) - 1, args.check).astype(int))) if args.check else []
    picks += [n for n, cam in enumerate(cameras) if cam["shot"] in args.shots]
    for n in picks:
        cam = cameras[n]
        show_fbo.use(); show_fbo.clear(0, 0, 0, 1, depth=1.0); ctx.enable(moderngl.DEPTH_TEST)
        set_camera(show_prog, cam, cam.get("aspect", W / H))
        show_prog["lightmap"] = 1
        for i, it in enumerate(items):
            lm_texs[rects[i][4]].use(1)
            show_prog["world"] = matrix(it["world"]); show_prog["tile"] = tile_uniform(i)
            for j, key in enumerate(it["keys"]):
                material_uniforms(show_prog, key, 0)
                buffers[it["path"], j]["show"].render()
        ctx.disable(moderngl.DEPTH_TEST)
        drawn = Image.frombytes("RGBA", (W, H), show_fbo.read(components=4)).transpose(Image.FLIP_TOP_BOTTOM).convert("RGB")
        captured = Image.open(os.path.join(args.captures, cam["shot"] + ".png")).convert("RGB")
        pair = Image.new("RGB", (W, H * 2)); pair.paste(captured, (0, 0)); pair.paste(drawn, (0, H))
        if not os.environ.get("BAKE_FULL"): pair.thumbnail((960, 1080))
        pair.save(os.path.join(args.out, f"check_{cam['shot']}.png"))
    if args.glb:
        uris = []
        for page, lightmap in enumerate(lightmaps):
            copy = os.path.splitext(args.glb)[0] + f"_lightmap{page}.png"
            Image.fromarray(lightmap[::-1]).save(copy)
            uris.append(os.path.basename(copy))
        write_glb(args.glb, items, meshes, rects, args.atlas, table, uris)
    print("done ->", args.out)


def filter_page(page, seen, base, labels_of, atlas, root=False):
    """One page's sums into its picture (a process of its own: tools/lightfilter.py takes most of a bake's time).
    root: stored as the square root, which the console squares: DXT1's few steps then lie close together in the dark."""
    import lightfilter
    lines = []
    labels, count = lightfilter.chart_labels(labels_of, page, atlas)
    ratio, covered = lightfilter.finish(seen, base, labels, count, lines.append)
    lines.append(f"texels seen by a capture: {covered[labels > 0].mean():.0%}")
    stored = np.clip(ratio / 2, 0, 1)
    return ((np.sqrt(stored) if root else stored) * 255 + 0.5).astype(np.uint8), lines


def bake_prepared(args, ctx, prepared, cameras, table, material_uniforms, set_camera, size):
    """The cooker's scene (one world matrix, its UVs already on their pages): its pieces merged by page and material, every
    page's samples gathered in one pass over the captures, then the middle of each texel's samples and the filter."""
    from concurrent.futures import ProcessPoolExecutor, ThreadPoolExecutor
    import time
    began = time.time()
    side, pages = args.atlas, prepared["pages"]
    program = ctx.program(vertex_shader=BAKE_VS, fragment_shader=GATHER_FS)
    depth_prog = ctx.program(vertex_shader=DEPTH_VS, fragment_shader=DEPTH_FS)
    middle = ctx.compute_shader(MIDDLE_CS)
    groups = {}
    for it in prepared["items"]:
        for p, key in zip(prepared["meshes"][it["path"]], it["keys"]):
            g = groups.setdefault((it["page"], key), [[], [], 0])
            corners, numbers = flat(p["position"], p["indices"], p["uv0"], p["uv1"])
            g[0].append(corners); g[1].append(numbers + np.uint32(g[2])); g[2] += len(corners)
    world = tuple(float(v) for v in prepared["items"][0]["world"].T.flatten())
    assert all(np.array_equal(it["world"], prepared["items"][0]["world"]) for it in prepared["items"])
    program["world"] = world; depth_prog["world"] = world; program["tile"] = (0.0, 0.0, 1.0, 1.0); program["side"] = side
    draws = []
    for (page, key), (vertices, indices, _) in sorted(groups.items()):
        vbo, ibo = ctx.buffer(np.concatenate(vertices).tobytes()), ctx.buffer(np.concatenate(indices).tobytes())
        draws.append((page, key, ctx.vertex_array(program, [(vbo, "3f 3f 2f 2f", "position", "normal", "uv0", "uv1")], ibo),
                      ctx.vertex_array(depth_prog, [(vbo, "3f 3f 2f 8x", "position", "normal", "uv0")], ibo)))
    W, H = size
    depth_fbo = ctx.framebuffer([ctx.texture((W, H), 1, dtype="f4")], ctx.depth_texture((W, H)))
    slots = min(pages, PAGES_AT_ONCE)  # page p is gathered in slot p % PAGES_AT_ONCE
    sums = [ctx.framebuffer([ctx.texture((side, side), 4, dtype="f4"), ctx.texture((side, side), 4, dtype="f4")]) for _ in range(slots)]
    counts = [ctx.buffer(reserve=side * side * 4) for _ in range(slots)]
    samples = [ctx.buffer(reserve=side * side * SAMPLES * 4) for _ in range(slots)]
    def read(cam):
        image = Image.open(os.path.join(args.captures, cam["shot"] + ".png")).convert("RGB")
        return image.size, image.tobytes()
    def gather(pages_now):
        for page in pages_now:
            slot = page % PAGES_AT_ONCE
            sums[slot].use(); sums[slot].clear(); counts[slot].clear()
        with ThreadPoolExecutor(12) as pool:
            ahead = [pool.submit(read, cam) for cam in cameras[:24]]
            for n, cam in enumerate(cameras):
                image_size, pixels = ahead[n].result(); ahead[n] = None
                if n + 24 < len(cameras):
                    ahead.append(pool.submit(read, cameras[n + 24]))
                # (Mipmapped, so a texel takes the capture's mean over its own footprint, as the colour texture it is divided by does.)
                capture = ctx.texture(image_size, 3, pixels)
                capture.build_mipmaps(); capture.filter = (moderngl.LINEAR_MIPMAP_LINEAR, moderngl.LINEAR); capture.anisotropy = 4.0
                depth_fbo.use(); depth_fbo.clear(1e9, 1e9, 1e9, 1e9, depth=1.0); ctx.enable(moderngl.DEPTH_TEST); ctx.disable(moderngl.BLEND)
                set_camera(depth_prog, cam, cam.get("aspect", W / H)); set_camera(program, cam, cam.get("aspect", W / H))
                for page, key, _, depth in draws:
                    material_uniforms(depth_prog, key, 0); depth.render()
                ctx.disable(moderngl.DEPTH_TEST); ctx.enable(moderngl.BLEND); ctx.blend_func = moderngl.ONE, moderngl.ONE
                capture.use(1); depth_fbo.color_attachments[0].use(2); program["capture"] = 1; program["depth_map"] = 2
                on = -1
                for page, key, gather_vao, _ in draws:
                    if page not in pages_now:
                        continue
                    if page != on:
                        slot = page % PAGES_AT_ONCE
                        sums[slot].use(); counts[slot].bind_to_storage_buffer(0); samples[slot].bind_to_storage_buffer(1); on = page
                    material_uniforms(program, key, 0); gather_vao.render()
                ctx.disable(moderngl.BLEND); ctx.finish(); capture.release()
        ctx.memory_barrier()
        print(f"gathered {len(cameras)} captures onto pages {pages_now[0] + 1} to {pages_now[-1] + 1} of {pages}, {time.time() - began:.0f} s", flush=True)
    labels_of = {"items": [{"page": it["page"], "path": it["path"]} for it in prepared["items"]],
                 "meshes": {path: [{"uv1": m[0]["uv1"], "indices": m[0]["indices"]}] for path, m in prepared["meshes"].items()}}
    middle["side"] = side
    windows = [tuple(float(v) for v in window.split(",")) for window in args.window.split(";")]
    results = {}
    with ProcessPoolExecutor(min(pages * len(windows), 8)) as pool:
        for page, n in [(page, n) for page in range(pages) for n in range(len(windows))]:
            if page % PAGES_AT_ONCE == 0 and n == 0:
                gather(list(range(page, min(page + PAGES_AT_ONCE, pages))))
            slot = page % PAGES_AT_ONCE
            middle["window"] = windows[n]
            counts[slot].bind_to_storage_buffer(0); samples[slot].bind_to_storage_buffer(1)
            sums[slot].color_attachments[0].bind_to_image(2, read=False, write=True)
            middle.run((side + 15) // 16, (side + 15) // 16); ctx.memory_barrier(); ctx.finish()
            seen, base = (np.frombuffer(t.read(), "f4").reshape(side, side, 4) for t in sums[slot].color_attachments)
            most = np.frombuffer(counts[slot].read(), "u4")
            print(f"page {page + 1}: {most[most > 0].mean():.1f} captures a seen texel, at most {most.max()}", flush=True)
            mine = {"items": [it for it in labels_of["items"] if it["page"] == page]}
            mine["meshes"] = {it["path"]: labels_of["meshes"][it["path"]] for it in mine["items"]}
            results[n * pages + page] = pool.submit(filter_page, page, seen, base, mine, side, True)
        out = []
        for n, job in sorted(results.items()):
            page = n % pages
            picture, lines = job.result(); out.append(picture)
            for line in lines:
                print(f"page {page + 1}: {line}", flush=True)
    print(f"baked in {time.time() - began:.0f} s", flush=True)
    for n in range(len(windows) if len(windows) > 1 else 0):
        folder = os.path.join(args.out, f"w{n}"); os.makedirs(folder, exist_ok=True)
        for page in range(pages):
            Image.fromarray(out[n * pages + page][::-1]).save(os.path.join(folder, f"lightmap{page}.png"))
    return out[:pages]


def write_glb(path, items, meshes, rects, atlas, table, lightmap_uris):
    """The scene merged by material: positions in glTF world space, UV0, and UV1 placed in the atlas."""
    groups = {}
    for i, it in enumerate(items):
        to_gltf = UE_TO_GLTF @ it["world"]
        x, y, w, h, page = rects[i]
        for j, key in enumerate(it["keys"]):
            p = meshes[it["path"]][j]
            g = groups.setdefault((key, page), {"position": [], "uv0": [], "uv1": [], "indices": [], "count": 0})
            g["position"].append(p["position"] @ to_gltf[:3, :3].T + to_gltf[:3, 3])
            g["uv0"].append(p["uv0"])
            g["uv1"].append(np.column_stack([(x + p["uv1"][:, 0] * w) / atlas, (y + p["uv1"][:, 1] * h) / atlas]))
            g["indices"].append(p["indices"] + g["count"])
            g["count"] += len(p["position"])
    binary = bytearray()
    gltf = {"asset": {"version": "2.0", "generator": "bake.py"}, "scene": 0, "scenes": [{"nodes": []}], "nodes": [], "meshes": [],
            "materials": [], "textures": [], "images": [], "samplers": [{"wrapS": 10497, "wrapT": 10497}],
            "accessors": [], "bufferViews": [], "buffers": [], "extras": {"lightmaps": lightmap_uris}}
    images = {}

    def add(array, kind, target):
        array = np.ascontiguousarray(array)
        while len(binary) % 4:
            binary.append(0)
        gltf["bufferViews"].append({"buffer": 0, "byteOffset": len(binary), "byteLength": array.nbytes, "target": target})
        binary.extend(array.tobytes())
        accessor = {"bufferView": len(gltf["bufferViews"]) - 1, "componentType": 5126 if array.dtype == np.float32 else 5125,
                    "count": len(array), "type": kind}
        if kind == "VEC3":
            accessor.update(min=array.min(0).tolist(), max=array.max(0).tolist())
        gltf["accessors"].append(accessor)
        return len(gltf["accessors"]) - 1

    for (key, page), g in groups.items():
        entry = table.get(key, {})
        material = {"name": key, "extras": {"masked": entry.get("blend") == 1, "clip": entry.get("clip") or 0.333,
                                            "two_sided": bool(entry.get("two_sided")), "colour": lightable(entry),
                                            "page": page}}
        if entry.get("map"):
            if entry["map"] not in images:
                gltf["images"].append({"uri": entry["map"]})
                gltf["textures"].append({"source": len(gltf["images"]) - 1, "sampler": 0})
                images[entry["map"]] = len(gltf["textures"]) - 1
            material["pbrMetallicRoughness"] = {"baseColorTexture": {"index": images[entry["map"]]}}
        gltf["materials"].append(material)
        attributes = {"POSITION": add(np.concatenate(g["position"]).astype("f4"), "VEC3", 34962),
                      "TEXCOORD_0": add(np.concatenate(g["uv0"]).astype("f4"), "VEC2", 34962),
                      "TEXCOORD_1": add(np.concatenate(g["uv1"]).astype("f4"), "VEC2", 34962)}
        indices = add(np.concatenate(g["indices"]).astype("u4").reshape(-1), "SCALAR", 34963)
        gltf["meshes"].append({"name": key, "primitives": [{"attributes": attributes, "indices": indices, "material": len(gltf["materials"]) - 1}]})
        gltf["nodes"].append({"name": key, "mesh": len(gltf["meshes"]) - 1})
        gltf["scenes"][0]["nodes"].append(len(gltf["nodes"]) - 1)
    while len(binary) % 4:
        binary.append(0)
    gltf["buffers"].append({"byteLength": len(binary)})
    text = json.dumps(gltf).encode()
    text += b" " * (-len(text) % 4)
    with open(path, "wb") as f:
        f.write(b"glTF" + (2).to_bytes(4, "little") + (12 + 8 + len(text) + 8 + len(binary)).to_bytes(4, "little"))
        f.write(len(text).to_bytes(4, "little") + b"JSON" + text)
        f.write(len(binary).to_bytes(4, "little") + b"BIN\x00" + bytes(binary))
    print(f"{len(groups)} materials -> {path}")


if __name__ == "__main__":
    main()
