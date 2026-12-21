# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Builds a scene from a dump of the running game (tools/scene_dump.lua) and the meshes the exporter wrote
(tools/exporter): each visible static mesh component placed by its world transform, composed here from its chain of
relative transforms (UE 5.8's UE4SS reads properties, not the structs functions return). Writes one glTF binary
(textures shrunk for a quick look) and the lights, fog and exposure as JSON beside it.

UE is centimetres, Z up, left-handed, row vectors; the exported glTF is metres, Y up: glTF (x, y, z) = UE (X, Z, Y) / 100.

With --materials (tools/material_dump.lua), each section gets the material the component has in the running game (overrides and
textures the game swapped in), written to OUT_materials.json for the viewer, its textures shrunk into OUT_tex/: the
node names end in "|" and the material's key.

usage: scene.py DUMP.json EXPORT_DIR OUT.glb [--materials MATERIALS.json] [--texture-size 512]"""
import argparse, json, math, os
import numpy as np
import trimesh
from PIL import Image

UE_TO_GLTF = np.array([[0.01, 0, 0, 0], [0, 0, 0.01, 0], [0, 0.01, 0, 0], [0, 0, 0, 1]])
GLTF_TO_UE = np.linalg.inv(UE_TO_GLTF)


def rotation(pitch, yaw, roll):
    """UE's FRotationMatrix (row vectors: rows are the local X, Y, Z axes in the parent)."""
    p, y, r = (math.radians(v or 0.0) for v in (pitch, yaw, roll))
    sp, cp, sy, cy, sr, cr = math.sin(p), math.cos(p), math.sin(y), math.cos(y), math.sin(r), math.cos(r)
    return np.array([
        [cp * cy, cp * sy, sp],
        [sr * sp * cy - cr * sy, sr * sp * sy + cr * cy, -sr * cp],
        [-(cr * sp * cy + sr * sy), cy * sr - cr * sp * sy, cr * cp],
    ])


def local_matrix(node):
    """A relative transform as a column-vector 4x4: p_parent = R^T (S p) + T."""
    m = np.eye(4)
    scale = [1.0 if v is None else v for v in (node.get("scale") or [1, 1, 1])]
    m[:3, :3] = rotation(*(node.get("rotation") or [0, 0, 0])).T @ np.diag(scale)
    m[:3, 3] = [v or 0.0 for v in (node.get("location") or [0, 0, 0])]
    return m


def world_matrix(chain):
    """The chain runs from the component up to its root. bAbsolute* parts ignore the parents' (whole parts only)."""
    world = np.eye(4)
    for node in reversed(chain):
        local = local_matrix(node)
        absolute = node.get("absolute") or [False, False, False]
        if all(absolute):
            world = local
        else:
            world = world @ local
    return world


def material_key(full):
    """A material's short key: its name, with its owner's for the per-component copies the game makes at run time
    (each StaticMeshActor_N has its own "MID_..._1")."""
    path = full.split(" ", 1)[-1]
    if full.startswith("MaterialInstanceDynamic"):
        return ".".join(path.split(":")[-1].split(".")[-2:])
    return path.split(".")[-1]


def short(name):
    return name.split(":")[-1] if name else name


def mesh_file(export_dir, object_name):
    path = object_name.split(" ", 1)[1].split(".")[0]  # "StaticMesh /Game/A/SM_X.SM_X" -> /Game/A/SM_X
    if path.startswith("/Game/"):
        path = "PUKEY_GODDESS_SHOT_TRICK/Content/" + path[len("/Game/"):]
    elif path.startswith("/Engine/"):
        path = "Engine/Content/" + path[len("/Engine/"):]
    return os.path.join(export_dir, path.lstrip("/") + ".glb")


def shrink_textures(scene, size):
    seen = {}
    for geometry in scene.geometry.values():
        material = getattr(geometry.visual, "material", None)
        if material is None:
            continue
        for attribute in ("baseColorTexture", "emissiveTexture"):
            image = getattr(material, attribute, None)
            if isinstance(image, Image.Image) and max(image.size) > size:
                key = id(image)
                if key not in seen:
                    copy = image.copy()
                    copy.thumbnail((size, size))
                    seen[key] = copy
                setattr(material, attribute, seen[key])
        for attribute in ("normalTexture", "metallicRoughnessTexture", "occlusionTexture"):
            if hasattr(material, attribute):
                setattr(material, attribute, None)  # a quick look needs only colour


UNLIT = ("BaseM_UnLitMasked", "bottlelight", "BlackUnlit", "M_BoardEye", "M_BoardLiquid", "M_GodRay", "BaseM_ChromaKey", "M_FrozenMirror")
COLOUR_TEXTURES = ("Color Map", "Base Texture", "BaseColor", "Texture", "Base Color", "Diffuse")


def main_picture(export_dir, full):
    """The colour texture of a material whose game file names none of its textures: the exporter notes which one it is."""
    path = mesh_file(export_dir, "Material " + full.split(" ", 1)[-1])[:-len(".glb")] + ".json"
    if not os.path.exists(path):
        return None
    with open(path, encoding="utf-8") as f:
        texture = json.load(f)["Textures"]
    names = [name for name in texture if name == "PM_Diffuse" or name.lower().replace("_", "").endswith("basecolor")]
    if not names:
        return None
    picture = mesh_file("", "Texture2D " + texture[names[-1]]["ObjectPath"])[:-len(".glb")] + ".png"
    return {"file": picture} if os.path.exists(os.path.join(export_dir, picture)) else None


def write_materials(live, textures_index, used, args):
    """The viewer's materials: per key its kind (lit or unlit), colour texture (shrunk into OUT_tex/), tint, blend."""
    out_base = os.path.splitext(args.out)[0]
    tex_dir = out_base + "_tex"
    os.makedirs(tex_dir, exist_ok=True)
    table = {}
    for key, full in used.items():
        material = live["materials"].get(full)
        if material is None:
            continue
        base = material["chain"][-1].split(".")[-1]
        entry = {"base": base, "unlit": material.get("shading_model") == 0 or base.startswith(UNLIT),
                 "blend": material.get("blend_mode"), "two_sided": material.get("two_sided"),
                 "clip": material.get("opacity_mask_clip"), "tint": material["vectors"].get("Color Map Tint")}
        named = [material["textures"].get(name) for name in COLOUR_TEXTURES]
        for info in [textures_index.get(texture.split(" ", 1)[1]) for texture in named if texture] + [main_picture(args.export_dir, full)]:
            if info:
                source = os.path.join(args.export_dir, info["file"])
                target_name = os.path.basename(info["file"])
                target = os.path.join(tex_dir, target_name)
                if os.path.exists(source) and not os.path.exists(target):
                    image = Image.open(source)
                    image.thumbnail((args.texture_size * 2, args.texture_size * 2))
                    image.save(target)
                entry["map"] = os.path.basename(tex_dir) + "/" + target_name
                break
        colours = [v for k, v in material["vectors"].items() if "Color" in k and "Tint" not in k]
        entry["colour"] = colours[0] if colours and "map" not in entry else None
        table[key] = entry
    json.dump(table, open(out_base + "_materials.json", "w", encoding="utf-8"), indent=1)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("dump")
    parser.add_argument("export_dir")
    parser.add_argument("out")
    parser.add_argument("--texture-size", type=int, default=512)
    parser.add_argument("--materials")
    args = parser.parse_args()
    dump = json.load(open(args.dump, encoding="utf-8"))

    live = json.load(open(args.materials, encoding="utf-8")) if args.materials else None
    textures_index = json.load(open(os.path.join(args.export_dir, "textures.json"), encoding="utf-8")) \
        if live and os.path.exists(os.path.join(args.export_dir, "textures.json")) else {}
    used_materials = {}
    scene = trimesh.Scene()
    cache, placed, skipped, movie_planes = {}, 0, [], []
    for component in dump["meshes"]:
        if not component.get("mesh") or not component.get("visible") or component.get("hidden_in_game") or component.get("owner_hidden"):
            continue
        if component.get("render_in_main_pass") is False or component.get("visible_in_scene_capture_only") \
                or "ForCustomDepth" in (component.get("name") or ""):
            continue  # drawn only into the custom depth (the ink lines' masks) or for captures, never seen
        if any("MI_Fam_Movie" in m for m in component.get("materials", [])):
            # The plane her movies play on: kept as a place, not drawn (the movie is the main rebuild's).
            world = world_matrix(component["transform"])
            movie_planes.append({"name": short(component["name"]), "matrix_gltf": (UE_TO_GLTF @ world @ GLTF_TO_UE).tolist(),
                                 "mesh": component["mesh"]})
            continue
        path = mesh_file(args.export_dir, component["mesh"])
        if not os.path.exists(path):
            skipped.append(component["mesh"])
            continue
        if path not in cache:
            cache[path] = trimesh.load(path, force="scene")
        world = world_matrix(component["transform"])
        node_matrix = UE_TO_GLTF @ world @ GLTF_TO_UE
        mesh_scene = cache[path]
        slots = (live or {}).get("mesh_slots", {}).get(component["mesh"], [])
        slot_names = [s["material"].split(".")[-1] for s in slots]
        for node_name in mesh_scene.graph.nodes_geometry:
            transform, geometry_name = mesh_scene.graph[node_name]
            key = ""
            if live:
                default = getattr(getattr(mesh_scene.geometry[geometry_name].visual, "material", None), "name", None)
                index = slot_names.index(default) if default in slot_names else (0 if len(component.get("materials", [])) == 1 else -1)
                if 0 <= index < len(component.get("materials", [])) and component["materials"][index]:
                    full = component["materials"][index]
                    key = material_key(full)
                    used_materials[key] = full
            scene.add_geometry(mesh_scene.geometry[geometry_name], node_name=f"{short(component['name'])}/{node_name}|{key}",
                               geom_name=f"{os.path.basename(path)}:{geometry_name}", transform=node_matrix @ transform)
        placed += 1
    shrink_textures(scene, args.texture_size)
    scene.export(args.out)

    def place(light):
        world = world_matrix(light["transform"])
        forward_ue = world[:3, :3] @ np.array([1.0, 0.0, 0.0])  # a light shines along its local X
        forward_ue /= np.linalg.norm(forward_ue) or 1.0
        to_gltf = lambda v: [v[0] * 0.01, v[2] * 0.01, v[1] * 0.01]
        return to_gltf(world[:3, 3]), [forward_ue[0], forward_ue[2], forward_ue[1]]

    lights = []
    for light in dump["lights"]:
        if not light.get("visible") or light.get("owner_hidden"):
            continue
        position, direction = place(light)
        entry = {k: light.get(k) for k in ("class", "Intensity", "LightColor", "AttenuationRadius", "InnerConeAngle",
                 "OuterConeAngle", "SourceRadius", "CastShadows", "bUseInverseSquaredFalloff", "LightFalloffExponent",
                 "Temperature", "bUseTemperature", "SourceWidth", "SourceHeight")}
        units = light.get("IntensityUnits")
        entry["IntensityUnits"] = units if isinstance(units, (int, float)) else None
        entry.update(name=short(light["name"]), position=position, direction=direction)
        lights.append(entry)
    extra = {"lights": lights, "sky_lights": dump.get("sky_lights", []), "fogs": dump.get("fogs", []),
             "post_process_volumes": dump.get("post_process_volumes", []), "movie_planes": movie_planes}
    json.dump(extra, open(os.path.splitext(args.out)[0] + "_lights.json", "w", encoding="utf-8"), indent=1)
    if live:
        write_materials(live, textures_index, used_materials, args)
    print(f"{placed} components placed, {len(lights)} lights, {len(skipped)} meshes missing -> {args.out}")
    for name in sorted(set(skipped))[:10]:
        print("  missing:", name)


if __name__ == "__main__":
    main()
