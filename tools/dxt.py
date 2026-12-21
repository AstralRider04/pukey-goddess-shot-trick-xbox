# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""DXT1 compression of better quality than Pillow's DDS writer (which takes each block's colour box corners as endpoints):
per 4x4 block, endpoints from the block's principal colour axis, then refined by least squares against the indices they
give, over a few trial ranges, keeping the least squared error. All blocks at once in numpy.

encode_dxt1(rgb) -> bytes (rows of blocks from the top, 8 bytes a block); encode_cut(rgba): with the 1-bit alpha;
decode_dxt1(data, width, height) for checking."""
import numpy as np

TRIALS = (1.0, 0.94, 0.88, 0.8)   # share of the projected range kept at each end, tried in turn


def _blocks(rgb):
    h, w, _ = rgb.shape
    if w % 4 or h % 4:
        rgb = np.pad(rgb, ((0, -h % 4), (0, -w % 4), (0, 0)), mode="edge")
        h, w, _ = rgb.shape
    return rgb.reshape(h // 4, 4, w // 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(-1, 16, 3).astype(np.float32)


def _to565(c):
    c = np.clip(np.round(c), 0, 255)
    r = np.clip(np.round(c[..., 0] * 31 / 255), 0, 31).astype(np.uint16)
    g = np.clip(np.round(c[..., 1] * 63 / 255), 0, 63).astype(np.uint16)
    b = np.clip(np.round(c[..., 2] * 31 / 255), 0, 31).astype(np.uint16)
    return (r << 11) | (g << 5) | b


def _from565(v):
    r = ((v >> 11) & 31).astype(np.float32); g = ((v >> 5) & 63).astype(np.float32); b = (v & 31).astype(np.float32)
    # the usual expansion (high bits repeated)
    return np.stack([np.floor(r * 255 / 31 + 0.5), np.floor(g * 255 / 63 + 0.5), np.floor(b * 255 / 31 + 0.5)], -1)


def _palette(c0, c1):
    """(n, 4, 3) palette of endpoint words c0 >= c1 (four-colour mode), as the GPU decodes it."""
    a, b = _from565(c0), _from565(c1)
    return np.stack([a, b, np.floor((2 * a + b) / 3), np.floor((a + 2 * b) / 3)], 1)


def _assign(pix, c0, c1):
    """Nearest palette entry per pixel for endpoint words (swapped so c0 > c1); returns indices (n, 16), error (n,)."""
    lo = c0 < c1
    c0, c1 = np.where(lo, c1, c0), np.where(lo, c0, c1)
    pal = _palette(c0, c1)
    d = ((pix[:, :, None, :] - pal[:, None, :, :]) ** 2).sum(-1)
    idx = d.argmin(-1)
    err = np.take_along_axis(d, idx[..., None], -1)[..., 0].sum(-1)
    flat = c0 == c1   # four-colour mode needs c0 > c1: a flat block is all index 0 (three-colour mode, same colour)
    idx = np.where(flat[:, None], 0, idx)
    return c0, c1, idx, err


def _refine(pix, idx):
    """Least-squares endpoints for fixed indices: weights (2/3, 1/3 ...) of c0 and c1 in each pixel's palette entry."""
    t = np.array([1.0, 0.0, 2 / 3, 1 / 3], np.float32)[idx]   # weight of c0
    u = 1 - t
    aa, bb, ab = (t * t).sum(1), (u * u).sum(1), (t * u).sum(1)
    det = aa * bb - ab * ab
    ok = np.abs(det) > 1e-6
    safe = np.where(ok, det, 1.0)
    ta = np.einsum("np,npc->nc", t, pix); tb = np.einsum("np,npc->nc", u, pix)
    e0 = (bb[:, None] * ta - ab[:, None] * tb) / safe[:, None]
    e1 = (aa[:, None] * tb - ab[:, None] * ta) / safe[:, None]
    return e0, e1, ok


