# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Packs a cooked scene's lightmap pages tighter, without changing a single texel: the charts (the islands of the pages the
triangles read) are moved to fewer or smaller pages in whole 4 x 4 DXT1 blocks, turned or mirrored in 90 degree
steps where that fits better. A DXT1 block keeps its two colours and has only its 2-bit selectors moved around, so the moved
block decodes to exactly the old one turned the same way: nothing is encoded again and nothing is lost. Only the lightmap UVs
of the vertices change (by whole texels, so the same texel is read), and draws are split where one draw's charts land on more
than one page.

What a chart is: the texels a triangle's bilinear lookup can read (the texels whose centres lie within a texel of it), widened
by --margin texels (default 1: a pixel the 4x multisampling takes a little outside its triangle), cut to blocks; charts that
share a block stay together. It is made on the finished file, so triangles tools/nodraw.py dropped take no room.

usage: lmpack.py IN.pkl OUT.pkl [--margin 1] [--slack 0.0] [--max-page 2048]"""
import argparse, os, shutil, struct, subprocess, sys, tempfile
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import nodraw
from nodraw import Scene, DRAW_DTYPE
from thin import wsl_path

HERE = os.path.dirname(os.path.abspath(__file__))
SS = 4                     # sub-pixels a texel for the triangles' coverage
LIGHT_SCALE = 0.5 / 32767  # the vertex values' step (every draw: origin 0.5)
FILLER = 0x7BEF            # an empty block: this grey in both endpoints, all selectors 0


def packer_binary():
    """tools/lmpack.cpp built (in WSL, like the title) beside the sources, rebuilt when the source is newer."""
    exe = os.path.join(HERE, "lmpack.bin")
    source = os.path.join(HERE, "lmpack.cpp")
    if not os.path.exists(exe) or os.path.getmtime(exe) < os.path.getmtime(source):
        def wsl(path):
            path = os.path.abspath(path).replace("\\", "/")
            return "/mnt/" + path[0].lower() + path[2:]
        subprocess.run(["wsl.exe", "-d", "Ubuntu", "--", "g++", "-O2", "-o", wsl(exe), wsl(source)], check=True, env=dict(os.environ, MSYS_NO_PATHCONV="1"))
    return exe


class Page:
    """One lightmap texture of the scene: its blocks' endpoints and selectors, and its charts."""
    def __init__(self, data, w, h):
        self.w, self.h = w, h
        blocks = np.frombuffer(data, dtype=np.uint8).reshape(h // 4, w // 4, 8)
        self.ends = blocks[..., :4].copy()
        rows = blocks[..., 4:8]  # (bh, bw, 4 rows)
        sel = (rows[..., None] >> (2 * np.arange(4, dtype=np.uint8))) & 3   # (bh, bw, row, x)
        self.sel = sel.transpose(0, 2, 1, 3).reshape(h, w).astype(np.uint8)


def pack_blocks(ends, sel):
    h, w = sel.shape
    s = sel.reshape(h // 4, 4, w // 4, 4).astype(np.uint16)
    rows = (s[..., 0] | (s[..., 1] << 2) | (s[..., 2] << 4) | (s[..., 3] << 6)).astype(np.uint8)   # (bh, row, bw)
    out = np.zeros((h // 4, w // 4, 8), np.uint8)
    out[..., :4] = ends
    out[..., 4:8] = rows.transpose(0, 2, 1)
    return out.tobytes()


def orient(a, o, axes=(0, 1)):
    """a turned and mirrored as the packer says: the two axes swapped (o & 4), then x (o & 1) and y (o & 2) mirrored."""
    if o & 4:
        a = a.swapaxes(0, 1)
    if o & 1:
        a = a[:, ::-1]
    if o & 2:
        a = a[::-1]
    return a


def raster(draws, verts, inds, w, h):
    """Which texels the triangles of these draws can read: the cells (x - 0.5, y - 0.5 space) a triangle touches, each
    standing for its 2 x 2 texels. Returns the mask, and per draw its triangles' cell (the texel a label is read from)."""
    image = Image.new("L", (w * SS, h * SS), 0)
    draw = ImageDraw.Draw(image)
    cells, corners = [], []
    for d in draws:
        v = verts[d["first_vertex"]:d["first_vertex"] + d["vertex_count"]]
        st = d["light_origin"].astype("f8") + v[:, 6:8].astype("f8") * d["light_scale"].astype("f8")
        xy = st * (w, h)
        ix = inds[d["first_index"]:d["first_index"] + d["index_count"]].reshape(-1, 3)
        pts = (xy - 0.5) * SS
        for tri in ix:
            draw.polygon([tuple(pts[k]) for k in tri], fill=255)
        c = xy[ix].mean(1) - 0.5
        cells.append(np.clip(np.floor(c).astype(np.int64), 0, (w - 1, h - 1)))
        corners.append(np.clip(np.floor(xy[ix].reshape(-1, 2) - 0.5).astype(np.int64), 0, (w - 1, h - 1)))
    cover = np.asarray(image) > 0
    touched = cover.reshape(h, SS, w, SS).any(axis=(1, 3))
    for c in cells + corners:  # (the polygon fill can miss a tiny triangle's own cells)
        touched[c[:, 1], c[:, 0]] = True
    mask = touched.copy()                      # texel k reads cells k - 1 and k
    mask[1:] |= touched[:-1]; mask[:, 1:] |= touched[:, :-1]; mask[1:, 1:] |= touched[:-1, :-1]
    return mask, cells


def charts_of(mask, margin):
    """The page's charts: islands of the widened footprint, merged where two share a block. Returns the texel labels (0:
    none), per label its chart, and the charts' blocks (a block's chart, -1 none)."""
    h, w = mask.shape
    grown = ndimage.binary_dilation(mask, structure=np.ones((3, 3)), iterations=margin) if margin else mask
    labels, n = ndimage.label(grown, structure=np.ones((3, 3)))
    blocks = labels.reshape(h // 4, 4, w // 4, 4).transpose(0, 2, 1, 3).reshape(h // 4, w // 4, 16)
    flat = np.sort(blocks.reshape(-1, 16), axis=1)
    a, b = flat[:, :-1].ravel(), flat[:, 1:].ravel()
    edge = (a > 0) & (a != b)
    graph = coo_matrix((np.ones(edge.sum()), (a[edge], b[edge])), shape=(n + 1, n + 1))
    count, chart_of_label = connected_components(graph, directed=False)
    top = blocks.max(axis=2)
    block_chart = np.where(top > 0, chart_of_label[top], -1)
    return labels, chart_of_label, block_chart


def run_packer(pages, shapes):
    """pages: [(w, h)] in blocks; shapes: [(id, group, mask)]. Returns {id: (page, x, y, orientation)} or None if one did not fit."""
    with tempfile.TemporaryDirectory() as folder:
        path = os.path.join(folder, "in.bin")
        with open(path, "wb") as f:
            f.write(struct.pack("<I", len(pages)))
            for w, h in pages:
                f.write(struct.pack("<II", w, h))
            f.write(struct.pack("<I", len(shapes)))
            for i, group, m in shapes:
                f.write(struct.pack("<IIII", i, group, m.shape[1], m.shape[0]))
                f.write(m.astype(np.uint8).tobytes())
        done = subprocess.run(["wsl.exe", "-d", "Ubuntu", "--", "env", f"LMPACK_BIG={os.environ.get('LMPACK_BIG', '4096')}", packer_binary_wsl(), wsl_path(path)], capture_output=True, text=True,
                              env=dict(os.environ, MSYS_NO_PATHCONV="1"))
    placed = {}
    ok = True
    for line in done.stdout.split("\n"):
        parts = line.split()
        if len(parts) == 5:
            placed[int(parts[0])] = tuple(int(v) for v in parts[1:])
        elif len(parts) == 2:
            ok = False
    return placed if ok and len(placed) == len(shapes) else None


def packer_binary_wsl():
    return wsl_path(packer_binary())


def page_options(limit):
    """Page sizes in blocks (powers of two, 128 to limit / 4 a side) with their area in 128 x 128 block units."""
    sides = [s for s in (128, 256, 512, 1024) if s <= limit // 4]
    return [(w, h, w * h // (128 * 128)) for w in sides for h in sides]


def configuration(units, limit):
    """Page sizes making these units (128 x 128 blocks each): the biggest pages first."""
    biggest = limit // 4
    pages, rest = [], units
    full = biggest * biggest // (128 * 128)
    while rest >= full:
        pages.append((biggest, biggest)); rest -= full
    sizes = sorted(page_options(limit), key=lambda s: -s[2])
    for w, h, u in sizes:
        if w < h:
            continue
        while rest >= u and u < full:
            pages.append((w, h)); rest -= u
    if rest:
        pages.append((128, 128))
    return pages


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("scene"); parser.add_argument("out")
    parser.add_argument("--margin", type=int, default=1, help="texels kept round what the triangles read")
    parser.add_argument("--slack", type=float, default=0.0, help="spare room asked of the pages (a share of the blocks used)")
    parser.add_argument("--max-page", type=int, default=2048)
    parser.add_argument("--units", type=int, help="try only this much page area (128 x 128 blocks each)")
    args = parser.parse_args()
    pack(args.scene, args.out, margin=args.margin, slack=args.slack, limit=args.max_page, units=args.units)


def pack(scene_path, out_path, margin=1, slack=0.0, limit=2048, units=None):
    scene = Scene(scene_path)
    draws = scene.draws()
    verts = np.frombuffer(scene.bytes(b"VERT"), dtype="<i2").reshape(-1, 8)
    inds = np.frombuffer(scene.bytes(b"INDX"), dtype="<u2")
    textures = scene.textures()
    lmap = scene.bytes(b"LMAP")
    count = struct.unpack_from("<I", lmap)[0]
    page_texture = list(struct.unpack_from(f"<{count}h", lmap, 4))
    tail = lmap[4 + count * 2 + (2 if count % 2 else 0):]
    base = scene.sections[b"TDAT"][0]
    used_pages = sorted({int(p) for p in draws["page"] if p >= 0})
    old = {}
    for p in used_pages:
        fmt, w, h, levels, _, offset, size = textures[page_texture[p]]
        assert fmt == 1 and levels == 1 and w % 4 == 0 and h % 4 == 0
        old[p] = Page(scene.data[offset:offset + size], w, h)
    # Charts of every page, and each triangle's chart.
    charts = []          # (page, mask (blocks), bx, by, group)
    tri_chart = {}       # draw index -> per triangle chart id
    for p in used_pages:
        pg = old[p]
        of_page = [d for d in range(len(draws)) if draws["page"][d] == p]
        mask, cells = raster([draws[d] for d in of_page], verts, inds, pg.w, pg.h)
        labels, chart_of_label, block_chart = charts_of(mask, margin)
        slices = ndimage.find_objects(block_chart + 1)
        first, local = {}, {}
        for k, d in enumerate(of_page):
            lab = labels[cells[k][:, 1], cells[k][:, 0]]
            assert (lab > 0).all(), "a triangle's own cell is outside its footprint"
            tri_chart[d] = chart_of_label[lab]
            for c in np.unique(tri_chart[d]):
                first.setdefault(int(c), d)
        for c, sl in enumerate(slices):
            if sl is None:
                continue
            local[c] = len(charts)
            charts.append((p, block_chart[sl] == c, sl[1].start, sl[0].start, first.get(c, 0)))
        for d in of_page:
            tri_chart[d] = np.array([local[int(c)] for c in tri_chart[d]])
    blocks_used = sum(int(c[1].sum()) for c in charts)
    old_bytes = sum(old[p].w * old[p].h // 2 for p in used_pages)
    print(f"{len(charts)} charts, {blocks_used} blocks = {blocks_used * 16 / 2048 / 2048:.2f} pages of 2048 x 2048 "
          f"({len(used_pages)} pages, {old_bytes / 2**20:.1f} MB now)", flush=True)
    shapes = [(i, c[4], c[1]) for i, c in enumerate(charts)]
    need = blocks_used * (1 + slack)
    # Smallest area that packs: binary search over the area in units.
    full = (limit // 4) ** 2 // (128 * 128)
    lo = int(np.ceil(need / (128 * 128)))
    hi = old_bytes * 2 // (128 * 128 * 16) + 1          # (what the file has: area in units)
    best, tried = None, {}
    def attempt(u):
        if u in tried:
            return tried[u]
        pages = configuration(u, limit)
        result = run_packer(pages, shapes)
        print(f"  {u} units ({u / full:.3f} pages): {pages} -> {'fits' if result else 'no'}", flush=True)
        tried[u] = (pages, result)
        return tried[u]
    if units:
        best = attempt(units)
    else:
        while lo < hi:
            mid = (lo + hi) // 2
            if attempt(mid)[1]:
                hi = mid
            else:
                lo = mid + 1
        best = attempt(lo)
    pages, placed = best
    if not placed:
        print("does not pack any smaller: the file is kept as it is")
        keep_as_is(scene_path, out_path)
        return False
    new_bytes = sum(w * h * 16 // 2 for w, h in pages)
    print(f"pages {len(used_pages)} -> {len(pages)}: {old_bytes / 2**20:.2f} MB -> {new_bytes / 2**20:.2f} MB", flush=True)
    if new_bytes >= old_bytes:
        print("not smaller: the file is kept as it is")
        keep_as_is(scene_path, out_path)
        return False

    # The new pages' blocks.
    ends = [np.tile(np.array([FILLER & 255, FILLER >> 8] * 2, np.uint8), (h, w, 1)) for w, h in pages]
    sels = [np.zeros((h * 4, w * 4), np.uint8) for w, h in pages]
    for i, (p, mask, bx, by, _) in enumerate(charts):
        npage, x, y, o = placed[i]
        h, w = mask.shape
        src = old[p]
        e = src.ends[by:by + h, bx:bx + w]
        s = src.sel[by * 4:(by + h) * 4, bx * 4:(bx + w) * 4]
        m = orient(mask, o); e = orient(e, o); s = orient(s, o)
        mh, mw = m.shape
        target = ends[npage][y:y + mh, x:x + mw]
        target[m] = e[m]
        m4 = np.repeat(np.repeat(m, 4, 0), 4, 1)
        tsel = sels[npage][y * 4:(y + mh) * 4, x * 4:(x + mw) * 4]
        tsel[m4] = s[m4]
    page_blobs = [pack_blocks(ends[k], sels[k]) for k in range(len(pages))]

    # Vertices: every chart's texel positions through its move.
    new_verts, new_inds, new_draws = [], [], []
    vertex_count = index_count = 0
    for d, draw in enumerate(draws):
        v = verts[draw["first_vertex"]:draw["first_vertex"] + draw["vertex_count"]]
        ix = inds[draw["first_index"]:draw["first_index"] + draw["index_count"]].reshape(-1, 3).astype(np.int64)
        if draw["page"] < 0:
            groups = [(-1, np.arange(len(ix)))]
        else:
            cid = tri_chart[d]
            new_page = np.array([placed[int(c)][0] for c in cid])
            groups = [(int(g), np.nonzero(new_page == g)[0]) for g in np.unique(new_page)]
        for g, tris in groups:
            t = ix[tris]
            used, local = np.unique(t, return_inverse=True)
            nv = v[used].copy()
            if g >= 0:
                p = int(draw["page"])
                w, h = old[p].w, old[p].h
                st = draw["light_origin"].astype("f8") + v[used, 6:8].astype("f8") * draw["light_scale"].astype("f8")
                xy = st * (w, h)
                owner = np.full(len(v), -1, np.int64)
                owner[t.ravel()] = np.repeat(tri_chart[d][tris], 3)
                out = np.empty_like(xy)
                for c in np.unique(owner[used]):
                    sel = owner[used] == c
                    _, mask, bx, by, _ = charts[c]
                    npage, x, y, o = placed[int(c)]
                    h_c, w_c = mask.shape
                    rel = xy[sel] - (bx * 4, by * 4)
                    size = np.array([w_c * 4.0, h_c * 4.0])
                    if o & 4:
                        rel = rel[:, ::-1]; size = size[::-1]
                    if o & 1:
                        rel[:, 0] = size[0] - rel[:, 0]
                    if o & 2:
                        rel[:, 1] = size[1] - rel[:, 1]
                    nw, nh = pages[npage][0] * 4, pages[npage][1] * 4
                    out[sel] = (rel + (x * 4, y * 4)) / (nw, nh)
                nv[:, 6:8] = np.clip(np.round((out - 0.5) / LIGHT_SCALE), -32767, 32767).astype("<i2")
            world = draw["origin"] + nv[:, 0:3].astype(np.float64) * draw["scale"]
            nd = draw.copy()
            nd["page"] = g
            nd["first_vertex"], nd["vertex_count"], nd["first_index"], nd["index_count"] = vertex_count, len(used), index_count, local.size
            nd["box"] = np.concatenate([world.min(0), world.max(0)]).astype("f4")
            if g >= 0:
                nd["light_origin"] = (0.5, 0.5); nd["light_scale"] = (LIGHT_SCALE, LIGHT_SCALE)
            new_verts.append(nv); new_inds.append(local.astype("<u2")); new_draws.append(nd)
            vertex_count += len(used); index_count += local.size
    new_draws = np.array(new_draws, dtype=DRAW_DTYPE)
    print(f"draws {len(draws)} -> {len(new_draws)}", flush=True)

    # Textures: the pages go, the new ones come last.
    keep = [t for t in range(len(textures)) if t not in set(page_texture)]
    index = {t: n for n, t in enumerate(keep)}
    blobs = [[fmt, w, h, levels, scene.data[offset:offset + size]] for t, (fmt, w, h, levels, _, offset, size) in enumerate(textures) if t in index]
    first_new = len(blobs)
    for (w, h), blob in zip(pages, page_blobs):
        blobs.append([1, w * 4, h * 4, 1, blob])
    matl = bytearray(scene.bytes(b"MATL"))
    for m in range(len(matl) // 12):
        t = struct.unpack_from("<h", matl, 12 * m)[0]
        if t >= 0:
            struct.pack_into("<h", matl, 12 * m, index[t])
    page_ids = [first_new + k for k in range(len(pages))]
    new_lmap = struct.pack("<I", len(pages)) + b"".join(struct.pack("<h", t) for t in page_ids) + (b"\0\0" if len(pages) % 2 else b"") + tail
    index_bytes = b"".join(i.tobytes() for i in new_inds)
    index_bytes += b"\0" * (-len(index_bytes) % 4)
    payload = {b"MATL": bytes(matl), b"LMAP": new_lmap, b"VERT": np.concatenate(new_verts).tobytes(), b"INDX": index_bytes,
               b"DRAW": new_draws.tobytes(), b"COLL": scene.bytes(b"COLL"), b"SPWN": scene.bytes(b"SPWN")}
    nodraw.write_scene(out_path, payload, blobs)
    copy_names(scene_path, out_path)
    return True


def copy_names(scene_path, out_path):
    """The materials are the same: the names file tools/compare.py wants (nodraw.py's NAME_names.json) goes with the copy."""
    names = os.path.splitext(scene_path)[0] + "_names.json"
    if os.path.exists(names) and os.path.abspath(scene_path) != os.path.abspath(out_path):
        shutil.copyfile(names, os.path.splitext(out_path)[0] + "_names.json")


def keep_as_is(scene_path, out_path):
    if os.path.abspath(scene_path) != os.path.abspath(out_path):
        shutil.copyfile(scene_path, out_path)
        copy_names(scene_path, out_path)


if __name__ == "__main__":
    main()
