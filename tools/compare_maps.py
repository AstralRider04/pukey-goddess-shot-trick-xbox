# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Compares scene files from the match's camera places: their sizes, and a page that switches between their pictures.
The first file is the one the others are measured against.

Usage: compare_maps.py OUTFOLDER NAME=FILE.pkl NAME=FILE.pkl ... [--no-open]        (tools/compare_bars.bat: the bar's three)"""
import html, json, math, os, struct, subprocess, sys
import numpy as np
from PIL import Image
import moderngl
import nodraw

# title/src/game/battle.cpp's camera places: metres, and how far it looks down in degrees; always straight at the counter.
SPOTS = [("Bottles", (0, 1.70, 0.40), 0), ("Glasses", (0, 1.648, 0.207), 15), ("Seat", (0, 1.65, 0.02), 0), ("Femme close", (-0.55, 1.90, -0.98), 0),
         ("Scoreboard", (0.60, 1.75, -0.63), 0), ("Picking a glass", (0, 1.448, 0.007), 15), ("Strong drink", (0, 1.65, 0.21), 0),
         ("Bar drink", (0, 1.50, 0.20), 0), ("Tutorial", (0, 1.635, -0.25), 0)]
WIDTH, HEIGHT, ACROSS = 1280, 720, 70.0  # the widescreen picture, 70 degrees across
MASKED, TWO_SIDED, ADDED = 1, 2, 4
CHANGED = 8                               # of 255: less than this is not called a difference

VS = """#version 330
uniform mat4 vp; in vec3 position; in vec2 uv0; in vec2 uv1; out vec2 t0; out vec2 t1;
void main() { t0 = uv0; t1 = uv1; gl_Position = vp * vec4(position, 1.0); }"""
FS = """#version 330
uniform sampler2D colour_map, light_map; uniform bool has_map, has_light, masked, squared, added; uniform vec3 colour; uniform float cut, unseen;
in vec2 t0; in vec2 t1; out vec4 o;
void main() {
    vec4 albedo = has_map ? texture(colour_map, t0) : vec4(colour, 1.0);
    if (masked && albedo.a < cut) discard;
    vec3 light = vec3(unseen);
    if (has_light) { light = texture(light_map, t1).rgb; if (squared) light *= light; }
    o = vec4(clamp(added ? albedo.rgb : albedo.rgb * light * 2.0, 0.0, 1.0), 1.0);
}"""


class Map:
    """A scene file in the PC's graphics memory, drawn as the console draws it (colour x light x 2)."""
    def __init__(self, ctx, name, path):
        self.ctx, self.name, self.path = ctx, name, path
        scene = nodraw.Scene(path)
        self.draws, records, raw = scene.draws(), scene.textures(), scene.bytes(b"MATL")
        self.materials = [struct.unpack_from("<hHf4B", raw, 12 * i) for i in range(len(raw) // 12)]
        light = scene.bytes(b"LMAP")
        count = struct.unpack_from("<I", light)[0]
        tail = 4 + count * 2 + (2 if count % 2 else 0)
        pages = struct.unpack_from(f"<{count}h", light, 4)
        unseen = struct.unpack_from("<f", light, tail)[0]
        squared = tail + 8 <= len(light) and struct.unpack_from("<I", light, tail + 4)[0] == 1
        self.program = ctx.program(vertex_shader=VS, fragment_shader=FS)
        self.program["light_map"], self.program["squared"], self.program["unseen"] = 1, squared, min(0.5, unseen)
        self.textures = []
        for r in records:
            image = nodraw.decode_texture(scene, r)
            t = ctx.texture(image.size, 4, image.tobytes())
            t.build_mipmaps()
            t.anisotropy = 4.0
            self.textures.append(t)
        vertices = np.frombuffer(scene.bytes(b"VERT"), "<i2").reshape(-1, 8).astype(np.float64)
        indices = np.frombuffer(scene.bytes(b"INDX"), "<u2")
        self.parts = []
        for d in self.draws:
            v = vertices[d["first_vertex"]:d["first_vertex"] + d["vertex_count"]]
            flat = np.hstack([d["origin"] + v[:, 0:3] * d["scale"], d["uv_origin"] + v[:, 4:6] * d["uv_scale"], d["light_origin"] + v[:, 6:8] * d["light_scale"]])
            index = indices[d["first_index"]:d["first_index"] + d["index_count"]].astype("u4")
            # (not all materials use every number, and the shader compiler may drop the unused ones' places)
            vao = ctx.vertex_array(self.program, [(ctx.buffer(flat.astype("f4").tobytes()), "3f 2f 2f", "position", "uv0", "uv1")], ctx.buffer(index.tobytes()))
            page = int(d["page"])
            self.parts.append((vao, self.materials[d["material"]], self.textures[pages[page]] if page >= 0 else None))
        self.parts.sort(key=lambda p: p[1][1] & ADDED)  # added light last
        corners, owner = nodraw.triangles_of(scene)[:2]
        self.low, self.high = self.draws["box"][:, :3], self.draws["box"][:, 3:]
        self.counts = self.draws["index_count"] // 3
        size = lambda *tags: sum(scene.sections[t][1] for t in tags if t in scene.sections)
        self.facts = {"File": os.path.getsize(path) / 2**20, "Triangles": len(corners), "Draws": len(self.draws), "Vertices": len(vertices),
                      "Textures": len(records) - count, "Light pages": count, "Light": sum(records[p][6] for p in pages) / 2**20,
                      "Pictures": sum(r[6] for i, r in enumerate(records) if i not in pages) / 2**20, "Shapes": size(b"VERT", b"INDX") / 2**20}

    def picture(self, fbo, resolved, eye, down):
        """The picture from there, as RGBA: alpha 0 where nothing at all was drawn. And the triangles in the parts drawn."""
        pitch = -math.radians(down)
        forward, up = (0, math.sin(pitch), -math.cos(pitch)), (0, math.cos(pitch), math.sin(pitch))
        view = nodraw.view_projection(np.array(eye, float), forward, up, ACROSS)
        view[1] *= WIDTH / HEIGHT
        self.program["vp"].write(view.T.astype("f4").tobytes())
        fbo.use()
        fbo.clear(0, 0, 0, 0, depth=1.0)
        self.ctx.enable(moderngl.DEPTH_TEST)
        for vao, (texture, flags, cut, r, g, b, _), light in self.parts:
            (self.ctx.disable if flags & TWO_SIDED else self.ctx.enable)(moderngl.CULL_FACE)
            p = self.program
            p["has_map"], p["has_light"], p["added"] = texture >= 0, light is not None, flags & ADDED != 0
            p["masked"], p["cut"], p["colour"] = flags & MASKED != 0 and texture >= 0, cut, (r / 255, g / 255, b / 255)
            if texture >= 0:
                self.textures[texture].use(0)
            if light is not None:
                light.use(1)
            if flags & ADDED:
                self.ctx.enable(moderngl.BLEND)
                self.ctx.blend_func = moderngl.ONE, moderngl.ONE
                fbo.depth_mask = False
            vao.render(moderngl.TRIANGLES)
            if flags & ADDED:
                self.ctx.disable(moderngl.BLEND)
                fbo.depth_mask = True
        self.ctx.copy_framebuffer(resolved, fbo)
        image = np.frombuffer(resolved.read(components=4), "u1").reshape(HEIGHT, WIDTH, 4)[::-1]
        # A part is sent whole when its box is at least partly in the picture (title/src/graphics/scene.cpp's Visible).
        corner = np.stack([np.stack([np.where(np.array(k) == 0, self.low, self.high)], 0)[0] for k in np.ndindex(2, 2, 2)], 1)
        clip = np.concatenate([corner, np.ones(corner.shape[:2] + (1,))], 2) @ view.T
        out = np.zeros(len(self.counts), bool)
        for axis in range(3):
            out |= (clip[..., axis] < -clip[..., 3]).all(1) | (clip[..., axis] > clip[..., 3]).all(1)
        return image, int(self.counts[~out].sum())


PAGE = """<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><title>Map comparison</title><style>
body { margin: 0; background: #17131a; color: #eee6ee; font: 15px/1.45 "Segoe UI", sans-serif; } main { max-width: 1280px; margin: 0 auto; padding: 16px; }
h1 { font-size: 20px; margin: 0 0 10px; } .row { display: flex; gap: 6px; flex-wrap: wrap; margin: 8px 0; }
button { background: #2a2330; color: inherit; border: 1px solid #453a4d; border-radius: 6px; padding: 7px 12px; font: inherit; cursor: pointer; }
button[aria-pressed=true] { background: #f0508c; border-color: #f0508c; color: #17070d; font-weight: 600; } :focus-visible { outline: 2px solid #f0508c; outline-offset: 2px; }
#stage { position: relative; aspect-ratio: 16 / 9; background: #000; border-radius: 6px; overflow: hidden; } #stage img { position: absolute; inset: 0; width: 100%; visibility: hidden; }
#stage img.on { visibility: visible; } #facts { min-height: 24px; margin: 8px 0; color: #c9bccb; } .wide { overflow-x: auto; }
table { border-collapse: collapse; margin-top: 8px; font-variant-numeric: tabular-nums; } th, td { padding: 5px 14px 5px 0; text-align: right; border-bottom: 1px solid #332a39; }
th:first-child, td:first-child { text-align: left; } h2 { font-size: 16px; margin: 24px 0 0; } p { color: #c9bccb; } </style></head><body><main>
<h1>Map comparison</h1><div class="row" id="spots"></div><div class="row" id="maps"></div><div id="stage"></div><div id="facts" role="status"></div>
<p>Number keys switch the map, left and right arrows the camera. "Changes" shows what differs from the first map: white where the colour changed, pink where there is a hole.</p>
<h2>Sizes</h2><div class="wide">TABLE</div><h2>From each camera</h2><div class="wide">SPOTTABLE</div></main><script>
const D = DATA; let spot = 0, map = 0; const $ = (id) => document.getElementById(id);
const views = [...D.maps.map((m, i) => [m, "m" + i]), ...D.maps.slice(1).map((m, i) => ["Changes: " + m, "d" + (i + 1)])];
const buttons = (where, names, set) => names.map((n, i) => { const b = document.createElement("button"); b.textContent = n; b.onclick = () => { set(i); show(); }; $(where).append(b); return b; });
const S = buttons("spots", D.spots, (i) => spot = i), M = buttons("maps", views.map((v, i) => (i + 1) + "  " + v[0]), (i) => map = i);
const images = D.spots.map((_, s) => views.map((v) => { const i = new Image(); i.src = s + "_" + v[1] + ".png"; i.alt = D.spots[s] + ", " + v[0]; $("stage").append(i); return i; }));
function show() {
  images.forEach((r, s) => r.forEach((i, m) => i.classList.toggle("on", s === spot && m === map)));
  S.forEach((b, i) => b.setAttribute("aria-pressed", i === spot)); M.forEach((b, i) => b.setAttribute("aria-pressed", i === map));
  const m = map < D.maps.length ? map : map - D.maps.length + 1, f = D.at[spot][m];
  $("facts").textContent = D.maps[m] + ": " + f.triangles.toLocaleString() + " triangles in view" + (m ? ", " + f.changed.toLocaleString() + " of 921,600 pixels changed, " + f.holes.toLocaleString() + " in holes" : "");
}
addEventListener("keydown", (e) => {
  const n = Number(e.key) - 1;
  if (n >= 0 && n < views.length) map = n; else if (e.key === "ArrowRight") spot = (spot + 1) % S.length; else if (e.key === "ArrowLeft") spot = (spot + S.length - 1) % S.length; else return;
  e.preventDefault(); show();
});
show();
</script></body></html>"""


def table(rows):
    cells = lambda tag, row: "<tr>" + "".join(f"<{tag}>{html.escape(str(c))}</{tag}>" for c in row) + "</tr>"
    return "<table>" + cells("th", rows[0]) + "".join(cells("td", r) for r in rows[1:]) + "</table>"


def show(rows):
    wide = [max(len(str(r[i])) for r in rows) for i in range(len(rows[0]))]
    for r in rows:
        print("  ".join(str(c).ljust(w) if i == 0 else str(c).rjust(w) for i, (c, w) in enumerate(zip(r, wide))))
    print()


def main(arguments):
    opening = "--no-open" not in arguments
    out, *files = [a for a in arguments if a != "--no-open"]
    os.makedirs(out, exist_ok=True)
    ctx = moderngl.create_standalone_context(require=330)
    maps = [Map(ctx, *f.split("=", 1)) for f in files]
    fbo = ctx.framebuffer([ctx.renderbuffer((WIDTH, HEIGHT), 4, samples=4)], ctx.depth_renderbuffer((WIDTH, HEIGHT), samples=4))
    resolved = ctx.framebuffer([ctx.renderbuffer((WIDTH, HEIGHT), 4)])

    number = lambda k, v: f"{v:.2f} MB" if isinstance(v, float) else f"{v:,}"
    sizes = [["", *[m.name for m in maps]]] + [[k, *[number(k, m.facts[k]) for m in maps]] for k in maps[0].facts]
    show(sizes)
    at, seen = [], [["Camera", *[f"{m.name}: triangles" for m in maps], *[f"{m.name}: {w}" for m in maps[1:] for w in ("changed px", "hole px")]]]
    for s, (name, eye, down) in enumerate(SPOTS):
        first, here = None, []
        for i, m in enumerate(maps):
            image, triangles = m.picture(fbo, resolved, eye, down)
            Image.fromarray(image[..., :3]).save(os.path.join(out, f"{s}_m{i}.png"))
            if first is None:
                first = image
            gap = np.abs(image[..., :3].astype(int) - first[..., :3]).max(2)
            hole = (first[..., 3] > 127) & (image[..., 3] <= 127)
            if i:
                picture = np.repeat((np.clip(gap * 4, 0, 255) * (gap > CHANGED)).astype("u1")[..., None], 3, 2)
                picture[hole] = (240, 80, 140)
                Image.fromarray(picture).save(os.path.join(out, f"{s}_d{i}.png"))
            here.append({"triangles": triangles, "changed": int((gap > CHANGED).sum()), "holes": int(hole.sum())})
        at.append(here)
        seen.append([name, *[f"{h['triangles']:,}" for h in here], *[f"{h[k]:,}" for h in here[1:] for k in ("changed", "holes")]])
    show(seen)
    data = json.dumps({"maps": [m.name for m in maps], "spots": [s[0] for s in SPOTS], "at": at}).replace("<", "\\u003c")
    page = os.path.abspath(os.path.join(out, "index.html"))
    with open(page, "w", encoding="utf-8") as f:
        f.write(PAGE.replace("SPOTTABLE", table(seen)).replace("TABLE", table(sizes)).replace("DATA", data))
    print(page)
    if opening:
        subprocess.run(["cmd", "/c", "start", "", page], check=False)


if __name__ == "__main__":
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    main(sys.argv[1:])
