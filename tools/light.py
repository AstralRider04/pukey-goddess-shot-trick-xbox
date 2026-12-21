# SPDX-License-Identifier: MIT
# SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

"""Calculates the lightmaps of a scene the cooker laid out (tools/cook.py) from the game's own lights (tools/scene_dump.lua).

The game has no baked or bounced light: a surface shows the sum of the lights that reach it, so this is all there is to add up.
1. A shadow map for each light that casts shadows, from the exported meshes at full detail: 2048 x 2048 per side of a cube round a point
   light, and for a spotlight the game's own, one flat map of 1024 x 1024 over its whole cone. That is coarse enough to round the
   shadows and step the edges of long ones, which the game's pictures show too.
2. Per texel, sixteen points, and per light the engine's own formulas: inverse square falloff windowed by the radius, the cone, tube
   lights, and the highlight of a default lit material (GGX), the mean over the places the player can stand.
3. What a material makes of it. The plain ones take the light times their colour. The cartoon ones (M_SRS_BASE) know two tones, lit and
   in the shade. The stylized ones (M_Stylized_DefaultLit) also have a flat grey light, stronger the flatter the surface is seen: how
   much is measured from pictures of the game (GREY_LIGHT, GREY_GRAZING, SATURATION and LIGHT), as is the cartoon ones' threshold.
   Their "fake outline" makes narrow faces black that are seen flatter than its size.
4. The glow of what shines (the engine's bloom), as seen from the same places.
5. Exposure, white balance and film curve as the engine's.
A texel holds the picture's colour over the texture's, as tools/bake.py stores it: halved, then its square root. --pool also writes what
that leaves out on the floor under the lamp, where the texture is nearly black.

usage: light.py DUMP.json EXPORT_DIR MATERIALS.json OUT --prepared PREPARED.pkl --spots PREFIX,... [--pictures DIR] [--pool OUT.png] [--atlas 2048]"""
import argparse
import json
import math
import os
import pickle
import sys
import time

import moderngl
import numpy as np
from PIL import Image
from scipy import ndimage, spatial

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bake  # noqa: E402
import glb  # noqa: E402
from scene import GLTF_TO_UE, mesh_file, rotation, world_matrix  # noqa: E402
from textures import open_texture  # noqa: E402

SHADOW_SIDE = 2048  # texels a side of a light's cube
SPOT_SIDE = 1016  # of a spotlight's map: r.Shadow.MaxResolution at the game's "high" shadows, less its border
SPOT_SLACK, MOST_SLACK = 2.0, 20.0  # how far behind what is in the map a place is still lit, so that it does not shade itself: texels times the slope, at most cm
CARTOON_SHADOW = 0.5  # cartoon materials are in the shade where less than this share of a light reaches them
# Texels. The game keeps the shadows it drew before its pictures were loaded whole, so cut-out materials cast theirs from small ones:
# the gap under the shelf's bottles is closed on the PC until something makes the game draw that shadow again.
LOADED_FIRST = 64.0
SUN_SIDE, SUN_HALF_WIDTH = 8192, 1800.0  # the directional light's shadow map, and cm from its middle to its edge
SUN_MIDDLE, SUN_BACK = np.array([-400.0, -300.0, 0.0]), 4000.0
SHADOW_FAR = 5000.0
EYES = 64  # places to stand the highlight and the glow are averaged over
NEXT_PLACE, BETWEEN = 300.0, (0.25, 0.5, 0.75)  # between places nearer than this (cm) the player can stand too
NEARNESS = 100.0  # cm: places nearer than this to a surface do not count much more than others, or each would leave a dark round on the wall
SHIFTS = [((x + 0.5) / 4 - 0.5, (y + 0.5) / 4 - 0.5) for y in range(4) for x in range(4)]  # the points of a texel: with 4, a bright edge beside a black one shows as dashes

# The engine's units.
CM2_IN_M2 = 10000.0  # candelas are per square metre, the scene is in cm
UNITLESS_INVERSE_SQUARE = 16.0
CANDELAS = 1
LUMINANCE_AT_EV_0 = 1.2

# Measured on pictures of the game (the same in every room and for every material).
LIGHT = 1.077  # on everything that is not cartoon
GREY_LIGHT, GREY_GRAZING = 0.0345, 0.0805  # the flat light on the stylized materials, seen squarely, and what is added the flatter it is seen
SATURATION = 1.18
STYLIZED_POWER = 0.9  # of the colour, where the material has "Affect Shading" on
# The stylized materials' "fake outline": black where a surface is seen flatter than its size. Broad flat faces have none, only those
# of fewer cm2 than this (the sides of a groove, a picture frame's edges, anything round).
OUTLINE_FACE = 300.0
PRESET = "M_DefaultPreset"  # (has no switches: its maps are always on)
METAL_MAPS = ("Metallic Texture", "ORM")
NORMAL_MAPS = ("Normal Map", "Normal Texture", "Normal")
STYLIZED, CARTOON = "M_Stylized_DefaultLit", "M_SRS_BASE"
SHINING_SHOWN = 0.6  # of what a surface gives off, seen straight (its glow has all of it): the bar's windows are (255, 237, 255)
POOL_FLOOR, POOL_CENTRE, POOL_HALF = "MI_Floor01", (0.0, -0.8), 1.1  # metres on the floor (x, z): the stool, and past the soft edge (0.82 m) of the lamp's pool
POOL_SIDE, POOL_EDGE = 256, 0.15  # texels; metres it fades over
SHADOWLESS = ("WallCandle", "SM_Picture", "SPECIALART")  # what hangs on the walls: no picture of the game shows a shadow of it
DRAWN_BY_FORMULA = ("M_FrozenMirror", "M_FIREE")
CARTOON_LIT = (0.898, 0.708, 1.226)
CARTOON_SHADE = (0.898 * 0.359, 0.708 * 0.351, 1.226 * 0.416)
CARTOON_POWER = 1.414
CARTOON_THRESHOLD = 1.05

ROUGHNESS = 0.8
USUAL = 0.5  # the mean of the highlight over the places to stand is of this power of it: most places see none, and a plain mean is too bright for them
GLOSS = 0.46  # of the engine's usual highlight

# The engine's bloom: each blur's width in percent of the picture's (times BLOOM_SCALE) and its share.
BLOOM_SIZES = (0.3, 1.0, 2.0, 10.0, 30.0, 64.0)
BLOOM_SHARES = (0.3465, 0.138, 0.1176, 0.066, 0.066, 0.061)
BLOOM_SCALE = 4.0
BLOOM_SIGMAS_IN_RADIUS = 5.78
GLOW_SIZE = (480, 480)

COLD_ROOM_GROWN = 60.0  # cm round the volume with a white balance of its own, so that its walls are in it

