# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Checks a repacked scene (tools/lmpack.py) against the one it came from: every triangle's lightmap, looked up at the same
points of the triangle (bilinear, as the GPU does) from the old pages and the new, must give the same colours.

usage: lmcheck.py OLD.pkl NEW.pkl"""
import struct, sys, os
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from nodraw import Scene


def decode_dxt1(data, w, h):
    b = np.frombuffer(data, dtype=np.uint8).reshape(h // 4, w // 4, 8)
    c0 = b[..., 0].astype(np.uint16) | (b[..., 1].astype(np.uint16) << 8)
    c1 = b[..., 2].astype(np.uint16) | (b[..., 3].astype(np.uint16) << 8)
    def rgb(c):
        r = (c >> 11) & 31; g = (c >> 5) & 63; bl = c & 31
        return np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (bl << 3) | (bl >> 2)], -1).astype(np.int32)
    p0, p1 = rgb(c0), rgb(c1)
    four = (c0 > c1)[..., None]
    pal = np.stack([p0, p1, np.where(four, (2 * p0 + p1) // 3, (p0 + p1) // 2), np.where(four, (p0 + 2 * p1) // 3, 0)], -2)
    sel = b[..., 4:8].astype(np.uint32)
    sel = sel[..., 0] | (sel[..., 1] << 8) | (sel[..., 2] << 16) | (sel[..., 3] << 24)
    idx = (sel[..., None] >> (2 * np.arange(16, dtype=np.uint32))) & 3
    px = np.take_along_axis(pal, idx[..., None].astype(np.int64), axis=2)
    return px.reshape(h // 4, w // 4, 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(h, w, 3).astype(np.float64)


def load(path):
    scene = Scene(path)
    draws = scene.draws()
    verts = np.frombuffer(scene.bytes(b"VERT"), dtype="<i2").reshape(-1, 8)
    inds = np.frombuffer(scene.bytes(b"INDX"), dtype="<u2")
    textures = scene.textures()
    lmap = scene.bytes(b"LMAP")
    count = struct.unpack_from("<I", lmap)[0]
    pages = struct.unpack_from(f"<{count}h", lmap, 4)
    images = []
    for t in pages:
        fmt, w, h, levels, _, offset, size = textures[t]
        images.append(decode_dxt1(scene.data[offset:offset + size], w, h))
    tris = {}
    for draw in draws:
        v = verts[draw["first_vertex"]:draw["first_vertex"] + draw["vertex_count"]]
        ix = inds[draw["first_index"]:draw["first_index"] + draw["index_count"]].reshape(-1, 3)
        st = draw["light_origin"].astype("f8") + v[:, 6:8].astype("f8") * draw["light_scale"].astype("f8")
        for tri in ix:
            key = tuple(sorted(tuple(int(a) for a in v[k, [0, 1, 2, 4, 5]]) + (int(draw["material"]),) for k in tri))
            tris.setdefault(key, []).append((int(draw["page"]), [tuple(v[k, [0, 1, 2, 4, 5]]) for k in tri], st[tri]))
    return tris, images


def bilinear(image, xy):
    h, w = image.shape[:2]
    p = xy - 0.5
    x0 = np.floor(p).astype(int); f = p - x0
    def at(dx, dy):
        return image[np.clip(x0[:, 1] + dy, 0, h - 1), np.clip(x0[:, 0] + dx, 0, w - 1)]
    fx, fy = f[:, :1], f[:, 1:]
    return (at(0, 0) * (1 - fx) * (1 - fy) + at(1, 0) * fx * (1 - fy) + at(0, 1) * (1 - fx) * fy + at(1, 1) * fx * fy)


def main():
    old, old_images = load(sys.argv[1])
    new, new_images = load(sys.argv[2])
    rng = np.random.default_rng(1)
    bary = rng.dirichlet((1, 1, 1), 8)
    worst, total, count, missing, bad = 0.0, 0.0, 0, 0, 0
    for key, olds in old.items():
        if key not in new:
            missing += 1
            continue
        if olds[0][0] < 0:
            continue
        page, _, st = olds[0]
        npage, _, nst = new[key][0]
        # corner order may differ: match corners by their vertex values
        order = [[tuple(int(a) for a in c) for c in olds[0][1]].index(tuple(int(a) for a in c)) for c in new[key][0][1]]
        pts_old = bary @ st[order]
        pts_new = bary @ nst
        a = bilinear(old_images[page], pts_old * (old_images[page].shape[1], old_images[page].shape[0]))
        b = bilinear(new_images[npage], pts_new * (new_images[npage].shape[1], new_images[npage].shape[0]))
        d = np.abs(a - b)
        worst = max(worst, d.max()); total += d.mean(); count += 1
        bad += d.max() > 3
    print(f"{count} lit triangles compared, {missing} not found in the new file, mean difference {total / max(count, 1):.4f} of 255, "
          f"largest {worst:.1f}, {bad} triangles over 3")


if __name__ == "__main__":
    main()
