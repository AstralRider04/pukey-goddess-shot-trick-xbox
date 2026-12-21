# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Measures how far a cooked area is from the PC game: draws the scene file (.pkl) the console loads, as title/src/graphics/scene.cpp
draws it, from the cameras of the PC captures (tools/capture_tour.py), and scores each picture against its capture.

All numbers are 8-bit display levels (0-255), over the pixels, mean of the absolute difference of R, G and B:
  error   at 960 x 540 (both pictures averaged down), about the detail a 480p screen can show
  light   at 120 x 67: the lighting alone, textures and edges averaged out
  bias    the signed difference of "light" (ours - the PC's): negative, ours is darker
  detail  the fine contrast of ours over the PC's (1 the same, below 1 blurrier)
then per material, which surfaces the error is on (its share of the whole error, and its own error, light bias and pixels).

usage: compare.py AREA.pkl MATERIALS_REPORT_OUT_DIR CAPTURES_DIR --shots tour_,wing_00_ [--worst 8] [--names KEYS.json] [--limit N]"""
import argparse, json, os, struct, sys
from concurrent.futures import ThreadPoolExecutor
import numpy as np
import moderngl
from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bake import NEAR_PLANE, camera_basis
from dxt import decode_dxt1

DRAW = np.dtype([("material", "<u2"), ("page", "<i2"), ("first_vertex", "<u4"), ("vertices", "<u4"), ("first_index", "<u4"),
                 ("indices", "<u4"), ("lo", "<f4", 3), ("hi", "<f4", 3), ("po", "<f4", 3), ("ps", "<f4", 3),
                 ("uo", "<f4", 2), ("us", "<f4", 2), ("lo_", "<f4", 2), ("ls", "<f4", 2)])
MATERIAL = np.dtype([("texture", "<i2"), ("flags", "<u2"), ("clip", "<f4"), ("colour", "u1", 4)])

VS = """
#version 330
uniform vec3 eye, fwd, right, up; uniform float tan_half, aspect, n;
uniform vec3 po, ps; uniform vec2 uo, us, lo, ls;
in vec4 position; in vec2 uv; in vec2 st;
out vec2 colour_uv; out vec2 light_uv;
void main() {
    vec3 d = po + position.xyz * ps - eye; float z = dot(d, fwd);
    colour_uv = uo + uv * us; light_uv = lo + st * ls;
    float f = 120.0;
    gl_Position = vec4(dot(d, right) / tan_half, dot(d, up) / tan_half * aspect, (z * (f + n) - 2.0 * f * n) / (f - n), z);
}
"""
FS = """
#version 330
uniform sampler2D colour_map, light_map; uniform vec4 colour; uniform bool has_map, has_light, masked, squared; uniform float clip, id;
in vec2 colour_uv; in vec2 light_uv;
layout(location = 0) out vec4 o; layout(location = 1) out float which;
void main() {
    vec4 c = has_map ? texture(colour_map, colour_uv) : vec4(1.0);
    if (masked && c.a < clip) discard;
    vec3 rgb = min(c.rgb * colour.rgb, 1.0);
    if (has_light) { vec3 l = texture(light_map, light_uv).rgb; rgb *= (squared ? l * l : l) * 2.0; }
    o = vec4(rgb, 1.0); which = id;
}
"""


def decode_dxt5_alpha(data, width, height):
    n = (width // 4) * (height // 4)
    raw = np.frombuffer(data, "u1")[:n * 16].reshape(n, 16)
    a0, a1 = raw[:, 0].astype(np.int32), raw[:, 1].astype(np.int32)
    bits = np.zeros(n, np.uint64)
    for k in range(6):
        bits |= raw[:, 2 + k].astype(np.uint64) << np.uint64(8 * k)
    eight = a0 > a1
    pal = [a0, a1] + [np.where(eight, ((7 - k) * a0 + k * a1) // 7, ((5 - k) * a0 + k * a1) // 5 if k < 5 else (0 if k == 5 else 255)) for k in range(1, 7)]
    pal = np.stack([np.broadcast_to(p, (n,)) for p in pal], 1)
    idx = ((bits[:, None] >> (np.arange(16, dtype=np.uint64) * np.uint64(3))) & np.uint64(7)).astype(np.int64)
    return np.take_along_axis(pal, idx, 1).reshape(height // 4, width // 4, 4, 4).transpose(0, 2, 1, 3).reshape(height, width).astype(np.uint8)


def load(ctx, path):
    data = open(path, "rb").read()
    _, count = struct.unpack_from("<II", data, 4)
    sections = {}
    for i in range(count):
        tag, at, size = struct.unpack_from("<4sII", data, 12 + 12 * i)
        sections[tag.decode()] = data[at:at + size]
    textures = []
    for i in range(len(sections["TEXR"]) // 20):
        fmt, w, h, levels, _, at, size = struct.unpack_from("<IHHHHII", sections["TEXR"], 20 * i)
        texture = None
        for level in range(levels):
            lw, lh = max(w >> level, 1), max(h >> level, 1)
            cw, ch = (lw + 3) // 4 * 4, (lh + 3) // 4 * 4; nbytes = (cw // 4) * (ch // 4) * (16 if fmt == 5 else 8)
            blob = data[at:at + nbytes]; at += nbytes
            rgba = np.full((ch, cw, 4), 255, np.uint8)
            if fmt == 5:
                blocks = np.frombuffer(blob, "u1").reshape(-1, 16)
                rgba[..., 3] = decode_dxt5_alpha(blob, cw, ch)
                rgba[..., :3] = decode_dxt1(blocks[:, 8:].tobytes(), cw, ch)
            else:
                rgba[..., :3] = decode_dxt1(blob, cw, ch)
            rgba = np.ascontiguousarray(rgba[:lh, :lw])
            if level == 0:
                texture = ctx.texture((lw, lh), 4, rgba.tobytes())
                if levels > 1:
                    texture.build_mipmaps(0, levels - 1)  # (makes the levels; each is then replaced by the file's own)
                    texture.filter = (moderngl.LINEAR_MIPMAP_LINEAR, moderngl.LINEAR); texture.anisotropy = 4.0
                else:
                    texture.filter = (moderngl.LINEAR, moderngl.LINEAR)
            else:
                texture.write(rgba.tobytes(), level=level)
        textures.append(texture)
    pages, = struct.unpack_from("<I", sections["LMAP"])
    page_textures = struct.unpack_from(f"<{pages}h", sections["LMAP"], 4)
    tail = 4 + pages * 2 + (2 if pages % 2 else 0)
    unseen, = struct.unpack_from("<f", sections["LMAP"], tail)
    squared = len(sections["LMAP"]) >= tail + 8 and struct.unpack_from("<I", sections["LMAP"], tail + 4)[0] == 1
    for t in page_textures:
        textures[t].repeat_x = textures[t].repeat_y = False
    return dict(textures=textures, pages=page_textures, unseen=unseen, squared=squared, materials=np.frombuffer(sections["MATL"], MATERIAL),
                draws=np.frombuffer(sections["DRAW"], DRAW), vertices=sections["VERT"], indices=sections["INDX"])


def down(a, n):
    h, w = a.shape[0] // n * n, a.shape[1] // n * n
    return a[:h, :w].reshape(h // n, n, w // n, n, -1).mean((1, 3))


def score(capture, ours, ids, draws):
    pc, us = down(capture.astype("f4"), 2), down(ours.astype("f4"), 2)
    difference = us - pc
    error = np.abs(difference).mean(2)
    pc8, us8 = down(pc, 8), down(us, 8)
    def fine(a, coarse):
        h, w = coarse.shape[0] * 8, coarse.shape[1] * 8
        return np.abs(a[:h, :w] - np.repeat(np.repeat(coarse, 8, 0), 8, 1)).mean()
    which = ids[::2, ::2][:error.shape[0], :error.shape[1]].astype(np.int64).ravel()
    count = np.bincount(which, minlength=draws + 1)
    total = np.bincount(which, error.ravel(), minlength=draws + 1)
    signed = np.stack([np.bincount(which, difference[..., c].ravel(), minlength=draws + 1) for c in range(3)], 1)
    level = np.bincount(which, pc.mean(2).ravel(), minlength=draws + 1)
    return dict(error=float(error.mean()), light=float(np.abs(us8 - pc8).mean()), bias=(us8 - pc8).mean((0, 1)).tolist(),
                detail=float(fine(us, us8) / max(fine(pc, pc8), 1e-3)), level=float(pc.mean())), count, total, signed, level


def renderer(ctx, scene, W, H, near=NEAR_PLANE / 100):
    """A function that draws the scene from a capture's camera: the picture, and per pixel its draw's number + 1 (0: nothing)."""
    program = ctx.program(vertex_shader=VS, fragment_shader=FS)
    vertices = ctx.buffer(scene["vertices"])
    # Each draw's indices count from its own first vertex: made absolute, for one vertex array.
    indices = np.frombuffer(scene["indices"], "<u2").astype("<u4").copy()
    for d in scene["draws"]:
        indices[d["first_index"]:d["first_index"] + d["indices"]] += d["first_vertex"]
    vao = ctx.vertex_array(program, [(vertices, "4i2 2i2 2i2", "position", "uv", "st")], ctx.buffer(indices.tobytes()))
    S = 4  # antialiasing samples, as on the console
    many = ctx.framebuffer([ctx.renderbuffer((W, H), 4, samples=S), ctx.renderbuffer((W, H), 1, samples=S, dtype="f4")], ctx.depth_renderbuffer((W, H), samples=S))
    one = ctx.framebuffer([ctx.texture((W, H), 4), ctx.texture((W, H), 1, dtype="f4")])
    program["colour_map"] = 0; program["light_map"] = 1; program["n"] = float(near); program["squared"] = bool(scene["squared"])
    draws, materials = scene["draws"], scene["materials"]
    order = sorted(range(len(draws)), key=lambda i: (materials[draws[i]["material"]]["flags"] & 4, materials[draws[i]["material"]]["flags"] & 1, materials[draws[i]["material"]]["texture"], draws[i]["page"]))

    def render(cam):
        eye, fwd, right, up, tan_half = camera_basis(cam)
        gltf = lambda v, s=1.0: (float(v[0] * s), float(v[2] * s), float(v[1] * s))
        program["eye"] = gltf(eye, 0.01); program["fwd"] = gltf(fwd); program["right"] = gltf(right); program["up"] = gltf(up)
        program["tan_half"] = float(tan_half); program["aspect"] = float(cam.get("aspect", W / H))
        many.use(); many.clear(0, 0, 0, 1, depth=1.0); ctx.enable(moderngl.DEPTH_TEST); ctx.front_face = "ccw"; ctx.cull_face = "back"
        for i in order:
            d, m = draws[i], materials[draws[i]["material"]]
            for name, field in (("po", "po"), ("ps", "ps"), ("uo", "uo"), ("us", "us"), ("lo", "lo_"), ("ls", "ls")):
                program[name] = tuple(float(v) for v in d[field])
            has_map, has_light = m["texture"] >= 0, d["page"] >= 0
            if has_map:
                scene["textures"][m["texture"]].use(0)
            if has_light:
                scene["textures"][scene["pages"][d["page"]]].use(1)
            base = np.ones(3) if has_map else m["colour"][:3] / 255.0
            added = bool(m["flags"] & 4)  # light added over what is drawn (tools/glow.py), in its own brightness
            if not has_light and not added:
                base = base * min(1.0, scene["unseen"] * 2)
            if added:
                ctx.enable(moderngl.BLEND); ctx.blend_func = moderngl.ONE, moderngl.ONE; many.depth_mask = False
            program["colour"] = (*map(float, base), 1.0); program["has_map"] = bool(has_map); program["has_light"] = bool(has_light)
            program["masked"] = bool(m["flags"] & 1 and has_map); program["clip"] = float(m["clip"]); program["id"] = 0.0 if added else float(i + 1)
            (ctx.disable if m["flags"] & 2 else ctx.enable)(moderngl.CULL_FACE)
            vao.render(vertices=int(d["indices"]), first=int(d["first_index"]))
            if added:
                ctx.disable(moderngl.BLEND); many.depth_mask = True
        ctx.disable(moderngl.CULL_FACE | moderngl.DEPTH_TEST)
        ctx.copy_framebuffer(one, many)
        picture = np.frombuffer(one.read(components=3), np.uint8).reshape(H, W, 3)[::-1]
        ids = np.frombuffer(one.read(components=1, attachment=1, dtype="f4"), "f4").reshape(H, W)[::-1]
        return picture, ids
    return render


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("scene"); parser.add_argument("out"); parser.add_argument("captures")
    parser.add_argument("--shots", required=True, help="capture name prefixes, comma separated")
    parser.add_argument("--worst", type=int, default=8, help="how many of the worst pictures to save beside their captures")
    parser.add_argument("--names", help="JSON list of material names, by material number")
    parser.add_argument("--lightmaps", help="a bake directory whose lightmapN.png are drawn instead of the file's own pages (no DXT1)")
    parser.add_argument("--limit", type=int, help="only so many captures, evenly taken")
    parser.add_argument("--near", type=float, default=NEAR_PLANE, help="cm: what is closer to the camera than this is not drawn")
    args = parser.parse_args()
    os.makedirs(args.out, exist_ok=True)
    prefixes = tuple(args.shots.split(","))
    cameras = [c for c in map(json.loads, open(os.path.join(args.captures, "cameras.jsonl"), encoding="utf-8")) if c["shot"].startswith(prefixes)]
    if args.limit and args.limit < len(cameras):
        cameras = [cameras[i] for i in np.linspace(0, len(cameras) - 1, args.limit).astype(int)]
    ctx = moderngl.create_standalone_context(require=430)
    scene = load(ctx, args.scene)
    if args.lightmaps:  # (a bake's own pictures: square roots)
        scene["squared"] = True
        for i, t in enumerate(scene["pages"]):
            image = Image.open(os.path.join(args.lightmaps, f"lightmap{i}.png")).convert("RGBA").transpose(Image.FLIP_TOP_BOTTOM)
            scene["textures"][t] = ctx.texture(image.size, 4, image.tobytes())
            scene["textures"][t].filter = (moderngl.LINEAR, moderngl.LINEAR); scene["textures"][t].repeat_x = scene["textures"][t].repeat_y = False
    W, H = Image.open(os.path.join(args.captures, cameras[0]["shot"] + ".png")).size
    draws, render = scene["draws"], renderer(ctx, scene, W, H, args.near / 100)
    names = json.load(open(args.names, encoding="utf-8")) if args.names else [str(i) for i in range(len(scene["materials"]))]
    names += [f"(added {i})" for i in range(len(names), len(scene["materials"]))]  # (the light pool, tools/glow.py)
    read = lambda cam: np.asarray(Image.open(os.path.join(args.captures, cam["shot"] + ".png")).convert("RGB"))
    results, n = [], len(draws)
    count, total, level, signed = np.zeros(n + 1), np.zeros(n + 1), np.zeros(n + 1), np.zeros((n + 1, 3))
    with ThreadPoolExecutor(8) as pool:
        batch = 16
        for start in range(0, len(cameras), batch):
            some = cameras[start:start + batch]
            captures = [pool.submit(read, cam) for cam in some]
            jobs = []
            for cam, capture in zip(some, captures):
                picture, ids = render(cam)
                jobs.append((cam, pool.submit(lambda c, p, i: score(c.result(), p, i, n), capture, picture.copy(), ids.copy())))
            for cam, job in jobs:
                row, c, t, s, l = job.result()
                results.append(dict(row, shot=cam["shot"])); count += c; total += t; signed += s; level += l
    mean = lambda key: float(np.mean([r[key] for r in results]))
    bias = np.mean([r["bias"] for r in results], 0)
    print(f"{os.path.basename(args.scene)}: {len(results)} captures: error {mean('error'):.2f}, light {mean('light'):.2f}, "
          f"bias {bias[0]:+.2f} {bias[1]:+.2f} {bias[2]:+.2f}, detail {mean('detail'):.2f}, the PC's level {mean('level'):.1f}")
    by = {}
    for i in range(n + 1):
        key = "(nothing drawn)" if i == 0 else names[draws[i - 1]["material"]] + (" [unseen]" if draws[i - 1]["page"] < 0 else "")
        a = by.setdefault(key, [0, 0, 0, np.zeros(3)]); a[0] += count[i]; a[1] += total[i]; a[2] += level[i]; a[3] += signed[i]
    table = sorted(((k, *v) for k, v in by.items() if v[0]), key=lambda r: -r[2])
    print(f"{'share':>6} {'pixels':>7} {'error':>6} {'PC':>6}  bias R G B            material")
    for key, c, t, l, s in table[:28]:
        print(f"{t / total.sum():6.1%} {c / count.sum():7.2%} {t / c:6.1f} {l / c:6.1f}  {s[0] / c:+6.1f} {s[1] / c:+6.1f} {s[2] / c:+6.1f}  {key[:110]}")
    results.sort(key=lambda r: -r["error"])
    print("worst:", ", ".join(f"{r['shot']} {r['error']:.1f}" for r in results[:12]))
    json.dump(dict(shots=results, materials=[dict(name=k, pixels=c / count.sum(), share=t / total.sum(), error=t / c, pc=l / c, bias=(s / c).tolist())
                                             for k, c, t, l, s in table]), open(os.path.join(args.out, "report.json"), "w"), indent=1)
    cams = {c["shot"]: c for c in cameras}
    for r in results[:args.worst]:
        ours, capture = render(cams[r["shot"]])[0], read(cams[r["shot"]])
        heat = np.clip(np.abs(ours.astype(int) - capture).mean(2) * 4, 0, 255).astype(np.uint8)
        sheet = Image.new("RGB", (W * 3 // 2, H // 2))
        for k, a in enumerate((capture, ours, np.repeat(heat[..., None], 3, 2))):
            sheet.paste(Image.fromarray(a).resize((W // 2, H // 2), Image.BOX), (k * W // 2, 0))
        sheet.save(os.path.join(args.out, f"{r['shot']}.png"))


if __name__ == "__main__":
    main()
