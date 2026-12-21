# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""The battle's moving props as small scene files the title draws with DrawScene (docs/battle/props.md has what moves how):

    title/data/props_board.pkl     BP_Board's SM_Board01 plus the two SM_BoardTube01 tubes (BoardMesh space, so one matrix moves all)
    title/data/props_liquid_fam.pkl, props_liquid_player.pkl   SM_BoardLiquid_Wave in the Fam (pink) and player (green) colour
    title/data/props_eye.pkl       a unit-diameter (1 m, as the engine's Sphere) UV sphere in the eye colour
    title/data/props_shelf.pkl     BP_DrinkBoard's SM_ChainShelf01 (plank and chains)

Each file is a scene as tools/cook.py writes (PKL1 version 2) in the mesh's own space: glTF metres, Y up, which is
(UE X, UE Z, UE Y) / 100 of the actor's component. All draws are page -1 (no lightmap) so the colour is texture (or
material colour) times min(1, unseen_light * 2): unseen_light 0.5 shows the texture as it is. COLL is empty, SPWN is a
dummy (the loader insists on one).

DrawScene loads each draw's own dequantisation matrix into GL_MODELVIEW (replacing it), so a prop's model matrix goes into
the projection argument: DrawScene(scene, projection * view * model, light). The model matrix of a prop at UE location L,
rotation R and scale S is UE_TO_GLTF * translate(L) * R * scale(S) * GLTF_TO_UE (tools/scene.py), or build it straight in
glTF space: translate(L.x, L.z, L.y)/100 and a yaw about +Y of -yaw (UE yaw is about Z, and the swap mirrors it).

Pivots in each file's own frame (metres): board: the BoardMesh origin (0,0,0), the tubes at x = -0.20 / +0.20 (their own
origin is the tube's centre column, bottom at y -0.2135 and top at +0.2221); liquid: its bottom centre (0,0,0), full tube
at y 0.3947, scale Y alone to fill; eye: the centre; shelf: the plank's bottom centre, chains rise to y 1.579.
Run with the repo's venv: tools/.venv/Scripts/python.exe -I tools/make_props.py"""
import io, math, os, struct, sys
import numpy as np
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import glb, thin, dxt

CONTENT = os.path.join(ROOT, "assets", "export", "PUKEY_GODDESS_SHOT_TRICK", "Content", "Bacchus", "Art", "Enviroment", "Prop")
OUT = os.path.join(ROOT, "title", "data")
ORDER = [b"TEXR", b"MATL", b"LMAP", b"VERT", b"INDX", b"DRAW", b"COLL", b"SPWN", b"TDAT"]

BOARD_TEXTURE_SIDE = 512         # T_Board01_C is 1024 x 1024
SHELF_TEXTURE_SIDE = 512         # T_ChainShelf01_C is 1024 x 1024
BOARD_LIGHT = 0.5                # unseen_light: the texture as it is (0.4 looked too dark on the console)
SHELF_LIGHT = 0.4
FLAT_LIGHT = 0.5                 # the unlit parts (liquid, eyes) show their colour as it is
BOARD_TINT = (0xDB, 0xCD, 0xD8)  # MI_SRS_ScoreBoard "Base Color Tint" (0.704, 0.606, 0.683 linear), multiplied into the texture
FAM_LIQUID = (0xF1, 0xAA, 0xCD)  # the PC's liquid as seen; MI_BoardLiquid_Fam's Color alone is DF3B83, its glow and veins lighten it
PLAYER_LIQUID = (0x6D, 0xE2, 0xC3)  # the same (MI_BoardLiquid_Player Color 05D39A)
EYE_COLOUR = (0xEB, 0x47, 0x9F)  # MI_BoardEye_P1_R1 CenterColor


def mesh(name):
    return glb.read(os.path.join(CONTENT, "Mesh", name + ".glb"))


def texture(name):
    return Image.open(os.path.join(CONTENT, "Texture", name + ".png")).convert("RGBA")