VERTEX = """
#version 330
uniform mat4 world; uniform vec3 eye, fwd, right, up; uniform float tan_half, aspect, near, far; uniform bool flat_view;
in vec3 position, normal; in vec2 uv0; out vec3 P, N; out vec2 uv;
void main() {
    P = (world * vec4(position, 1.0)).xyz; N = mat3(world) * normal; uv = uv0;
    vec3 d = P - eye; float z = dot(d, fwd); vec2 at = vec2(dot(d, right), dot(d, up) * aspect) / tan_half;
    gl_Position = flat_view ? vec4(at, z / far * 2.0 - 1.0, 1.0) : vec4(at, (z * (far + near) - 2.0 * far * near) / (far - near), z);
}
"""
DEPTH_FRAGMENT = """
#version 330
uniform sampler2D colour_map; uniform bool masked, two_sided, flat_view; uniform float clip; uniform vec3 eye, fwd;
in vec3 P, N; in vec2 uv; out float o;
void main() {
    if (!two_sided && dot(N, flat_view ? -fwd : eye - P) < 0.0) discard;
    if (masked) {
        vec2 size = vec2(textureSize(colour_map, 0)), across = dFdx(uv) * size, down = dFdy(uv) * size;
        if (textureLod(colour_map, uv, max(log2(max(max(length(across), length(down)), 1.0)), log2(max(size.x, size.y) / LOADED_FIRST))).a < clip) discard;
    }
    o = flat_view ? dot(P - eye, fwd) : length(P - eye);
}
"""
GLOW_FRAGMENT = """
#version 330
uniform sampler2D colour_map; uniform bool masked, two_sided; uniform float clip; uniform vec3 eye, glow;
in vec3 P, N; in vec2 uv; layout(location = 0) out vec4 o; layout(location = 1) out float depth;
void main() {
    if (!two_sided && dot(N, eye - P) < 0.0) discard;
    if (masked && texture(colour_map, uv).a < clip) discard;
    o = vec4(glow, 1.0); depth = length(P - eye);
}
"""
TEXEL_VERTEX = """
#version 330
uniform mat4 world; uniform vec2 shift; in vec3 position, normal; in vec2 uv0, uv1; in float small; out vec3 P, N; out vec2 uv; out float narrow;
void main() { narrow = small; P = (world * vec4(position, 1.0)).xyz; N = mat3(world) * normal; uv = uv0; gl_Position = vec4(uv1 * 2.0 - 1.0 + shift, 0.0, 1.0); }
"""
TEXEL_FRAGMENT = """
#version 330
uniform sampler2D true_map, drawn_map, normal_map, metal_map; uniform vec3 true_colour, drawn_colour, tint, glow; uniform bool has_map; uniform float kind, bumps, grey, power, metal; uniform vec2 outline;
in vec3 P, N; in vec2 uv; in float narrow;
layout(location = 0) out vec4 place; layout(location = 1) out vec4 facing; layout(location = 2) out vec4 colour; layout(location = 3) out vec4 drawn; layout(location = 4) out vec4 lined;
vec3 linear(vec3 c) { return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(0.04045, c)); }
vec3 bumped(vec3 n) {  // the normal map, along the directions its picture runs in (its green points down the picture, as the engine's)
    vec3 px = dFdx(P), py = dFdy(P); vec2 tx = dFdx(uv), ty = dFdy(uv); float turn = tx.x * ty.y - ty.x * tx.y;
    if (bumps == 0.0 || abs(turn) < 1e-14) return n;
    vec3 along = (px * ty.y - py * tx.y) * sign(turn), down = (py * tx.x - px * ty.x) * sign(turn); vec2 m = (texture(normal_map, uv).rg * 2.0 - 1.0) * bumps;
    along = normalize(along - n * dot(along, n)); down = normalize(down - n * dot(down, n));
    return normalize(along * m.x + down * m.y + n * sqrt(max(1.0 - dot(m, m), 0.01)));
}
vec3 of_face(vec3 n) {  // (the game draws hard edges where the exported normals are smooth)
    vec3 f = cross(dFdx(P), dFdy(P)); float size = length(f);
    return size > 0.0 ? f / size * (dot(f, n) < 0.0 ? -1.0 : 1.0) : n;
}
void main() {
    place = vec4(P, kind); facing = vec4(bumped(of_face(normalize(N))), grey);
    colour = vec4(kind == 3.0 ? glow : pow((has_map ? linear(texture(true_map, uv).rgb) : true_colour) * tint, vec3(power)), metal > 0.0 ? metal * texture(metal_map, uv).b : 0.0);
    drawn = vec4(has_map ? texture(drawn_map, uv).rgb : drawn_colour, 1.0);
    lined = vec4(narrow > 0.5 ? outline : vec2(0.0), 0.0, 1.0);
}
"""
SCREEN_VERTEX = "#version 330\nin vec2 corner; out vec2 st; void main() { st = corner * 0.5 + 0.5; gl_Position = vec4(corner, 0.0, 1.0); }"
LIGHT_FRAGMENT = """
#version 330
uniform sampler2D places, facings, shadow_map; uniform int kind; uniform vec3 at, fwd, tube, right, up, sun_eye, colour; uniform vec3 eyes[EYES];
uniform float radius, cos_outer, tan_outer, cos_inner, tube_length, soft_radius, falloff; uniform bool inverse_square, casts;
in vec2 st; layout(location = 0) out vec4 plain; layout(location = 1) out vec4 shine;
const float REFLECTANCE = 0.04;

vec2 cube_side(vec3 d, out int side) {
    vec3 a = abs(d); vec2 q;
    if (a.x >= a.y && a.x >= a.z) { side = d.x > 0.0 ? 0 : 1; q = vec2(d.x > 0.0 ? d.y : -d.y, d.z) / a.x; }
    else if (a.y >= a.z) { side = d.y > 0.0 ? 2 : 3; q = vec2(d.y > 0.0 ? -d.x : d.x, d.z) / a.y; }
    else { side = d.z > 0.0 ? 4 : 5; q = vec2(d.y, d.z > 0.0 ? -d.x : d.x) / a.z; }
    return q * 0.5 + 0.5;
}float reached(vec3 P, vec3 N, float distance2) {
    vec3 d = P + N * (0.6 + 0.002 * sqrt(distance2)) - at; float z = length(d); int side; vec2 q = cube_side(d, side); float sum = 0.0;
    for (int i = -1; i < 2; i++) for (int j = -1; j < 2; j++) {
        vec2 k = clamp(q + vec2(i, j) * 0.75 / SIDE, vec2(0.5 / SIDE), vec2(1.0 - 0.5 / SIDE));
        sum += texture(shadow_map, (k + vec2(side % 3, side / 3)) / vec2(3.0, 2.0)).r > z - 0.8 - 0.002 * z ? 1.0 : 0.0;
    }
    return sum / 9.0;
}
float reached_by_spot(vec3 P, vec3 N) {
    vec3 d = P - at; float z = dot(d, fwd), texel = 2.0 * z * tan_outer / SPOT_SIDE;
    float across = length(cross(N, normalize(d))), slack = min(0.8 + 0.002 * length(d) + SPOT_SLACK * texel * across / max(-dot(N, normalize(d)), 0.01), MOST_SLACK);
    d += N * 0.6; z = dot(d, fwd); if (z <= 0.0) return 0.0;
    vec2 q = (vec2(dot(d, right), dot(d, up)) / (z * tan_outer) * 0.5 + 0.5) * SPOT_SIDE - 0.5, part = fract(q); ivec2 k = ivec2(floor(q)); float sum = 0.0, away = length(d);
    for (int i = -1; i < 3; i++) for (int j = -1; j < 3; j++) {  // (3 x 3, each between four texels)
        float w = (i == -1 ? 1.0 - part.x : i == 2 ? part.x : 1.0) * (j == -1 ? 1.0 - part.y : j == 2 ? part.y : 1.0);
        sum += w * (texelFetch(shadow_map, clamp(k + ivec2(i, j), ivec2(0), ivec2(int(SPOT_SIDE) - 1)), 0).r > away - slack ? 1.0 : 0.0);
    }
    return sum / 9.0;
}
float reached_by_sun(vec3 P, vec3 N) {
    vec3 d = P + N * 2.0 - sun_eye; vec2 q = vec2(dot(d, right), dot(d, up)) / SUN_HALF_WIDTH * 0.5 + 0.5; float sum = 0.0;
    for (int i = -1; i < 2; i++) for (int j = -1; j < 2; j++) sum += texture(shadow_map, q + vec2(i, j) / SUN_SIDE).r > dot(d, fwd) - 3.0 ? 1.0 : 0.0;
    return sum / 9.0;
}
// The highlight (the engine's SpecularGGX) with a tube light's nearest point to the reflection, averaged over the places to stand.
float highlight(vec3 N, vec3 P, vec3 a, vec3 b, bool is_tube, float NoL) {
    float sum = 0.0, weight = 0.0;
    for (int i = 0; i < EYES; i++) {
        vec3 v = eyes[i] - P; float w = 1.0 / dot(v, v); v = normalize(v); float NoV = dot(N, v);
        if (NoV <= 0.02) continue;
        vec3 l = a; float a2 = ROUGHNESS_4, energy = 1.0;
        if (is_tube) {
            vec3 r = reflect(-v, N), d = b - a; float rd = dot(r, d);
            l = a + d * clamp(dot(a, rd * r - d) / max(dot(d, d) - rd * rd, 1e-3), 0.0, 1.0);
        }
        float distance2 = dot(l, l); l /= sqrt(distance2); vec3 h = normalize(v + l);
        float VoH = clamp(dot(v, h), 0.0, 1.0), NoH = clamp(dot(N, h), 0.0, 1.0);
        if (soft_radius > 0.0) { float s = clamp(soft_radius / sqrt(distance2), 0.0, 1.0); a2 = clamp(a2 + s * s / (VoH * 3.6 + 0.4), 0.0, 1.0); }
        if (is_tube) {
            float c = dot(a, b) / sqrt(dot(a, a) * dot(b, b)), t = sqrt((1.0001 - c) / (1.0 + c));
            energy = sqrt(a2 / (((0.25 * t) * (3.0 * sqrt(a2) + t)) / (VoH * 3.6 + 0.4) + a2));
        }
        float g = sqrt(a2), d = NoH * NoH * (a2 - 1.0) + 1.0, F = REFLECTANCE + (1.0 - REFLECTANCE) * pow(1.0 - VoH, 5.0);
        float V = 0.5 / (NoL * (NoV * (1.0 - g) + g) + NoV * (NoL * (1.0 - g) + g) + 1e-5);
        sum += w * pow(energy * a2 / (d * d) * V * F, USUAL); weight += w;
    }
    return weight > 0.0 ? pow(sum / weight, 1.0 / USUAL) : 0.0;
}
void main() {
    vec4 place = texture(places, st), facing = texture(facings, st); plain = shine = vec4(0.0);
    if (place.w == 0.0 || place.w >= 3.0) return;
    vec3 P = place.xyz, N = facing.xyz;
    if (kind == 0) {
        float e = max(dot(N, -fwd), 0.0);
        if (casts && e > 0.0) e *= reached_by_sun(P, N);
        plain = vec4(colour * e, 1.0); if (e > 0.0) shine = vec4(colour * e * highlight(N, P, -fwd, -fwd, false, e), 1.0);
        return;
    }
    vec3 to = at - P, a = to - 0.5 * tube_length * tube, b = to + 0.5 * tube_length * tube; float distance2 = dot(to, to), NoL, e;
    if (tube_length > 0.0) {
        float ia = 1.0 / length(a), ib = 1.0 / length(b), ab = ia * ib;
        e = ab / (dot(a, b) * ab * 0.5 + 0.5 + ab); NoL = 0.5 * (dot(N, a) * ia + dot(N, b) * ib);
    } else { e = 1.0 / (distance2 + 1.0); NoL = dot(N, to) / sqrt(distance2); }
    float far = distance2 / (radius * radius), window = clamp(1.0 - far * far, 0.0, 1.0);
    e = inverse_square ? e * window * window : pow(1.0 - clamp(far, 0.0, 1.0), falloff);
    if (kind == 2) { float c = clamp((dot(-normalize(to), fwd) - cos_outer) / (cos_inner - cos_outer), 0.0, 1.0); e *= c * c; }
    NoL = clamp(NoL, 0.0, 1.0); e *= NoL;
    if (e <= 0.0) return;
    if (casts) {
        float share = kind == 2 ? reached_by_spot(P, N) : reached(P, N, distance2);
        e *= place.w == 2.0 ? smoothstep(CARTOON_SHADOW - 0.1, CARTOON_SHADOW + 0.1, share) : share;
    }
    plain = vec4(colour * e, 1.0); if (e > 0.0) shine = vec4(colour * e * highlight(N, P, tube_length > 0.0 ? a : to, b, tube_length > 0.0, NoL), 1.0);
}
"""
GLOW_TEXEL_FRAGMENT = """
#version 330
uniform sampler2D places, facings, glow_map, depth_map; uniform vec3 eye, fwd, right, up; uniform float tan_half;
in vec2 st; out vec4 o;
void main() {
    vec4 place = texture(places, st); o = vec4(0.0);
    if (place.w == 0.0) return;
    vec3 d = place.xyz - eye; float z = dot(d, fwd), away = length(d);
    if (z < 5.0) return;
    vec2 q = vec2(dot(d, right), dot(d, up)) / (tan_half * z);
    if (abs(q.x) > 0.99 || abs(q.y) > 0.99 || dot(texture(facings, st).xyz, -d) < 0.05 * away) return;
    q = q * 0.5 + 0.5;
    if (texture(depth_map, q).r < away * 0.985 - 2.0) return;
    float w = 1.0 / (away * away); o = vec4(texture(glow_map, q).rgb * w, w);
}
"""
PICTURE_FRAGMENT = """
#version 330
uniform sampler2D places, facings, colours, drawns, outlines, plains, shines, glows; uniform float exposure, strength, grey, grey_grazing, gloss; uniform vec3 eyes[EYES];
uniform vec3 cartoon_lit, cartoon_shade; uniform float cartoon_power, cartoon_threshold; uniform mat4 to_cold; uniform vec3 cold_half; uniform mat3 cold; uniform bool has_cold;
in vec2 st; layout(location = 0) out vec4 o; layout(location = 1) out vec4 over;
const mat3 TO_AP1 = transpose(mat3(0.6130974024, 0.3395231462, 0.0473794514, 0.0701937225, 0.9163538791, 0.0134523985, 0.0206155929, 0.1095697729, 0.8698146342));
const mat3 BLUE = transpose(mat3(0.9404372683, -0.0183068787, 0.0778696104, 0.0083786969, 0.8286599939, 0.1629613092, 0.0005471261, -0.0008833746, 1.0003362486));
const mat3 WIDE_TO_XYZ = transpose(mat3(0.5441691, 0.2395926, 0.1666943, 0.2394656, 0.7021530, 0.0583814, -0.0023439, 0.0361834, 1.0552183));
const mat3 AP1_TO_XYZ = transpose(mat3(0.6624541811, 0.1340042065, 0.1561876870, 0.2722287168, 0.6740817658, 0.0536895174, -0.0055746495, 0.0040607335, 1.0103391003));
const vec3 AP1_LUMA = vec3(0.2722287168, 0.6740817658, 0.0536895174), LUMA = vec3(0.2126, 0.7152, 0.0722);
const float SLOPE = 0.88, TOE = 0.55, SHOULDER = 0.26, WHITE_CLIP = 0.04;
float log10(float x) { return log(x) / log(10.0); }
float film(float c) {
    float toe_scale = 1.0 - TOE, shoulder_scale = 1.0 + WHITE_CLIP - SHOULDER, x = log10(max(c, 1e-10));
    float toe_match = (1.0 - TOE - 0.18) / SLOPE + log10(0.18), straight_match = (1.0 - TOE) / SLOPE - toe_match, shoulder_match = SHOULDER / SLOPE - straight_match;
    float straight = SLOPE * (x + straight_match);
    float toe = x < toe_match ? 2.0 * toe_scale / (1.0 + exp(-2.0 * SLOPE / toe_scale * (x - toe_match))) : straight;
    float shoulder = x > shoulder_match ? 1.0 + WHITE_CLIP - 2.0 * shoulder_scale / (1.0 + exp(2.0 * SLOPE / shoulder_scale * (x - shoulder_match))) : straight;
    float t = clamp((x - toe_match) / (shoulder_match - toe_match), 0.0, 1.0); t = shoulder_match < toe_match ? 1.0 - t : t;
    return mix(toe, shoulder, (3.0 - 2.0 * t) * t * t);
}
vec3 graded(vec3 c) {
    c = TO_AP1 * c; float luma = max(dot(c, AP1_LUMA), 1e-9); vec3 chroma = c / luma - 1.0;
    c = mix(c, inverse(AP1_TO_XYZ) * WIDE_TO_XYZ * c, (1.0 - exp2(-4.0 * dot(chroma, chroma))) * (1.0 - exp2(-4.0 * luma * luma)));
    c = max(c, 0.0); c = max(mix(c, BLUE * c, 0.6), 0.0);
    c = mix(vec3(dot(c, AP1_LUMA)), c, 0.96); c = vec3(film(c.r), film(c.g), film(c.b)); c = max(mix(vec3(dot(c, AP1_LUMA)), c, 0.93), 0.0);
    return max(inverse(TO_AP1) * mix(c, inverse(BLUE) * c, 0.6), 0.0);
}
vec3 encoded(vec3 c) { return mix(c * 12.92, 1.055 * pow(max(c, 1e-9), vec3(1.0 / 2.4)) - 0.055, step(0.0031308, c)); }
void main() {
    vec4 place = texture(places, st); o = over = vec4(0.0);
    if (place.w == 0.0) return;
    float metal = texture(colours, st).a; vec3 colour = texture(colours, st).rgb * (1.0 - metal), drawn = texture(drawns, st).rgb, plain = texture(plains, st).rgb, light;
    float grazing = 0.0, weight = 0.0, black = 0.0; vec2 outline = texture(outlines, st).xy;  // its size, and how black it is
    for (int i = 0; i < EYES; i++) {  // how far from squarely the surface is seen
        vec3 v = eyes[i] - place.xyz; float w = 1.0 / (dot(v, v) + NEARNESS * NEARNESS), seen = dot(texture(facings, st).xyz, normalize(v));
        if (seen > 0.02) { grazing += w * (1.0 - seen); weight += w; black += w * step(seen, outline.x); }
    }
    float flat_grey = texture(facings, st).w * (grey + grey_grazing * (weight > 0.0 ? grazing / weight : 0.5));
    float shown = weight > 0.0 ? 1.0 - outline.y * black / weight : 1.0;
    vec4 glow = texture(glows, st); vec3 halo = glow.a > 0.0 ? glow.rgb / glow.a : vec3(0.0);
    if (place.w == 2.0) {  // cartoon
        light = pow(max(colour, 0.0), vec3(cartoon_power)) * mix(cartoon_shade, cartoon_lit, smoothstep(0.9, 1.1, dot(plain, vec3(1.0 / 3.0)) / cartoon_threshold));
        light = encoded(graded(halo) + light);
    } else if (place.w == 4.0) light = encoded(graded(halo) + pow(drawn, vec3(2.2)));  // the game takes the film curve out of these
    else {
        if (place.w == 3.0) { o = vec4(min(encoded(graded(colour * SHINING_SHOWN)) / max(drawn, 0.04), 2.0), 1.0); return; }  // shines by itself
        light = colour * (strength * plain * exposure / 3.14159265 + flat_grey) + gloss * mix(vec3(1.0), texture(colours, st).rgb / 0.04, metal) * texture(shines, st).rgb * exposure / 3.14159265;
        light = light * shown + halo;
        if (has_cold && all(lessThan(abs((to_cold * vec4(place.xyz, 1.0)).xyz), cold_half))) light = max(cold * light, 0.0);
        light = encoded(graded(max(mix(vec3(dot(light, LUMA)), light, SATURATION), 0.0)));
    }
    vec3 ratio = max(drawn.r, max(drawn.g, drawn.b)) < 0.04 ? vec3(dot(light, LUMA) / max(dot(drawn, LUMA), 0.04)) : light / max(drawn, 0.04);
    // Twice the texture is the most a lightmap holds. Past that the hue stays, by the channels the texture has something in.
    vec3 counted = ratio * step(0.5 * max(drawn.r, max(drawn.g, drawn.b)), drawn); float most = max(counted.r, max(counted.g, counted.b));
    o = vec4(min(ratio * min(1.0, 2.0 / max(most, 1e-6)), 2.0), 1.0);
    over = vec4(max(light - drawn * o.rgb, 0.0), 1.0);  // what the texture times the lightmap leaves out: black stays black
}
"""
POOL_VERTEX = """
#version 330
uniform mat4 world; uniform vec2 centre; uniform float reach; in vec3 position; in vec2 uv1; out vec2 uv;
void main() { vec3 P = (world * vec4(position, 1.0)).xyz; uv = uv1; gl_Position = vec4((P.xy - centre) / reach, 0.0, 1.0); }
"""
POOL_FRAGMENT = "#version 330\nuniform sampler2D overs; in vec2 uv; out vec4 o; void main() { vec4 over = texture(overs, uv); if (over.a == 0.0) discard; o = vec4(over.rgb / over.a, 1.0); }"
PLAIN, SHADED_IN_TWO, SHINING, AS_DRAWN, PICTURED = 1.0, 2.0, 3.0, 4.0, 5.0