def _flat_table(bits):
    """Per 8-bit value, the two endpoint levels whose (2 a + b) / 3 is nearest to it (close ones preferred)."""
    top = (1 << bits) - 1
    level = np.floor(np.arange(top + 1) * 255 / top + 0.5)
    a, b = np.meshgrid(np.arange(top + 1), np.arange(top + 1), indexing="ij")
    near = np.abs(a - b) <= 3
    a, b = a[near], b[near]
    blend = np.floor((2 * level[a] + level[b]) / 3)
    cost = np.abs(np.arange(256)[:, None] - blend[None]) + 0.01 * np.abs(a - b)[None]
    best = cost.argmin(1)
    return a[best].astype(np.uint16), b[best].astype(np.uint16)


FLAT5, FLAT6 = _flat_table(5), _flat_table(6)


def _flat(mean):
    """Endpoint words for a block of nearly one colour, met by the blend between them: both endpoints at the nearest
    5-6-5 colour would show smooth light as coloured rings."""
    v = np.clip(np.round(mean), 0, 255).astype(int)
    return [(FLAT5[k][v[:, 0]] << 11) | (FLAT6[k][v[:, 1]] << 5) | FLAT5[k][v[:, 2]] for k in (0, 1)]


def encode_dxt1(rgb):
    pix = _blocks(np.asarray(rgb, np.uint8)[..., :3])
    return b"".join(_encode(pix[i:i + 32768]) for i in range(0, len(pix), 32768))


def _encode(pix):
    n = len(pix)
    mean = pix.mean(1, keepdims=True)
    centred = pix - mean
    cov = np.einsum("npi,npj->nij", centred, centred)
    axis = (pix.max(1) - pix.min(1)).astype(np.float32) + 1e-3   # start from the box diagonal, power iterations
    for _ in range(6):
        axis = np.einsum("nij,nj->ni", cov, axis)
        axis /= np.linalg.norm(axis, axis=1, keepdims=True) + 1e-9
    t = np.einsum("npc,nc->np", centred, axis)
    lo, hi = t.min(1), t.max(1)
    best_err = np.full(n, np.inf, np.float32)
    best = [np.zeros(n, np.uint16), np.zeros(n, np.uint16), np.zeros((n, 16), np.int64)]
    c0, c1, idx, err = _assign(pix, *_flat(mean[:, 0]))
    best_err, best = err, [c0, c1, idx]
    for share in TRIALS:
        mid, half = (lo + hi) / 2, (hi - lo) / 2 * share
        e0 = mean[:, 0] + axis * (mid + half)[:, None]
        e1 = mean[:, 0] + axis * (mid - half)[:, None]
        for _ in range(3):
            c0, c1, idx, err = _assign(pix, _to565(e0), _to565(e1))
            better = err < best_err
            best_err = np.where(better, err, best_err)
            best[0] = np.where(better, c0, best[0]); best[1] = np.where(better, c1, best[1])
            best[2] = np.where(better[:, None], idx, best[2])
            # the endpoints the indices ask for; swapped endpoints swap the weights too, so refine from the assignment
            # as made (c0 the higher word)
            e0, e1, ok = _refine(pix, idx)
            e0 = np.where(ok[:, None], e0, mean[:, 0]); e1 = np.where(ok[:, None], e1, mean[:, 0])
    c0, c1, idx = best
    shifts = (np.arange(16) * 2).astype(np.uint32)
    bits = (idx.astype(np.uint32) << shifts).sum(1).astype(np.uint32)
    out = np.empty((n, 4), "<u2")
    out[:, 0] = c0; out[:, 1] = c1
    out[:, 2] = (bits & 0xFFFF).astype(np.uint16); out[:, 3] = (bits >> 16).astype(np.uint16)
    return out.tobytes()


def encode_cut(rgba):
    """DXT1 with its 1-bit alpha (an alpha of 128 or more is kept): whole blocks in four colours, the edge's in three and the empty one."""
    rgba = np.asarray(rgba, np.uint8)
    pix = _blocks(rgba[..., :3])
    kept = _blocks(np.repeat(rgba[..., 3:], 3, 2))[..., 0] >= 128
    out = np.empty((len(pix), 8), np.uint8)
    out[:] = np.frombuffer(b"\0\0\0\0\xff\xff\xff\xff", np.uint8)  # nothing kept
    count = kept.sum(1)
    for chosen, encode in ((count == 16, lambda at: _encode(pix[at])), ((count > 0) & (count < 16), lambda at: _encode_edge(pix[at], kept[at]))):
        at = np.flatnonzero(chosen)
        for i in range(0, len(at), 32768):
            part = at[i:i + 32768]
            out[part] = np.frombuffer(encode(part), np.uint8).reshape(-1, 8)
    return out.tobytes()


