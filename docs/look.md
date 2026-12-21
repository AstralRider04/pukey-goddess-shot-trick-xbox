# Level look and scoreboard liquid, from the game's compiled shaders

Source: the PC game's own shader maps, disassembled, read on 2026-12-18. To repeat: the exporter's `--shaders` mode writes a shader map's
chunks from the game's archive; they are Oodle-packed DXBC, which D3DDisassemble turns to text. The maps: 32 = M_PP_LevelLook at level 2,
171 = level 3, 97 = level 4, 33 = M_BoardLiquid, 7 = M_BoardLiquidBubble.

## M_PP_LevelLook (title/src/graphics/look.cpp, tools/make_look.py)

It works on the screen's values, after the tone mapping. In order:

1. The colour times BasePreGain (the place) or FamPreGain (Femme).
2. Level 2, SatCopy (amount 0.149, scale 1.0292, offset): the picture enlarged that much and blurred 4 pixels, times SatCopyTint plus
   SatCopyOffset, laid over by the "hue" blend (weights 0.3, 0.59, 0.11). Ours takes the pixel itself as the copy, so it is in the table.
3. The colour table (64 cubed), another for Femme by her mask.
4. Level 2, Smoke (amount 0.1412, speed 0.5, warp 0.07, mean 0.0881): added, SmokeTint x amount x s. With p = time x speed, f0 = frac(p),
   f1 = frac(p + 0.5), w0 = 1 - |2 f0 - 1|, w1 = 1 - w0, flow = (sin(2 pi v + 0.7 p), sin(2 pi u - 0.5 p)):
   s = mean + ((tex(uv + f0 warp flow) - mean) w0 + (tex(uv + f1 warp flow) - mean) w1) / sqrt(w0^2 + w1^2).
5. Level 2, Grain (amount 0.2392, size 1, colour 0.55): a still 1024-pixel noise by the "overlay" blend, over everything. Its mean (0.704)
   brightens by up to a tenth and is in the table; the rest is a pass of 2 x the screen x the noise.

Level 3, over the place (Femme's table has none of it):

- ScreenPink, before the table: "overlay" of (0.9529, 0.1412, 0.3255) by T_LevelLook_Screen_L3 x 0.3176 (the windows, shelves and arch). Ours
  is the same blend as level 4's blobs, at most 5 of 255 from the second table that stood for it before.
- Smoke2, after the table: the formula of 4 with Smoke2Tint (2.7834, 0.1574, 0.6609) x 0.2824, only behind world y -240 to -260 cm (ours: a plane at
  z -2.5 marks it in the stencil) and in the ellipse at (0.497, 0.47) with radii (0.42, 0.62), from 0.35 of it outward fading.
- The marbled edges (T_LevelLook_Smoke_L3: white x 0.149, marble x 0.2 between Low and High): two copies swaying along the nearest edge, crossfaded,
  speed 0.28, warp 0.018, the pulse 1 + 0.2 sin(1.5 T).
- PoolLift 4 (c k / (1 + (k - 1) c) in a cone of light over the table, on the objects in the custom depth): ours is the scoreboard's tint x 1.7.

Level 4:

- The blobs, over everything before the table: "overlay" of T_LevelLook_Blobs_L4's colour by its alpha, c + min(c, 1 - c) x alpha x (2 x blob - 1). Ours
  the same, by a 33 x 19 grid (`DrawOverlay`). Against the PC's formula on two pictures of the bar: off by 2.2 of 255 on average (6.0 to 6.3 with the two
  extra tables that stood for it before).
- The posterise curve before the table, in each channel, is in the tables.
- The mosaic: the picture before the tables x 1.1 in blocks of 20 lines of 1080, growing in outside the ellipse at (0.5156, 0.5111) with radii
  (0.3229, 0.4444); not on the scoreboard.