def number(value, default=0.0):
    return default if value is None or isinstance(value, str) else float(value)


def to_linear(c):
    c = np.asarray(c, float)
    return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def white_balance(kelvin):
    """The engine's white balance: from the daylight white of the temperature to the screen's, in linear sRGB."""
    t = kelvin * 1.4388 / 1.438
    x = 0.244063 + 99.11 / t + 2.9678e6 / t ** 2 - 4.607e9 / t ** 3 if t <= 7000 else 0.23704 + 247.48 / t + 1.9018e6 / t ** 2 - 2.0064e9 / t ** 3
    y = -3 * x * x + 2.87 * x - 0.275
    bradford = np.array([[0.8951, 0.2664, -0.1614], [-0.7502, 1.7135, 0.0367], [0.0389, -0.0685, 1.0296]])
    to_xyz = np.array([[0.4123908, 0.3575843, 0.1804808], [0.2126390, 0.7151687, 0.0721923], [0.0193308, 0.1191948, 0.9505322]])
    cone = lambda x, y: bradford @ np.array([x / y, 1.0, (1 - x - y) / y])
    return np.linalg.inv(to_xyz) @ np.linalg.inv(bradford) @ np.diag(cone(0.31270, 0.32900) / cone(x, y)) @ bradford @ to_xyz


