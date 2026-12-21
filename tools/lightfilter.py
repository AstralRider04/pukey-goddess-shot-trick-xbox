# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Turns a lightmap page's accumulated sums (tools/bake.py: the captures' colour and the colour texture's, each weighted)
into the light per texel, without the noise the captures put in:

1. A texel's ratio (what the captures showed / the colour texture there) is noisy where the texture has fine contrast (a
   picture's black lines: the ratio of two small, slightly misaligned numbers) and where the light is dark (the 8-bit
   captures have a few levels there, and one level is a large share). There the sums are blurred before they are divided
   (a ratio of blurred sums is the light a flat-lit patch has, whatever the texture does inside it); sharp contact shadows
   on plain surfaces and the bright, well-lit parts keep their own texels.
2. A texel seen by a lone capture ray (a gap between stools, a leaking colour from the stool beside it) is not trusted: in a
   chart that has well-seen texels, a texel with few seen neighbours is filled like an unseen one.
3. Unseen texels, and those just dropped, are filled from the seen ones of their own chart (never from the chart next to it
   on the page), smoothly: the average of the nearest seen texels, at the smallest scale that reaches some.
4. Gutters (the texels round a chart that bilinear filtering reaches) copy the chart's nearest texel."""
import numpy as np
from scipy import ndimage

SHARP = 0.5            # texels: the least blur of the sums (their noise at the capture's own grain)
SMOOTH = 3.0           # texels: the blur where the texture is contrasty or the light dark
MISS_FROM, MISS_TO = 0.02, 0.05   # display values: how far smoothed light may be from the captures before a texel keeps its own
DENSE_SIGMA = 6.0      # texels: the neighbourhood a texel's "seen neighbours" are counted in
DENSE_FROM, DENSE_TO = 0.30, 0.60   # share of seen texels round it: below, not trusted; above, trusted
SCALES = (3.0, 6.0, 12.0, 24.0, 48.0, 96.0, 192.0)
GUTTER = 5             # texels
LUMA = np.array([0.2126, 0.7152, 0.0722], "f4")


def chart_labels(prepared, page, size):
    """Per texel of the page, its chart (1 and up; 0 on none), from the triangles the cooker laid out there."""
    from PIL import Image, ImageDraw
    image = Image.new("L", (size, size), 0)
    draw = ImageDraw.Draw(image)
    for item in prepared["items"]:
        if item["page"] != page:
            continue
        mesh = prepared["meshes"][item["path"]][0]
        uv = mesh["uv1"].astype("f8") * size - 0.5
        for tri in mesh["indices"]:
            draw.polygon([tuple(uv[k]) for k in tri], fill=255)
    covered = np.asarray(image) > 0
    labels, count = ndimage.label(covered, structure=np.ones((3, 3)))
    return labels, count


def blur(values, sigma):
    return ndimage.gaussian_filter(values, sigma, mode="constant")


def filled(values, seeds, trust, sigma_list=SCALES):
    """values (h, w, 3) known where seeds: the field elsewhere, from the nearest seeds at the smallest scale that has some;
    texels with trust < 1 mix their own value with it."""
    s = seeds.astype("f4")
    out = np.broadcast_to(values[seeds].mean(0), values.shape).copy()  # nothing near: the chart's seen average
    reach = 1.5 * max(values.shape[:2])
    for sigma in [g for g in sigma_list if g <= reach or g == sigma_list[0]][::-1]:
        den = blur(s, sigma)
        est = np.stack([blur(np.where(seeds, values[..., c], 0).astype("f4"), sigma) for c in range(3)], -1) / np.maximum(den, 1e-9)[..., None]
        a = np.clip((den - 0.03) / 0.15, 0, 1)[..., None]
        out = a * est + (1 - a) * out
    return np.where(seeds[..., None], trust[..., None] * values + (1 - trust[..., None]) * out, out)


def finish(seen, base, labels, count, verbose=print):
    """The light per texel (ratio, 1 = the texture's own colour in the captures; shape (h, w, 3)) of a page."""
    weight = seen[..., 3]
    covered = weight > 1e-6
    w = np.maximum(weight, 1e-9)[..., None]
    seen_rgb, base_rgb = seen[..., :3] / w, base[..., :3] / w
    lum = lambda c: c @ LUMA

    # 1. The ratio of sums, blurred where the texture has contrast or the light is dark.
    def divide(sig):
        if sig > 0:
            num = np.stack([blur(seen[..., c], sig) for c in range(3)], -1)
            den = np.stack([blur(base[..., c], sig) for c in range(3)], -1)
            wb = blur(weight, sig)[..., None]
            num, den = num / np.maximum(wb, 1e-9), den / np.maximum(wb, 1e-9)
        else:
            num, den = seen_rgb, base_rgb
        r = num / np.maximum(den, 0.04)
        dark = den.max(axis=2) < 0.04
        r[dark] = (lum(num[dark]) / np.maximum(lum(den[dark]), 0.04))[:, None]
        return np.clip(r, 0, 2)
    sharp, smooth = divide(SHARP), divide(SMOOTH)
    bl = lum(base_rgb)
    cov = covered.astype("f4")
    window = lambda a: ndimage.uniform_filter(a, 5, mode="constant") / np.maximum(ndimage.uniform_filter(cov, 5, mode="constant"), 1e-6)
    mean = window(bl * cov)
    contrast = np.sqrt(np.maximum(window(bl * bl * cov) - mean * mean, 0)) / (mean + 0.1)
    k_texture = np.clip((contrast - 0.08) / 0.3, 0, 1)
    shown = lum(seen_rgb)  # the light as the captures showed it, display values
    k_dark = np.clip((0.16 - shown) / 0.12, 0, 1)
    # Smoothing must not change the picture: where the smoothed light misses what the captures showed (a black groove in a
    # white door, a frame's dark side), the texel keeps its own.
    missed = np.abs(np.minimum(base_rgb * smooth, 1) - seen_rgb).max(axis=2)
    k_fits = np.clip((MISS_TO - missed) / (MISS_TO - MISS_FROM), 0, 1)
    k = (np.maximum(k_texture, k_dark) * k_fits)[..., None]
    ratio = (1 - k) * sharp + k * smooth

    # 2. Seen texels with few seen neighbours are dropped where their chart has better ones.
    density = blur(cov, DENSE_SIGMA)
    trust = np.clip((density - DENSE_FROM) / (DENSE_TO - DENSE_FROM), 0, 1)
    result = np.zeros_like(ratio)
    page_light = np.median(ratio[covered], axis=0) if covered.any() else np.ones(3, "f4")
    result[:] = page_light
    objects = ndimage.find_objects(labels)
    dropped = 0
    for label, box in enumerate(objects, 1):
        if box is None:
            continue
        mine = labels[box] == label
        c = covered[box] & mine
        if not c.any():
            continue
        t = trust[box]
        good = c & (t > 0.0)
        if good.sum() >= 20 and good.sum() >= 0.02 * c.sum():
            seeds_box = good
            own = np.where(c, t, 0.0)
        else:
            seeds_box = c
            own = np.where(c, 1.0, 0.0)
        dropped += int((c & ~seeds_box).sum())
        field = filled(ratio[box], seeds_box, own)
        result[box] = np.where(mine[..., None], field, result[box])
    verbose(f"{count} charts, {dropped} seen texels dropped as lone")
    # 4. Gutters: the nearest chart texel's value.
    inside = labels > 0
    distance, (iy, ix) = ndimage.distance_transform_edt(~inside, return_indices=True)
    near = (distance <= GUTTER) & ~inside
    result[near] = result[iy[near], ix[near]]
    return result, covered