- Femme (stencil 1: her battle pictures and the clips on the movie's plane) takes no table: where her mark is, the result is replaced by the picture
  itself x FamOriginalGrade (1.12, 0.96, 1.12) with the saturation 0.9. PartStrength's fourth value switches this on; it is 0 at levels 2 and 3.
- The glasses (stencil 3 and the box round them) get half of the look in a match (PartStrength 0.5), all of it while walking.

FocusGlow, levels 3 and 4, last of all: a glow round the number of the glass pointed at (custom stencil 4; the other numbers have 3).

- Round each pixel outside the number, 32 places on four rings of 6, 12, 18 and 24 pixels (of 1080 lines) are looked up, weighted 4, 3, 2 and 1. The
  share s that lies in the number gives c + (1 - c) x s x 0.6 x (1, 0, 0.3).
- Ours has s x 0.6 as the alpha of a picture for each number (`number_glow` in tools/make_battle.py), drawn after the tables in two passes, red and blue
  (`DrawNumberGlow`). Its size is set on the number's plane, for 11.2 pixels a centimetre.
- Not in the port: level 3 (FocusGlow's first value is 2) also pulls the red painted round the number towards the glow's colour.

Walking round the bar (MI_PP_LevelLook_L*_Search; maps 15, 171 and 31):

- LutMix 0.6 at levels 2 and 3 and 1 at level 4; it mixes the place's table only, not Femme's.
- Her standing picture (BP_LookPlayerCamera) writes no stencil: it is graded with the bar. Only her seated clips are marked as hers.
- Level 2 has no SatCopy and keeps Smoke and Grain. Levels 3 and 4 have Smoke2 over the whole view, Femme too (Smoke2Behind's third value is 0), with
  tints of their own. Level 4 has the blobs and no mosaic.

Not in the port: level 2's and 3's candle glow, the raised edges of the mosaic's blocks, level 4's eye key, Femme's own faint grain, and level 3's faint edges
(3 to 4 %) while walking. The mosaic over a glass is a quarter instead of a half.

## M_BoardLiquid (DrawVials in title/src/game/battle.cpp, tools/make_vials.py)

- The glow: t = clamp((z - 5.9) / 17.8), g = (1 - smoothstep(t))^1.3 x 0.8, colour = lerp(Color, GlowColor, g).
- The sides: lerp(RimDark, 1, smoothstep((|dot(N.xy, V.xy)| - 0.25) x 2.5)). The shade within 0.1 cm of the surface is 1.3.
- The flow: FlowNoise at (x, z - 1.5 time) x 0.25 / 1.3, the shade times 1 + 0.5 (noise - 0.5).
- The veins: lines, 1.8 pixels wide each way, where a twice-warped three-octave value noise crosses a whole number; it turns 0.35 rad/s and
  rises 0.8 cm/s. Ours is one still picture of it that slides; on the PC the noise also changes slowly by itself.

## NS_BoardLiquidBubbles (UpdateBubbles in title/src/game/battle.cpp)

Rings brighter than white. 1 + 4 x the fill a second, 0.36 to 0.44 cm, rising 3 to 6 cm/s; each drink adds 12 (30 at most) over 0.3 s from the
lowest 2.5 cm, 0.46 to 0.56 cm, rising 7 to 11 cm/s. They sway 0.04 of the radius at 2 to 3 turns a second and end 0.45 cm below the surface.

## Marks and outlines

- **The stencil marks** keep the scoreboard out of level 4's mosaic and tell where Femme is see-through. Every full-screen quad drawn before the mosaic (the
  vignette) must leave them alone: one that wrote them made the board pixelated too. Her pictures need an alpha test (0.02), or their empty corners
  are marked as a box round her.
- **Sparks and glows** add light over the picture, so they are drawn after the mosaic (`SEEN_THROUGH`); before it they came out as square blocks.
- **The outline of what can be used** (`DrawSceneGlow`): a prop is a run of draws that follow each other *in the file*. Loading sorts the draws by
  texture, so the run is looked for in the file's order (`Draw::place`); in the sorted order a prop of several textures fell apart into patches.
  The book pile is two props: the outline is on the lower one, in grey, as its interact point says.
  It comes from the PC's compiled shader (`MI_OverlayOutline_Focus_Glow`, `_Hint_SoulGlow_M2`), not from matching pictures: the shader looks for the
  nearest jump in depth (more than 1.5 cm + 0.4 % of the distance) 1.5, 3, 4.5 pixels and 0.45, 0.7, 1 x `GlowPx` away. On the prop's side of the edge that
  gives a line (weights 1, 0.8, 0.5) and a band (half every `BandFalloffPx`); on the other side a halo (half every `HaloFalloffPx` x the root of the pulse).
  Over the whole prop lies a faint tint. `tools/make_outline.py` takes these lights through the exposure (1/16, docs/battle/presentation.md) and Unreal's film
  curve into `title/src/graphics/outline_data.hpp`; three rings inside and three outside stand for the six distances.
  Differences from the PC: the tint is even (the PC's is stronger where the surface turns away), the noise and flicker are left out, lines that face the
  prop's middle are not halved, and a wide ring asks for a bigger jump where the PC leaves out slopes by comparing both sides.
  A masked prop's texture may only cut the shape: its colour darkened the line, and a faint ring kept in the alpha failed the alpha test.
  The sword is no part of the armour and has no outline.

## Gamma setting

In Settings, General. The port adds it; the PC has none. `settings::Values::gamma`, 70 to 200 in tens (100 leaves the picture alone), saved as `Gamma=`. It is the display's gamma ramp, v^(100 / gamma), so it costs
no drawing time; `video::SetMode` makes the ramp straight again, so it is set after each mode change. Not yet judged on the console.

## Pictures from the test discs

The test console's settings are widescreen: the 640 x 480 picture is the wide layout, squeezed. Set `EEPROM=eeprom_43.bin` for 4:3.
With the display asleep a window capture is black; the pictures are read from the console's memory instead (QMP `pmemsave` at the address in 0xFD600800).