def exposure_of(volumes):
    """The unbound volume fixes the exposure: its brightness, in EV, is both the least and the most."""
    volume = next(v for v in volumes if v.get("unbound"))
    return 2 ** number(volume["AutoExposureBias"]) / (LUMINANCE_AT_EV_0 * 2 ** number(volume["AutoExposureMaxBrightness"]))


def without_roll(forward):
    """A spotlight's shadow map stands upright, however the lamp is turned about its own axis."""
    right = np.array([-forward[1], forward[0], 0.0])
    right = right / np.linalg.norm(right) if np.linalg.norm(right) > 1e-6 else np.array([0.0, 1.0, 0.0])
    return right, np.cross(forward, right)


def lights_of(dump):
    for light in dump["lights"]:
        if not light.get("visible") or light.get("hidden_in_game") or not number(light.get("Intensity")):
            continue
        world = world_matrix(light["transform"])
        axes = [world[:3, i] / np.linalg.norm(world[:3, i]) for i in range(3)]
        sun = light["class"].startswith("Directional")
        inverse_square = light.get("bUseInverseSquaredFalloff") is not False
        strength = number(light["Intensity"])
        if not sun:
            strength *= CM2_IN_M2 if light.get("IntensityUnits") == CANDELAS else UNITLESS_INVERSE_SQUARE if inverse_square else 1.0
        yield {"kind": 0 if sun else 1 if light["class"].startswith("Point") else 2, "at": world[:3, 3], "axes": axes,
               "colour": to_linear(np.array(light["LightColor"][:3]) / 255.0) * strength, "radius": number(light.get("AttenuationRadius"), 1e9),
               "cos_outer": math.cos(math.radians(number(light.get("OuterConeAngle"), 180))), "tan_outer": math.tan(math.radians(min(number(light.get("OuterConeAngle"), 80), 89))), "cos_inner": math.cos(math.radians(number(light.get("InnerConeAngle")))),
               "tube_length": number(light.get("SourceLength")), "soft_radius": number(light.get("SoftSourceRadius")),
               "falloff": number(light.get("LightFalloffExponent"), 8), "inverse_square": inverse_square, "casts": bool(light.get("CastShadows"))}