def levels(image, fmt):
    """All mip levels of a DXT texture, largest first (power-of-two sides)."""
    out, level = [], image
    while True:
        if fmt == "DXT1":
            out.append(dxt.encode_dxt1(np.asarray(level.convert("RGB"))))
        else:
            buffer = io.BytesIO()
            level.save(buffer, format="DDS", pixel_format="DXT5")
            data = buffer.getvalue()
            out.append(data[4 + 124 + (20 if data[84:88] == b"DX10" else 0):])
        if min(level.size) <= 4:
            return out
        level = level.resize((max(level.size[0] // 2, 4), max(level.size[1] // 2, 4)), Image.LANCZOS)


def srgb_to_linear(c):
    c = c / 255.0
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def linear_to_srgb(c):
    c = np.clip(c, 0, 1)
    return np.where(c <= 0.0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - 0.055) * 255


def tinted(image, tint):
    """The texture times a tint, both sRGB bytes, multiplied as light is (in linear)."""
    rgb = srgb_to_linear(np.asarray(image.convert("RGB"), np.float64)) * srgb_to_linear(np.array(tint, np.float64))
    return Image.fromarray(np.round(linear_to_srgb(rgb)).astype(np.uint8), "RGB")


def pow2_square(image, side):
    return image.resize((side, side), Image.LANCZOS)


def uv_sphere(radius, segments=12, rings=8):
    """A UV sphere's vertices and counter-clockwise (seen from outside) triangles."""
    vertices = []
    for r in range(rings + 1):
        phi = math.pi * r / rings
        for s in range(segments + 1):
            theta = 2 * math.pi * s / segments
            vertices.append((radius * math.sin(phi) * math.cos(theta), radius * math.cos(phi), radius * math.sin(phi) * math.sin(theta)))
    triangles = []
    for r in range(rings):
        for s in range(segments):
            a = r * (segments + 1) + s
            b = a + segments + 1
            triangles += [(a, a + 1, b), (a + 1, b + 1, b)]
    # drop the zero-area triangles at the poles
    vertices = np.array(vertices, np.float32)
    triangles = np.array(triangles, np.uint32)
    p = vertices[triangles]
    area = np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1)
    triangles = triangles[area > 1e-9]
    # winding: make the normal point outward
    p = vertices[triangles]
    n = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    flip = (n * p.mean(1)).sum(1) < 0
    triangles[flip] = triangles[flip][:, ::-1]
    return {"position": vertices, "uv0": np.zeros((len(vertices), 2), np.float32), "indices": triangles}


class Scene:
    """Collects draws and writes the file (cook.py's layout, per-draw quantisation)."""

    def __init__(self, unseen_light):
        self.unseen_light = unseen_light
        self.textures, self.materials = [], []   # textures: (fmt, w, h, levels); materials: packed
        self.vertices, self.indices, self.draws = [], [], []
        self.vertex_count = self.index_count = 0

    def texture(self, image, fmt):
        self.textures.append((5 if fmt == "DXT5" else 1, image.size[0], image.size[1], levels(image, fmt)))
        return len(self.textures) - 1

    def material(self, texture_index=-1, colour=(255, 255, 255), masked=False, two_sided=False, cut=0.5):
        self.materials.append(struct.pack("<hHf4B", texture_index, (1 if masked else 0) | (2 if two_sided else 0), cut, *colour, 255))
        return len(self.materials) - 1

    def add(self, material, position, uv, triangles):
        position = np.asarray(position, np.float64)
        uv = np.asarray(uv, np.float64)
        triangles = np.asarray(triangles).reshape(-1, 3)
        used, local = np.unique(triangles, return_inverse=True)
        assert len(used) < 65536
        p = position[used]
        lo, hi = p.min(0), p.max(0)
        origin, scale = (lo + hi) / 2, np.maximum((hi - lo) / 2, 1e-6) / 32767
        u = uv[used]
        uv_origin, uv_scale = (u.min(0) + u.max(0)) / 2, np.maximum((u.max(0) - u.min(0)) / 2, 1e-6) / 32767
        v = np.zeros((len(used), 8), "<i2")
        v[:, 0:3] = np.clip(np.round((p - origin) / scale), -32767, 32767)
        v[:, 4:6] = np.clip(np.round((u - uv_origin) / uv_scale), -32767, 32767)
        self.vertices.append(v.tobytes())
        self.indices.append(local.astype("<u2").tobytes())
        self.draws.append(struct.pack("<HhIIII6f14f", material, -1, self.vertex_count, len(used), self.index_count, local.size,
                                      *lo, *hi, *origin, *scale, *uv_origin, *uv_scale, 0.5, 0.5, 0.5 / 32767, 0.5 / 32767))
        self.vertex_count += len(used)
        self.index_count += local.size

    def write(self, path):
        index_bytes = b"".join(self.indices)
        index_bytes += b"\0" * (-len(index_bytes) % 4)
        payload = {
            b"MATL": b"".join(self.materials),
            b"LMAP": struct.pack("<I", 0) + struct.pack("<f", self.unseen_light),
            b"VERT": b"".join(self.vertices), b"INDX": index_bytes, b"DRAW": b"".join(self.draws),
            b"COLL": struct.pack("<I", 0), b"SPWN": struct.pack("<6f", 0, 0, 0, 0, 1.0, 0.3),
        }
        layout, offset = {}, 12 + 12 * len(ORDER)
        for tag in ORDER[:-1]:
            size = 20 * len(self.textures) if tag == b"TEXR" else len(payload[tag])
            layout[tag] = (offset, size)
            offset += size + (-(offset + size) % 16)
        tdat, at, records, data = offset, offset, [], []
        for fmt, w, h, mips in self.textures:
            blob = b"".join(mips)
            records.append(struct.pack("<IHHHHII", fmt, w, h, len(mips), 0, at, len(blob)))
            data.append(blob + b"\0" * (-len(blob) % 16))
            at += len(data[-1])
        payload[b"TEXR"] = b"".join(records)
        layout[b"TDAT"] = (tdat, at - tdat)
        with open(path, "wb") as f:
            f.write(b"PKL1" + struct.pack("<II", 2, len(ORDER)))
            for tag in ORDER:
                f.write(tag + struct.pack("<II", *layout[tag]))
            for tag in ORDER[:-1]:
                f.seek(layout[tag][0]); f.write(payload[tag])
            f.seek(tdat); f.write(b"".join(data))
        size = os.path.getsize(path)
        print(f"{os.path.relpath(path, ROOT)}: {size / 1024:.0f} KB, {len(self.draws)} draws, {self.vertex_count} vertices, "
              f"{self.index_count // 3} triangles, {len(self.textures)} textures")
        return size


def welded(prims):
    size = max(float(np.ptp(np.concatenate([p["position"] for p in prims]), axis=0).max()), 1e-6)
    return [thin.weld(p, size) for p in prims]


def build_board():
    scene = Scene(BOARD_LIGHT)
    image = tinted(pow2_square(texture("T_Board01_C"), BOARD_TEXTURE_SIDE), BOARD_TINT)
    board = scene.material(scene.texture(image, "DXT1"))
    for p in welded(mesh("SM_Board01")):
        scene.add(board, p["position"], p["uv0"], p["indices"])
    # (The two glass tubes and their liquid are drawn by the title: DrawVials in title/src/game/battle.cpp.)
    return scene


def build_flat(prims, colour):
    scene = Scene(FLAT_LIGHT)
    material = scene.material(colour=colour)
    for p in prims:
        scene.add(material, p["position"], p["uv0"], p["indices"])
    return scene


def build_shelf():
    scene = Scene(SHELF_LIGHT)
    image = pow2_square(texture("T_ChainShelf01_C"), SHELF_TEXTURE_SIDE).convert("RGB")
    material = scene.material(scene.texture(image, "DXT1"))
    for p in welded(mesh("SM_ChainShelf01")):
        scene.add(material, p["position"], p["uv0"], p["indices"])
    return scene


def main():
    os.makedirs(OUT, exist_ok=True)
    total = 0
    liquid = welded(mesh("SM_BoardLiquid_Wave"))
    for name, scene in (
        ("props_board", build_board()),
        ("props_liquid_fam", build_flat(liquid, FAM_LIQUID)),
        ("props_liquid_player", build_flat(liquid, PLAYER_LIQUID)),
        ("props_eye", build_flat([uv_sphere(0.5)], EYE_COLOUR)),
        ("props_shelf", build_shelf()),
    ):
        total += scene.write(os.path.join(OUT, name + ".pkl"))
    print(f"total {total / 1024:.0f} KB")


if __name__ == "__main__":
    main()
