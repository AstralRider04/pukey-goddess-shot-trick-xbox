# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Thins meshes for the console through build/simplify (meshoptimizer, built in WSL; tools/simplify/simplify.cpp)."""
import os, struct, subprocess, tempfile
import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def wsl_path(path):
    path = os.path.abspath(path).replace("\\", "/")
    return "/mnt/" + path[0].lower() + path[2:]


def weld(p, scale):
    """Merges vertices with the same position and texture coordinate (meshes exported as separate triangles have
    nothing joined to collapse); their normals are averaged. scale: the positions' size, for the tolerance."""
    key = np.hstack([np.round(p["position"] / (scale * 1e-5)), np.round(p["uv0"] * 4096)]).astype(np.int64)
    _, first, inverse = np.unique(key, axis=0, return_index=True, return_inverse=True)
    inverse = inverse.reshape(-1)
    q = {k: (v[first] if isinstance(v, np.ndarray) and len(v) == len(p["position"]) else v) for k, v in p.items() if k != "indices"}
    normal = np.zeros((len(first), 3)); np.add.at(normal, inverse, p["normal"])
    q["normal"] = normal / np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-9)
    q["indices"] = inverse[p["indices"]].astype(np.uint32)
    return q


def thin(primitives, error, min_ratio=0.0):
    """primitives as glb.read gives them; error in their position units. Returns new primitives, vertices compacted."""
    size = max(float(np.ptp(np.concatenate([p["position"] for p in primitives]), axis=0).max()), 1e-6)
    primitives = [weld(p, size) for p in primitives]
    offsets = np.cumsum([0] + [len(p["position"]) for p in primitives])
    vertices = np.concatenate([np.hstack([p["position"], p["normal"], p["uv0"]]) for p in primitives]).astype("<f4")
    with tempfile.TemporaryDirectory(dir=os.path.join(ROOT, "build")) as work:
        source, target = os.path.join(work, "in.bin"), os.path.join(work, "out.bin")
        with open(source, "wb") as f:
            f.write(struct.pack("<II", len(vertices), len(primitives)))
            for i, p in enumerate(primitives):
                f.write(struct.pack("<II", offsets[i], p["indices"].size))
            f.write(vertices.tobytes())
            for i, p in enumerate(primitives):
                f.write((p["indices"].reshape(-1) + offsets[i]).astype("<u4").tobytes())
        run = subprocess.run(["wsl", "-d", "Ubuntu", "--", wsl_path(os.path.join(ROOT, "build", "simplify")), wsl_path(source),
                              wsl_path(target), str(error), str(min_ratio)], capture_output=True, text=True,
                             env=dict(os.environ, MSYS_NO_PATHCONV="1"))
        if run.returncode:
            raise RuntimeError(run.stderr)
        data = open(target, "rb").read()
    out, at = [], 0
    for i, p in enumerate(primitives):
        n = struct.unpack_from("<I", data, at)[0]; at += 4
        idx = np.frombuffer(data, "<u4", n, at).astype(np.int64) - offsets[i]; at += 4 * n
        used, local = np.unique(idx, return_inverse=True)
        q = {k: (v[used] if isinstance(v, np.ndarray) and len(v) == len(p["position"]) else v) for k, v in p.items() if k != "indices"}
        q["indices"] = local.reshape(-1, 3).astype(np.uint32)
        out.append(q)
    return out