class Materials:
    """The table of tools/scene.py with the tints, switches and glow of the running game (tools/material_dump.lua)."""

    def __init__(self, ctx, table, live, folder, export_dir):
        self.ctx, self.table, self.folder, self.export_dir, self.pictures = ctx, table, folder, export_dir, {}
        with open(os.path.join(export_dir, "textures.json"), encoding="utf-8") as f:
            self.files = json.load(f)
        self.live = {bake.key_of(full): material for full, material in live.items()}
        self.white = ctx.texture((1, 1), 4, b"\xff" * 4)

    def entry(self, key):
        return self.table.get(key, {})

    def vector(self, key, *names):
        vectors = self.live.get(key, {}).get("vectors", {})
        return next((vectors[name][:3] for name in names if vectors.get(name)), None)

    def picture(self, key, as_drawn=False):
        name = self.entry(key).get("map")
        if not name:
            return None
        if (name, as_drawn) not in self.pictures:
            image = open_texture(self.folder, name) if as_drawn else Image.open(os.path.join(self.folder, name))
            image = image.convert("RGBA")
            t = self.ctx.texture(image.size, 4, image.tobytes())
            t.build_mipmaps()
            t.filter, t.anisotropy = (moderngl.LINEAR_MIPMAP_LINEAR, moderngl.LINEAR), 8.0
            self.pictures[name, as_drawn] = t
        return self.pictures[name, as_drawn]

    def raw(self, key, names, switch):
        """A texture of the running game's material that holds numbers and not a colour, or None."""
        live = self.live.get(key, {})
        full = next((live["textures"][name] for name in names if live.get("textures", {}).get(name)), None)
        name = self.files.get(full.split(" ", 1)[1], {}).get("file") if full and live.get("switches", {}).get(switch, live["chain"][-1].endswith(PRESET)) else None
        if not name or not os.path.exists(os.path.join(self.export_dir, name)):
            return None
        if name not in self.pictures:
            image = Image.open(os.path.join(self.export_dir, name)).convert("RGB")
            t = self.ctx.texture(image.size, 3, image.tobytes(), alignment=1)
            t.build_mipmaps()
            t.filter = moderngl.LINEAR_MIPMAP_LINEAR, moderngl.LINEAR
            self.pictures[name] = t
        return self.pictures[name]

    def glow(self, key):
        """What a material gives off by itself before exposure, or None."""
        total = number(self.live.get(key, {}).get("scalars", {}).get("Emissive Total Intensity"))
        if total:
            return np.mean([self.vector(key, "Color 1"), self.vector(key, "Color 2")], axis=0) * total
        return self.vector(key, "Param") if self.entry(key).get("unlit") and self.entry(key).get("blend") == 0 else None

    def casts(self, key, component):
        entry = self.entry(key)
        if any(name in (component.get("mesh") or "") for name in SHADOWLESS):
            return False
        return entry.get("base") != "M_Outline" and component.get("cast_shadow") is not False and entry.get("blend") not in (2, 3)


def put(program, **values):
    for name, value in values.items():
        if name in program:
            program[name] = tuple(float(v) for v in value) if isinstance(value, (np.ndarray, tuple, list)) else value