def _encode_edge(pix, kept):
    """Blocks with some texels empty: three colours (c0 <= c1: the ends and their middle), index 3 the empty texels."""
    n, w = len(pix), kept.astype(np.float32)
    total = w.sum(1)
    mean = (pix * w[..., None]).sum(1) / total[:, None]
    centred = (pix - mean[:, None]) * w[..., None]
    cov = np.einsum("npi,npj->nij", centred, centred)
    axis = np.abs(centred).max(1) + 1e-3
    for _ in range(6):
        axis = np.einsum("nij,nj->ni", cov, axis)
        axis /= np.linalg.norm(axis, axis=1, keepdims=True) + 1e-9
    t = np.einsum("npc,nc->np", centred, axis)
    lo, hi = t.min(1), t.max(1)
    best_err, best = np.full(n, np.inf, np.float32), [np.zeros(n, np.uint16), np.zeros(n, np.uint16), np.zeros((n, 16), np.int64)]
    for share in TRIALS:
        mid, half = (lo + hi) / 2, (hi - lo) / 2 * share
        e0, e1 = mean + axis * (mid + half)[:, None], mean + axis * (mid - half)[:, None]
        for _ in range(3):
            c0, c1 = _to565(e0), _to565(e1)
            c0, c1 = np.minimum(c0, c1), np.maximum(c0, c1)
            a, b = _from565(c0), _from565(c1)
            d = ((pix[:, :, None, :] - np.stack([a, b, np.floor((a + b) / 2)], 1)[:, None]) ** 2).sum(-1)
            idx = d.argmin(-1)
            err = (np.take_along_axis(d, idx[..., None], -1)[..., 0] * w).sum(-1)
            better = err < best_err
            best_err = np.where(better, err, best_err)
            best[0] = np.where(better, c0, best[0]); best[1] = np.where(better, c1, best[1])
            best[2] = np.where(better[:, None], idx, best[2])
            s = np.array([1.0, 0.0, 0.5], np.float32)[idx]
            u = 1 - s
            aa, bb, ab = (s * s * w).sum(1), (u * u * w).sum(1), (s * u * w).sum(1)
            det = aa * bb - ab * ab
            ok = np.abs(det) > 1e-6
            safe = np.where(ok, det, 1.0)[:, None]
            ta, tb = np.einsum("np,npc->nc", s * w, pix), np.einsum("np,npc->nc", u * w, pix)
            e0 = np.where(ok[:, None], (bb[:, None] * ta - ab[:, None] * tb) / safe, mean)
            e1 = np.where(ok[:, None], (aa[:, None] * tb - ab[:, None] * ta) / safe, mean)
    c0, c1, idx = best
    idx = np.where(kept, idx, 3)
    out = np.empty((n, 4), "<u2")
    bits = (idx.astype(np.uint32) << (np.arange(16) * 2).astype(np.uint32)).sum(1).astype(np.uint32)
    out[:, 0], out[:, 1], out[:, 2], out[:, 3] = c0, c1, bits & 0xFFFF, bits >> 16
    return out.tobytes()


def decode_dxt1(data, width, height):
    n = (width // 4) * (height // 4)
    words = np.frombuffer(data, "<u2")[:n * 4].reshape(n, 4)
    c0, c1 = words[:, 0], words[:, 1]
    bits = words[:, 2].astype(np.uint32) | (words[:, 3].astype(np.uint32) << 16)
    a, b = _from565(c0), _from565(c1)
    four = (c0 > c1)[:, None, None]
    pal = np.stack([a, b, np.where(four[:, 0], np.floor((2 * a + b) / 3), np.floor((a + b) / 2)),
                    np.where(four[:, 0], np.floor((a + 2 * b) / 3), 0 * a)], 1)
    idx = (bits[:, None] >> (np.arange(16, dtype=np.uint32) * 2)) & 3
    pix = np.take_along_axis(pal, idx[..., None].astype(np.int64), 1)
    return pix.reshape(height // 4, width // 4, 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(height, width, 3).astype(np.uint8)
