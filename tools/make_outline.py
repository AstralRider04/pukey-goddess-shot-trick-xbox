# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Makes title/src/graphics/outline_data.hpp, the colours of the outline round what can be used, from your own copy of the game:

    tools/.venv/Scripts/python.exe tools/make_outline.py [--materials assets/ui_json/outline]

The light is worked out as the PC's shader does (MI_OverlayOutline_Focus_Glow and _Hint_SoulGlow_M2, read from the compiled shader;
docs/look.md). It looks for the nearest jump in depth 1, 2 and 3 edge widths and 0.45, 0.7 and 1 glow widths away. Inside the prop
that distance gives the line and the band, outside it the halo. The light then goes through the exposure of the light levels that the
running game loads (LV_Sandbox_MainGame_Light_*_Backup: EV 5 with bias 1) and Unreal's film curve with its default settings, the
volume having only the shoulder switched on, at its default.
"""

import argparse
import json
import os

import numpy as np

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXPOSURE = 2.0 ** 1 / 2.0 ** 5
POOL = 0.8  # PoolBase 0.75, and a little for the noise's bright patches
RIM_MEAN = 0.1  # the mean of (1 - cos)^3 over a round thing: the PC's tint is stronger where the surface turns away
PULSES = [0.0, 0.25, 0.5, 0.75, 1.0, 1.3, 1.7, 2.1]
LINES = 1080 / 480  # the PC's widths are pixels of its 1080 lines

a = np.array
SRGB_XYZ = a([[.4123907993, .3575843394, .1804807884], [.2126390059, .7151686788, .0721923154], [.0193308187, .1191947798, .9505321522]])
D65_D60 = a([[1.01303, .00610531, -.014971], [.00769823, .998165, -.00503203], [-.00284131, .00468516, .924507]])
XYZ_AP1 = a([[1.6410233797, -.3248032942, -.2364246952], [-.6636628587, 1.6153315917, .0167563477], [.0117218943, -.0082844420, .9883948585]])
XYZ_AP0 = a([[1.0498110175, 0, -.0000974845], [-.4959030231, 1.3733130458, .0982400361], [0, 0, .9912520182]])
SRGB_AP1 = XYZ_AP1 @ D65_D60 @ SRGB_XYZ
AP1_AP0 = XYZ_AP0 @ np.linalg.inv(XYZ_AP1)
BLUE = np.linalg.inv(AP1_AP0) @ a([[.9404372683, -.0183068787, .0778696104], [.0083786969, .8286599939, .1629613092], [.0005471261, -.0008833746, 1.0003362486]]) @ AP1_AP0
LUMA = a([.2722287168, .6740817658, .0536895174])


def film(c, slope=.88, toe=.55, shoulder=.26, black=0.0, white=.04):
    """FilmToneMap (TonemapCommon.ush)."""
    c = AP1_AP0 @ c
    high, low = c.max(), c.min()
    saturation = (max(high, 1e-10) - max(low, 1e-10)) / max(high, 1e-2)
    chroma = np.sqrt(max(c[2] * (c[2] - c[1]) + c[1] * (c[1] - c[0]) + c[0] * (c[0] - c[2]), 0))
    yc = (c.sum() + 1.75 * chroma) / 3
    x = (saturation - .4) / .2
    t = max(1 - abs(x / 2), 0)
    glow = .05 * (1 + np.sign(x) * (1 - t * t)) / 2
    c = c * (1 + (glow if yc <= .16 / 3 else 0 if yc >= .16 else glow * (.08 / yc - .5)))
    hue = np.degrees(np.arctan2(np.sqrt(3) * (c[1] - c[2]), 2 * c[0] - c[1] - c[2]))
    t = np.clip(1 - abs(2 * hue / 135), 0, 1)
    c[0] += (t * t * (3 - 2 * t)) ** 2 * saturation * (.03 - c[0]) * .18
    c = np.maximum(0, np.linalg.inv(AP1_AP0) @ c)
    c = LUMA @ c + (c - LUMA @ c) * .96
    toe_scale, shoulder_scale = 1 + black - toe, 1 + white - shoulder
    b = (.18 + black) / toe_scale - 1
    toe_match = np.log10(.18) - .5 * np.log((1 + b) / (1 - b)) * (toe_scale / slope)
    straight_match = (1 - toe) / slope - toe_match
    shoulder_match = shoulder / slope - straight_match
    log = np.log10(np.maximum(c, 1e-10))
    straight = slope * (log + straight_match)
    toe_colour = -black + 2 * toe_scale / (1 + np.exp(-2 * slope / toe_scale * (log - toe_match)))
    shoulder_colour = 1 + white - 2 * shoulder_scale / (1 + np.exp(2 * slope / shoulder_scale * (log - shoulder_match)))
    toe_colour = np.where(log < toe_match, toe_colour, straight)
    shoulder_colour = np.where(log > shoulder_match, shoulder_colour, straight)
    t = np.clip((log - toe_match) / (shoulder_match - toe_match), 0, 1)
    t = 1 - t if shoulder_match < toe_match else t
    c = toe_colour + (shoulder_colour - toe_colour) * (3 - 2 * t) * t * t
    return np.maximum(0, LUMA @ c + (c - LUMA @ c) * .93)


def screen(light, blue=.6):
    """A light of the scene as the screen shows it, 0 to 1 (PostProcessCombineLUTs.usf with nothing graded)."""
    c = SRGB_AP1 @ (a(light, float) * EXPOSURE)
    c = film(c + (BLUE @ c - c) * blue)
    c = np.clip(np.linalg.inv(SRGB_AP1) @ (c + (np.linalg.inv(BLUE) @ c - c) * blue), 0, 1)
    return np.where(c <= .0031308, 12.92 * c, 1.055 * np.maximum(c, 1e-9) ** (1 / 2.4) - .055)


def parameters(folder, name):
    """A material instance's parameters, its parents' first."""
    out = {}
    for item in json.load(open(os.path.join(folder, name + ".json"), encoding="utf8")):
        p = item.get("Properties") or {}
        if "Parent" in p and os.path.exists(os.path.join(folder, p["Parent"]["ObjectName"].split("'")[1] + ".json")):
            out = parameters(folder, p["Parent"]["ObjectName"].split("'")[1])
        for kind in ("ScalarParameterValues", "VectorParameterValues"):
            for v in p.get(kind) or []:
                value = v["ParameterValue"]
                out[v["ParameterInfo"]["Name"]] = a([value[c] for c in "RGB"]) if isinstance(value, dict) else value
    return out


def light(p, pulse):
    """The tint, then the colours inside and outside at the six distances."""
    colour = p["Color"] * p["Intensity"]
    core = colour + (colour.max() - colour) * p["CoreWhite"]
    tint = colour * (p["RimBase"] + p["RimOpacity"] * RIM_MEAN)
    width, glow = p["EdgeWidthPx"], p["GlowPx"]
    distances = [width, 2 * width, 3 * width, .45 * glow, .7 * glow, glow]
    inside, outside = [], []
    for d in distances:
        edge = p["EdgeW1"] if d < 1.5 * width else p["EdgeW2"] if d < 2.5 * width else p["EdgeW3"] if d < 3.5 * width else 0
        band = p["BandOpacity"] * 2 ** (-(d - width) / p["BandFalloffPx"])
        inside.append(screen(pulse * (tint + POOL * (core * p["LineBright"] * edge + colour * p["BandBright"] * band))))
        falloff = max(p["HaloFalloffPx"] * max(pulse, .01) ** .5, .1)
        outside.append(screen(pulse * colour * p["HaloBright"] * p["HaloOpacity"] * 2 ** (-(d - width) / falloff)))
    return distances, screen(pulse * tint), inside, outside


# The six distances drawn as three rings inside and three outside: (the steps whose mean colour it has), out to the last of them.
INSIDE, OUTSIDE = [(0, 1), (2,), (3, 4)], [(0, 1), (2, 3), (4,)]
KINDS = [("FOCUS", "MI_OverlayOutline_Focus_Glow"), ("FOCUS_GRAY", "MI_OverlayOutline_Focus_Glow_Gray"), ("FOCUS_MIRROR", "MI_OverlayOutline_Focus_Glow_Mirror"),
         ("HINT", "MI_OverlayOutline_Hint_SoulGlow_M2"), ("HINT_GRAY", "MI_OverlayOutline_Hint_SoulGlow_M2_Gray"), ("HINT_MIRROR", "MI_OverlayOutline_Hint_SoulGlow_M2_Mirror")]


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--materials", default=os.path.join(ROOT, "assets", "ui_json", "outline"))
    parser.add_argument("--out", default=os.path.join(ROOT, "title", "src", "graphics", "outline_data.hpp"))
    args = parser.parse_args()
    rgb = lambda c: "{" + ", ".join(str(int(round(255 * x))) for x in c) + "}"
    text = ("// SPDX-License-Identifier: MIT\n// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors\n\n// Made by tools/make_outline.py from the PC's outline materials, exposure and film curve: the outline's colours on the screen over\n"
            "// black, for each material and strength of its pulse. The rings' widths are in pixels of our 480 lines.\n#pragma once\n\n#include <cstdint>\n\n"
            "enum OutlineKind { " + ", ".join("OUTLINE_" + k for k, _ in KINDS) + ", OUTLINE_KINDS };\n"
            f"constexpr int OUTLINE_PULSES = {len(PULSES)}, OUTLINE_RINGS = 3;\n"
            f"constexpr float OUTLINE_PULSE[OUTLINE_PULSES] = {{{', '.join(f'{p}f' for p in PULSES)}}};\n"
            "struct OutlineRow {\n    uint8_t tint[3], inside[OUTLINE_RINGS][3], outside[OUTLINE_RINGS][3];\n};\n"
            "struct OutlineLook {\n    float insidePixels[OUTLINE_RINGS], outsidePixels[OUTLINE_RINGS];\n    OutlineRow rows[OUTLINE_PULSES];\n};\n"
            "constexpr OutlineLook OUTLINES[OUTLINE_KINDS] = {\n")
    for kind, name in KINDS:
        p = parameters(args.materials, name)
        distances = light(p, 1)[0]
        widths = ["{" + ", ".join(f"{max(distances[s] for s in steps) / LINES:.2f}f" for steps in rings) + "}" for rings in (INSIDE, OUTSIDE)]
        text += f"    {{{widths[0]}, {widths[1]}, {{  // {kind}\n"
        for pulse in PULSES:
            _, tint, inside, outside = light(p, pulse)
            rings = ["{" + ", ".join(rgb(sum(at[s] for s in steps) / len(steps)) for steps in which) + "}" for at, which in ((inside, INSIDE), (outside, OUTSIDE))]
            text += f"        {{{rgb(tint)}, {rings[0]}, {rings[1]}}},\n"
        text += "    }},\n"
    with open(args.out, "w", newline="\n") as f:
        f.write(text + "};\n")
    print("make_outline:", args.out)


if __name__ == "__main__":
    main()