class Scene:
    """The exported meshes at full detail, where the game has them: what casts the shadows and hides the glow."""

    def __init__(self, ctx, dump, slots_by_mesh, export_dir, materials):
        self.ctx, self.materials, self.things, buffers = ctx, materials, [], {}
        self.depth = ctx.program(vertex_shader=VERTEX, fragment_shader=DEPTH_FRAGMENT.replace("LOADED_FIRST", repr(LOADED_FIRST)))
        self.glow = ctx.program(vertex_shader=VERTEX, fragment_shader=GLOW_FRAGMENT)
        for component in bake.components(dump, None):
            path = mesh_file(export_dir, component["mesh"])
            if not os.path.exists(path):
                continue
            if path not in buffers:
                buffers[path] = [(p["material"], ctx.buffer(np.hstack([p["position"], p["normal"], p["uv0"]]).astype("f4").tobytes()),
                                  ctx.buffer(p["indices"].astype("u4").tobytes())) for p in glb.read(path)]
                buffers[path] = [(name, *(ctx.vertex_array(program, [(v, "3f 3f 2f", "position", "normal", "uv0")], i) for program in (self.depth, self.glow)))
                                 for name, v, i in buffers[path]]
            world = world_matrix(component["transform"]) @ GLTF_TO_UE
            for name, depth, glow in buffers[path]:
                self.things.append((component, bake.material_key(component, name, slots_by_mesh.get(component["mesh"], [])), tuple(world.T.flatten()), depth, glow))

    def draw(self, program, shadows):
        for component, key, world, depth, glow in self.things:
            entry = self.materials.entry(key)
            if shadows and not self.materials.casts(key, component) or not shadows and entry.get("blend") in (2, 3):
                continue
            (self.materials.picture(key) or self.materials.white).use(0)
            put(program, world=world, colour_map=0, masked=entry.get("blend") == 1, clip=number(entry.get("clip"), 0.333), two_sided=bool(entry.get("two_sided")),
                glow=given if (given := self.materials.glow(key)) is not None else (0, 0, 0))
            (depth if shadows else glow).render()

    def shadow_map(self, light):
        sun, spot = light["kind"] == 0, light["kind"] == 2
        size = (SUN_SIDE, SUN_SIDE) if sun else (SPOT_SIDE, SPOT_SIDE) if spot else (3 * SHADOW_SIDE, 2 * SHADOW_SIDE)
        target, hidden = self.ctx.texture(size, 1, dtype="f4"), self.ctx.depth_renderbuffer(size)
        frame = self.ctx.framebuffer([target], hidden)
        frame.use()
        frame.clear(1e9, 1e9, 1e9, 1e9, depth=1.0)
        self.ctx.enable(moderngl.DEPTH_TEST)
        forward, right, up = light["axes"]
        if sun:
            light["sun_eye"] = SUN_MIDDLE - forward * SUN_BACK
            put(self.depth, eye=light["sun_eye"], fwd=forward, right=right, up=up, tan_half=SUN_HALF_WIDTH, aspect=1.0, far=2 * SUN_BACK, flat_view=True)
            self.draw(self.depth, True)
        elif spot:
            right, up = without_roll(forward)
            put(self.depth, eye=light["at"], fwd=forward, right=right, up=up, tan_half=light["tan_outer"], aspect=1.0, near=1.0, far=SHADOW_FAR, flat_view=False)
            self.draw(self.depth, True)
        else:
            sides = (((1, 0, 0), (0, 1, 0), (0, 0, 1)), ((-1, 0, 0), (0, -1, 0), (0, 0, 1)), ((0, 1, 0), (-1, 0, 0), (0, 0, 1)),
                     ((0, -1, 0), (1, 0, 0), (0, 0, 1)), ((0, 0, 1), (0, 1, 0), (-1, 0, 0)), ((0, 0, -1), (0, 1, 0), (1, 0, 0)))
            for i, (f, r, u) in enumerate(sides):
                frame.viewport = (i % 3 * SHADOW_SIDE, i // 3 * SHADOW_SIDE, SHADOW_SIDE, SHADOW_SIDE)
                put(self.depth, eye=light["at"], fwd=f, right=r, up=u, tan_half=1.0, aspect=1.0, near=1.0, far=SHADOW_FAR, flat_view=False)
                self.draw(self.depth, True)
        self.ctx.disable(moderngl.DEPTH_TEST)
        frame.release()
        hidden.release()
        return target

    def glow_views(self, eyes, exposure, intensity):
        """From each place to stand, in four directions, the blurred light of what shines by itself, and the distances."""
        width, height = GLOW_SIZE
        frame = self.ctx.framebuffer([self.ctx.texture(GLOW_SIZE, 4, dtype="f4"), self.ctx.texture(GLOW_SIZE, 1, dtype="f4")], self.ctx.depth_renderbuffer(GLOW_SIZE))
        for eye in eyes:
            for yaw in (0, 90, 180, 270):
                forward, right, up = rotation(0, yaw, 0)
                view = {"eye": eye, "fwd": forward, "right": right, "up": up, "tan_half": 1.0}
                frame.use()
                frame.clear(0, 0, 0, 0, depth=1.0)
                self.ctx.enable(moderngl.DEPTH_TEST)
                put(self.glow, **view, aspect=1.0, near=10.0, far=2 * SHADOW_FAR, flat_view=False)
                self.draw(self.glow, False)
                self.ctx.disable(moderngl.DEPTH_TEST)
                seen = np.frombuffer(frame.read(components=4, dtype="f4"), "f4").reshape(height, width, 4)[..., :3] * exposure
                if not seen.any():
                    continue
                away = np.frombuffer(frame.read(components=1, attachment=1, dtype="f4"), "f4").reshape(height, width)
                blurred = sum(share / len(BLOOM_SIZES) * intensity * ndimage.gaussian_filter(
                    seen, [size * BLOOM_SCALE / 100 * width / 2 / BLOOM_SIGMAS_IN_RADIUS] * 2 + [0], mode="constant") for size, share in zip(BLOOM_SIZES, BLOOM_SHARES))
                glow_map, depth_map = self.ctx.texture(GLOW_SIZE, 3, blurred.astype("f4").tobytes(), dtype="f4"), self.ctx.texture(
                    GLOW_SIZE, 1, np.where(away > 0, away, 1e9).astype("f4").tobytes(), dtype="f4")
                depth_map.filter = (moderngl.NEAREST, moderngl.NEAREST)
                yield view, glow_map, depth_map


def places_to_stand(prefixes):
    """EYES of the spots tools/capture_spots.json lists for the area, as far from each other as they come."""
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "capture_spots.json"), encoding="utf-8") as f:
        spots = np.array([place for prefix, places in json.load(f).items() for i, place in enumerate(places) if f"{prefix}_{i:02d}_".startswith(tuple(prefixes))], float)
    apart = np.linalg.norm(spots[:, None] - spots[None], axis=2)
    near = [(spots[i] * (1 - t) + spots[j] * t) for i, j in np.argwhere((apart > 0) & (apart < NEXT_PLACE)) if i < j for t in BETWEEN]
    spots, chosen = np.vstack([spots, *near]), [0]
    while len(chosen) < EYES:
        chosen.append(int(np.min(np.linalg.norm(spots[:, None] - spots[chosen][None], axis=2), axis=1).argmax()))
    return spots[chosen]


