# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""The game's colour textures as the bake and the cooker both use them.

The baked light multiplies the colour texture, so a black surface stays black whatever light falls on it, while the game adds
its shine on top (the floor's black tiles under a lamp). LIFT raises the insides of such a texture's black areas to a dark grey:
the bake divides by the same grey, so an unlit tile still comes out black and a lit one has something to multiply."""
import os
import numpy as np
from PIL import Image

# Texture: (the grey its black areas get, of 255; what counts as black; the least half width of an area, in texels).
LIFT = {"T_Floor01_C": (56, 40, 16)}


def open_texture(material_dir, name):
    image = Image.open(os.path.join(material_dir, name))
    lift = LIFT.get(os.path.splitext(os.path.basename(name))[0])
    if not lift:
        return image
    from scipy import ndimage
    grey, black, reach = lift
    pixels = np.asarray(image.convert("RGBA")).copy()
    pad = 4 * reach  # (the texture repeats)
    dark = np.pad(pixels[..., :3].max(2) < black, pad, mode="wrap")
    inside = ndimage.binary_opening(dark, structure=np.ones((3, 3), bool), iterations=reach)[pad:-pad, pad:-pad]
    pixels[..., :3] = np.where(inside[..., None], np.maximum(pixels[..., :3], grey), pixels[..., :3])
    return Image.fromarray(pixels, "RGBA")
