# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""A small glTF binary reader for the exporter's meshes: per primitive its positions, normals, the first two UV sets,
triangle indices and material name, in the file's own space (metres, Y up), node transforms applied."""
import json, struct
import numpy as np

COMPONENTS = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def _accessor(gltf, binary, index):
    accessor = gltf["accessors"][index]
    view = gltf["bufferViews"][accessor["bufferView"]]
    dtype = np.dtype(COMPONENTS[accessor["componentType"]])
    width = WIDTH[accessor["type"]]
    offset = view.get("byteOffset", 0) + accessor.get("byteOffset", 0)
    stride = view.get("byteStride", dtype.itemsize * width)
    count = accessor["count"]
    raw = np.frombuffer(binary, dtype=np.uint8, count=stride * (count - 1) + dtype.itemsize * width, offset=offset)
    rows = np.lib.stride_tricks.as_strided(raw, shape=(count, dtype.itemsize * width), strides=(stride, 1))
    data = rows.copy().view(dtype).reshape(count, width)
    if accessor.get("normalized"):
        data = data.astype(np.float32) / np.iinfo(dtype).max
    return data


def _node_matrix(node):
    if "matrix" in node:
        return np.array(node["matrix"], dtype=np.float64).reshape(4, 4).T
    m = np.eye(4)
    if "scale" in node:
        m = np.diag(list(node["scale"]) + [1.0]) @ m
    if "rotation" in node:
        x, y, z, w = node["rotation"]
        r = np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                      [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                      [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])
        rm = np.eye(4); rm[:3, :3] = r
        m = rm @ m
    if "translation" in node:
        t = np.eye(4); t[:3, 3] = node["translation"]
        m = t @ m
    return m


def read(path):
    data = open(path, "rb").read()
    length = struct.unpack_from("<I", data, 12)[0]
    gltf = json.loads(data[20:20 + length])
    binary = data[20 + length + 8:]
    materials = [m.get("name", "") for m in gltf.get("materials", [])]
    primitives = []

    def walk(index, parent):
        node = gltf["nodes"][index]
        matrix = parent @ _node_matrix(node)
        if "mesh" in node:
            normal_matrix = np.linalg.inv(matrix[:3, :3]).T
            for p in gltf["meshes"][node["mesh"]]["primitives"]:
                a = p["attributes"]
                position = _accessor(gltf, binary, a["POSITION"]).astype(np.float64)
                position = position @ matrix[:3, :3].T + matrix[:3, 3]
                normal = _accessor(gltf, binary, a["NORMAL"]).astype(np.float64) @ normal_matrix.T if "NORMAL" in a else np.zeros_like(position)
                normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-9)
                uv0 = _accessor(gltf, binary, a["TEXCOORD_0"]) if "TEXCOORD_0" in a else np.zeros((len(position), 2), np.float32)
                uv1 = _accessor(gltf, binary, a["TEXCOORD_1"]) if "TEXCOORD_1" in a else uv0
                indices = _accessor(gltf, binary, p["indices"]).reshape(-1, 3) if "indices" in p else np.arange(len(position)).reshape(-1, 3)
                primitives.append({"position": position, "normal": normal, "uv0": uv0.astype(np.float32), "uv1": uv1.astype(np.float32),
                                   "indices": indices.astype(np.uint32), "material": materials[p["material"]] if "material" in p else ""})
        for child in node.get("children", []):
            walk(child, matrix)

    for root in gltf["scenes"][gltf.get("scene", 0)]["nodes"]:
        walk(root, np.eye(4))
    return primitives