def small_faces(p):
    """Per triangle, whether the flat face it belongs to (all the piece's triangles in one plane) is small."""
    a, b, c = (p["position"][p["indices"][:, i]].astype(float) for i in range(3))
    across = np.cross(b - a, c - a)
    size = np.linalg.norm(across, axis=1)
    normal = across / np.maximum(size, 1e-12)[:, None]
    plane = np.hstack([normal * 20, (normal * a).sum(1, keepdims=True) * 100])  # (metres: a cm, or 3 degrees, is 1)
    planes, which = np.unique(np.round(plane), axis=0, return_inverse=True)
    area, near = np.bincount(which.ravel(), size / 2 * 10000), spatial.cKDTree(planes)
    area = near.sparse_distance_matrix(near, 1.8, output_type="coo_matrix").astype(bool).astype(float) @ area + area  # with what is in nearly the same plane
    return area[which.ravel()] < OUTLINE_FACE


def cold_room(volumes):
    """The volume with a white balance of its own: where it is, and what it does to the colours."""
    for volume in volumes:
        if not volume.get("unbound") and volume.get("transform") and abs(number(volume.get("WhiteTemp"), 6500) - 6500) > 1:
            world = world_matrix(volume["transform"])
            scale = np.linalg.norm(world[:3, :3], axis=0)
            return {"to_cold": np.linalg.inv(world @ np.diag([*(1 / scale), 1.0])), "cold_half": np.array(volume.get("half_size") or [100, 100, 100]) * scale + COLD_ROOM_GROWN,
                    "cold": white_balance(number(volume["WhiteTemp"]))}
    return None


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ("dump", "export_dir", "materials", "out"):
        parser.add_argument(name)
    parser.add_argument("--prepared", required=True)
    parser.add_argument("--spots", required=True, help="the area's places to stand: prefixes of the names tools/capture_tour.py gives its pictures")
    parser.add_argument("--pictures", help="lightmaps tools/bake.py made of the same layout: used for what the game draws by a formula")
    parser.add_argument("--pool", help="a picture to write of the lamp's pool on the floor, for tools/glow.py")
    parser.add_argument("--atlas", type=int, default=2048)
    args = parser.parse_args()
    began, side = time.time(), args.atlas
    os.makedirs(args.out, exist_ok=True)
    with open(args.dump, encoding="utf-8") as f:
        dump = json.load(f)
    with open(os.path.join(os.path.dirname(args.dump), "materials_table.json"), encoding="utf-8") as f:
        live = json.load(f)
    with open(args.materials, encoding="utf-8") as f:
        table = json.load(f)
    with open(args.prepared, "rb") as f:
        prepared = pickle.load(f)
    ctx = moderngl.create_standalone_context(require=430)
    ctx.disable(moderngl.CULL_FACE)
    materials = Materials(ctx, table, live["materials"], os.path.dirname(os.path.abspath(args.materials)), args.export_dir)
    scene = Scene(ctx, dump, live.get("mesh_slots", {}), args.export_dir, materials)
    volumes, eyes = dump["post_process_volumes"], places_to_stand(args.spots.split(","))
    exposure, cold = exposure_of(volumes), cold_room(volumes)
    bloom = number(next(v for v in volumes if v.get("unbound")).get("BloomIntensity"))

    # The laid out pieces, by page and material.
    texels = ctx.program(vertex_shader=TEXEL_VERTEX, fragment_shader=TEXEL_FRAGMENT)
    groups = {}
    for item in prepared["items"]:
        for p, key in zip(prepared["meshes"][item["path"]], item["keys"]):
            corners, numbers, count = groups.setdefault((item["page"], key), ([], [], [0]))
            each = p["indices"].ravel()
            corners.append(np.hstack([p["position"][each], p["normal"][each], p["uv0"][each], p["uv1"][each], np.repeat(small_faces(p), 3)[:, None]]).astype("f4"))
            numbers.append(np.arange(len(each), dtype="u4") + count[0])
            count[0] += len(each)
    buffers = [(page, key, ctx.buffer(np.concatenate(corners).tobytes()), ctx.buffer(np.concatenate(numbers).tobytes())) for (page, key), (corners, numbers, _) in groups.items()]
    pieces = [(page, key, ctx.vertex_array(texels, [(corners, "3f 3f 2f 2f 1f", "position", "normal", "uv0", "uv1", "small")], numbers)) for page, key, corners, numbers in buffers]
    put(texels, world=tuple(prepared["items"][0]["world"].T.flatten()), true_map=0, drawn_map=1, normal_map=2, metal_map=3)

    def screen(fragment):
        program = ctx.program(vertex_shader=SCREEN_VERTEX, fragment_shader=fragment)
        return program, ctx.vertex_array(program, [(corners_of_screen, "2f", "corner")])
    corners_of_screen = ctx.buffer(np.array([-1, -1, 1, -1, -1, 1, 1, 1], "f4").tobytes())
    constants = {"EYES": str(EYES), "USUAL": repr(USUAL), "ROUGHNESS_4": repr(ROUGHNESS ** 4), "SUN_HALF_WIDTH": repr(SUN_HALF_WIDTH), "SUN_SIDE": repr(float(SUN_SIDE)), "SPOT_SIDE": repr(float(SPOT_SIDE)), "SPOT_SLACK": repr(SPOT_SLACK), "MOST_SLACK": repr(MOST_SLACK), "CARTOON_SHADOW": repr(CARTOON_SHADOW), "SIDE": repr(float(SHADOW_SIDE))}
    lighting = LIGHT_FRAGMENT
    for name, value in constants.items():
        lighting = lighting.replace(name, value)
    (light_program, light_quad), (halo_program, halo_quad), (picture_program, picture_quad) = map(
        screen, (lighting, GLOW_TEXEL_FRAGMENT, PICTURE_FRAGMENT.replace("EYES", str(EYES)).replace("SATURATION", repr(SATURATION)).replace("SHINING_SHOWN", repr(SHINING_SHOWN)).replace("NEARNESS", repr(NEARNESS))))
    put(light_program, places=0, facings=1, shadow_map=2)
    light_program["eyes"] = picture_program["eyes"] = [tuple(map(float, eye)) for eye in eyes]
    put(halo_program, places=0, facings=1, glow_map=2, depth_map=3)
    put(picture_program, places=0, facings=1, colours=2, drawns=3, outlines=4, plains=5, shines=6, glows=7, exposure=exposure, strength=LIGHT, grey=GREY_LIGHT, grey_grazing=GREY_GRAZING, gloss=GLOSS,
        cartoon_lit=CARTOON_LIT, cartoon_shade=CARTOON_SHADE, cartoon_power=CARTOON_POWER, cartoon_threshold=CARTOON_THRESHOLD, has_cold=cold is not None)
    if cold:
        put(picture_program, to_cold=tuple(cold["to_cold"].T.flatten()), cold_half=cold["cold_half"], cold=tuple(cold["cold"].T.flatten()))

    lights = list(lights_of(dump))
    for light in lights:
        light["shadow_map"] = scene.shadow_map(light) if light["casts"] else materials.white
    glows = list(scene.glow_views(eyes, exposure, bloom))
    print(f"{len(scene.things)} things, {len(lights)} lights, {len(glows)} views of what shines, exposure {exposure:.4f}, {time.time() - began:.0f} s", flush=True)

    def layers(count):
        made = [ctx.texture((side, side), 4, dtype="f4") for _ in range(count)]
        for t in made:
            t.filter = (moderngl.NEAREST, moderngl.NEAREST)
        return made, ctx.framebuffer(made)
    (surface, on_surface), (lit, on_lit), (halo, on_halo), (total, on_total) = map(layers, (5, 2, 1, 2))
    pool = ctx.simple_framebuffer((POOL_SIDE, POOL_SIDE), 4, dtype="f4")
    pool.clear(0, 0, 0, 0)
    pool_program = ctx.program(vertex_shader=POOL_VERTEX, fragment_shader=POOL_FRAGMENT)
    put(pool_program, world=tuple(prepared["items"][0]["world"].T.flatten()), overs=0, centre=tuple(100 * c for c in POOL_CENTRE), reach=100 * POOL_HALF)
    floors = [(page, ctx.vertex_array(pool_program, [(corners, "3f 3x4 2x4 2f 1x4", "position", "uv1")], numbers)) for page, key, corners, numbers in buffers if key.split(".")[-1] == POOL_FLOOR]
    for page in range(prepared["pages"]):
        on_total.clear(0, 0, 0, 0)
        for shift in SHIFTS:
            on_surface.use()
            on_surface.clear(0, 0, 0, 0)
            ctx.disable(moderngl.BLEND)
            put(texels, shift=(shift[0] * 2 / side, shift[1] * 2 / side))
            for on, key, array in pieces:
                if on != page:
                    continue
                entry, glow = materials.entry(key), materials.glow(key)
                picture = materials.picture(key)
                (picture or materials.white).use(0)
                (materials.picture(key, True) or materials.white).use(1)
                shines, normals = bool(entry.get("unlit")) or glow is not None, materials.raw(key, NORMAL_MAPS, "Use Normal")
                metal = materials.raw(key, METAL_MAPS, "Use Metallic Texture")
                (normals or materials.white).use(2)
                (metal or materials.white).use(3)
                stylized = entry.get("base") == STYLIZED
                settings = materials.live.get(key, {})
                outlined = stylized and settings.get("switches", {}).get("Use Fake Outline")
                colour = entry.get("colour") or (0.5, 0.5, 0.5)
                tint = (1, 1, 1) if shines else materials.vector(key, "Color Map Tint", "Base Color Tint") or (1, 1, 1)
                put(texels, has_map=picture is not None, true_colour=colour[:3], drawn_colour=bake.lightable(entry), tint=tint,
                    kind=PICTURED if args.pictures and entry.get("base") in DRAWN_BY_FORMULA else (AS_DRAWN if picture else SHINING) if shines else SHADED_IN_TWO if entry.get("base") == CARTOON else PLAIN,
                    outline=tuple(number(settings.get("scalars", {}).get(name), 0.0) for name in ("Fake Outline Size", "Fake Outline Intensity")) if outlined else (0, 0),
                    grey=1.0 if stylized else 0.0, metal=1.0 if metal else 0.0,
                    power=STYLIZED_POWER if stylized and materials.live.get(key, {}).get("switches", {}).get("Affect Shading") else 1.0,
                    bumps=number(materials.live.get(key, {}).get("scalars", {}).get("Normal Intensity"), 1.0) if normals else 0.0,
                    glow=np.array((0, 0, 0) if glow is None else glow) * exposure)
                array.render()
            for unit, t in enumerate(surface[:2]):
                t.use(unit)
            ctx.enable(moderngl.BLEND)
            ctx.blend_func = moderngl.ONE, moderngl.ONE
            on_lit.use()
            on_lit.clear(0, 0, 0, 0)
            for light in lights:
                light["shadow_map"].use(2)
                forward, right, up = light["axes"]
                across, above = without_roll(forward) if light["kind"] == 2 else (right, up)
                put(light_program, **{k: light[k] for k in ("kind", "at", "colour", "radius", "cos_outer", "tan_outer", "cos_inner", "tube_length", "soft_radius", "falloff",
                                                            "inverse_square", "casts")}, fwd=forward, right=across, up=above, tube=up, sun_eye=light.get("sun_eye", (0, 0, 0)))
                light_quad.render(moderngl.TRIANGLE_STRIP)
            on_halo.use()
            on_halo.clear(0, 0, 0, 0)
            for view, glow_map, depth_map in glows:
                glow_map.use(2)
                depth_map.use(3)
                put(halo_program, **view)
                halo_quad.render(moderngl.TRIANGLE_STRIP)
            for unit, t in enumerate((*surface, *lit, *halo)):
                t.use(unit)
            on_total.use()
            picture_quad.render(moderngl.TRIANGLE_STRIP)
        ctx.disable(moderngl.BLEND)
        pool.use()
        total[1].use(0)
        for on, array in floors:
            if on == page:
                array.render()
        sums = np.frombuffer(total[0].read(), "f4").reshape(side, side, 4)
        covered = sums[..., 3] > 0
        ratio = sums[..., :3] / np.maximum(sums[..., 3:], 1)
        if args.pictures:
            pictured = np.frombuffer(surface[0].read(), "f4").reshape(side, side, 4)[..., 3] == PICTURED
            if pictured.any():
                given = np.asarray(Image.open(os.path.join(args.pictures, f"lightmap{page}.png")).convert("RGB"), float)[::-1] / 255
                ratio = np.where(pictured[..., None], given ** 2 * 2, ratio)
        if covered.any():
            nearest = ndimage.distance_transform_edt(~covered, return_distances=False, return_indices=True)
            ratio = ratio[tuple(nearest)]
        Image.fromarray((np.sqrt(np.clip(ratio / 2, 0, 1)) * 255 + 0.5).astype(np.uint8)[::-1]).save(os.path.join(args.out, f"lightmap{page}.png"))
        print(f"page {page + 1} of {prepared['pages']}, {time.time() - began:.0f} s", flush=True)
    if args.pool:
        at = ((np.arange(POOL_SIDE) + 0.5) / POOL_SIDE * 2 - 1) * POOL_HALF
        edge = np.clip((POOL_HALF - np.hypot(*np.meshgrid(at, at))) / POOL_EDGE, 0, 1)[..., None]
        picture = np.frombuffer(pool.read(components=4, dtype="f4"), "f4").reshape(POOL_SIDE, POOL_SIDE, 4)[..., :3] * 255 * edge
        Image.fromarray((np.clip(picture, 0, 255) + 0.5).astype(np.uint8)).save(args.pool)
        print(f"the pool on the floor: mean {picture.mean():.1f}, most {picture.max():.0f}")


if __name__ == "__main__":
    main()
