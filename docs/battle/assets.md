# Battle picture assets (title/data/battle.pkl)

`tools/make_battle.py` builds `title/data/battle.pkl` (not committed, like every game asset) and `title/src/game/battle_data.hpp` (committed: the tables the game needs). Same "EVP1" pack as `event.pkl` (`EventPack::Open/Load`, `LoadPictures(pack, prefix, list)` reads `prefix0, prefix1, ...` until one is missing). Spec of what each asset is for: `presentation.md`.

    tools/.venv/Scripts/python.exe -I tools/make_battle.py --ffmpeg ffmpeg.exe

Inputs: `assets/ui_tex/battle/{fam,famflip,glass,hud,hands}`, `assets/ui_tex/choice`, and the Money_obi under `assets/ui_tex/PUKEY_*`. Added by this work (exporter `--texture` / `--texarray`): the Win.A flipbook sprites (`famflip/T_FAM_WIN_A_TYPEA_{FRONT,BACK}_*`, FRONT and BACK 0001, 0017, 0018, 0020, plus BACK 0004, 0007, 0010, 0013, 0016), the Hellquila / Water / Hellspiritus icons (`hud/`), `hands/T2DArray_Player_WaitCheer_00.png`.

## Reuse findings

- `fcheer` (event.pkl) is `T_FAM_CHEERS_A_TYPEA` byte for byte (the toast's mp4 and the battle's are identical files, md5 6fa1663544826aead1aad6e778152f2f), and its change list `FAM_CHEER_CHANGES` (0 3 6 9 11 13 16) is exactly what my change detector finds. Not duplicated: the battle loads `fcheer` from event.pkl. Its box is `FCHEER_BOX` in the header.
- `T_FAM_DRINK_A_TYPEA_01` (the toast's `fdrink`) is the battle's weak drink, but the toast cut it at frame 24 of 79. The battle's `fdrw` is the whole 3.3 s clip (13 drawings; its first nine are the toast's), so it is a separate set with its own box.
- Player hands: `T2DArray_Player_Cheer` / `_Drink` are the arrays the toast already has (same assets, same slice counts 7 / 12 and frame maps 24 / 35 frames): reuse `pcheer0..6`, `pdrink0..11` and `PLAYER_CHEER_SLICES` / `PLAYER_DRINK_SLICES` of search.cpp. `T2DArray_Player_WaitCheer` has ONE slice (1920 x 1080 DXT1), so it is a still: new picture `pwait0`.
- Hand choice: `WB_Choise` is the same widget as the comic's (same hands `wait`, `yes`, `no`, same strips). The 1-line labels (`obiL`, `obiR`, `obiLf`, `obiRf`) are in event.pkl. The battle's Change button with its coin cost is the 2-line label (WidgetSwitcher index by line count), which event.pkl lacks: new `obiL2`, `obiL2f`, `obiR2`, `obiR2f` (504 x 174.5 units) and `handcoin`. A 3-line strip (`3W`, 526 x 232.5) exists in the widget but nothing in the bytecode shows it used: not packed.
- `DialogueBox_Obi_White` is also in ui.pkl's atlas (500 x 34.5 units, `WB_SearchLevelRoundBanner`); the battle's round banner is the same image at render scale 0.5 (1000 x 69 -> 500 x 34.5), so the picture is identical. Packed again as `obiwhite` (4 KB) so the battle pack stands alone; the rule banner is the same image tinted (1, 0, 0.102).

## What is in battle.pkl

167 pictures, 12,886,628 bytes (12.3 MiB, a little over the 12 MB target; the levers are at the end). Textures are powers of two; format 2 is DXT1 with 1-bit alpha (draw with alpha test 0.5, as the toast's Femme), 5 is DXT5 (mipmapped where stated). Sizes below are per picture on disc (= in memory).

### Femme clips (2560 x 1440 canvas, 24 a second, keyed from the green screen)

Each clip is its distinct drawings (a codec-noise-proof detector: a drawing is new when at least 150 pixels of the 640 x 360 frame differ by more than 20 of 255), all cut to ONE box per clip. `A B A` drawings share a picture (`*_SHOWS` maps each change to a picture).

| Prefix | Source | Pictures | Texture | Format | Bytes | Frames | Loop | Box x y w h |
|---|---|---|---|---|---|---|---|---|
| fidle1 | T_FAM_STANDBY_A_TYPEA_01 | 4 | 512x512 | 2 | 524,320 | 48 | yes | 628 108 1301 1332 |
| fidle3 | _03 (Fam alcohol >= 9) | 4 | 512x512 | 2 | 524,320 | 48 | yes | same |
| fidle4 | _04 (haggard) | 4 | 512x512 | 2 | 524,320 | 48 | yes | same |
| fblink | STANDBY_MABATAKI | 3 (+ fidle1's 4) | 512x512 | 2 | 393,240 | 48 | yes | same |
| fshuf | T_FAM_SHUFFLE_A_TYPEB | 8 | 512x512 | 2 | 1,048,640 | 23 | no | 628 114 1326 1326 |
| fdrw | T_FAM_DRINK_A_TYPEA_01 | 13 | 512x512 | 2 | 1,704,040 | 79 | no | 653 106 1265 1334 |
| fdrs | T_FAM_DRINK_A_TYPEA_02 | 20 | 512x512 | 2 | 2,621,600 | 86 | no | 82 0 2166 1440 |
| fres | T_FAM_RESULT_A_TYPEA_02 | 6 | 512x512 | 2 | 786,480 | 13 | yes | 466 77 1492 1363 |
| fwinb | T_FAM_WIN_A_TYPEB | 4 | 512x512 | 2 | 524,320 | 12 | yes | 444 30 1509 1410 |
| fsug | T_FAM_SUGGEST_A_TYPEA | 5 | 512x512 | 2 | 655,400 | 14 | no | 647 95 1311 1345 |
| fyes | T_FAM_YES_A_TYPEA | 4 | 512x512 | 2 | 524,320 | 8 | no | 642 48 1460 1392 |
| fcheer | (event.pkl) | 7 | 512x512 | 2 | 917,560 | 24 | no | 630 116 1328 1324 |

`fblink` is `fidle1` with a blink at the end (frames 0-39 are the same drawings): its `*_SHOWS` indices 0..3 are `fidle1`'s pictures, 4..6 are `fblink0..2` (`sharedPrefix`, `sharedCount` in `Clip`), so `fidle1` must be loaded with it (it always is: it is the idle). All idle clips and `fblink` share one box, so switching idle variants never moves her. `fdrs` is wide (arms out in the flash frames): its 2166 x 1440 box is squeezed into 512 x 512, about 0.24 px per source pixel horizontally; if that is too soft at 4:3, raise its texture to 1024 x 512 (needs the DXT size limit lifted, +2.6 MB).

### Femme flipbooks (1920 x 1080 sprites, FRONT / BACK planes)

| Prefix | Source | Pictures | Texture | Format | Bytes | Frames @ fps | Loop | Box x y w h |
|---|---|---|---|---|---|---|---|---|
| fpukeb | PF_FAM_PUKE_A_01 BACK | 9 | 512x512 | 2 | 1,179,720 | 33 @ 24 | no | 294 232 1211 848 |
| fpukef | PF_FAM_PUKE_A_01 FRONT | 9 | 512x256 | 2 | 589,896 | 33 @ 24 | no | 310 581 1007 405 |
| frsbb | FP_FAM_RESULT_A_TYPEB_01 BACK | 3 | 512x512 | 2 | 393,240 | 20 @ 15 | yes | 611 234 788 846 |
| frsbf | FP_FAM_RESULT_A_TYPEB_01 FRONT | 3 | 512x512 | 2 | 393,240 | 20 @ 15 | yes | 618 234 738 821 |
| fwinab | PF_FAM_WIN_A_TYPEA BACK | 9 | 512x512 | 2 | 1,179,720 | 32 @ 24 | no | 285 0 1388 1080 |
| fwinaf | PF_FAM_WIN_A_TYPEA FRONT | 3 (+ one blank) | 512x512 | 2 | 393,240 | 32 @ 24 | no | 288 0 1347 1022 |

Frame sequences come from the PaperFlipbook key frames (`FramesPerSecond`; FP_FAM_RESULT_* has none, so the 15 default). Win.A FRONT and BACK are NOT the same sequence (BACK steps 0001 0004 0007 0010 0013 0016 0017 0018x2 0020x13; FRONT holds an empty 0001 for 16 frames): `FWINAF_SHOWS` has `-1` for "draw nothing". The soft-alpha test picked DXT5 for the puke FRONT (8% partly transparent pixels, the splash) and DXT1 for the rest (1%).

### Placing Femme (the convention for both kinds)

Her plane is centred at (0, -200, 170) with its long side along X. A picture with box (x, y, w, h) in its source canvas (cw x ch) covers, with `W x H` the plane's size in cm: left = cx - W/2 + x/cw * W, right = left + w/cw * W, top = (170 + H/2) - y/ch * H, bottom = top - h/ch * H; UV 0..1 over the whole texture (u0 v0 top-left, as `DrawSearchFemme` does for `fcheer`). So a clip needs only its box, never per-picture offsets.
- mp4 clips (canvas 2560 x 1440): the movie plane, W x H = 281.6 x 158.4 (`MOVIE_PLANE_*`).
- flipbooks (canvas 1920 x 1080): W x H = 288 x 162 (`FLIPBOOK_PLANE_*`). Their PaperSprites are authored at 3840 x 2160 (`BakedSourceDimension`; I confirmed X = (U - 0.5) x 3840 on the baked vertices) with pivot at the centre, and `PaperFlipbook_Root` is scale 0.075 at Z 170: 3840 x 0.075 = 288 cm, so the 1920 x 1080 export stands for a 288 x 162 cm rectangle, 2.3% bigger than the movie plane. Puke is raised 5 cm. FRONT is drawn in front of the glasses/board and BACK behind them (which plane goes where is still UNVERIFIED; the materials are `BaseM_SpriteMaterial_DisableDepthTest_CustomDepth` for FRONT, `MI_SpriteMaterialMask` for BACK).

### Glasses (1200 x 1200 canvas, pivot at the centre, a 30 cm quad on the glass actor)

All 27 sprites cut to one box (252 65 705 970), 128 x 128, DXT5 with mipmaps (21.8 KB each, the glass is drawn small: about 55 to 150 px wide at 640 x 480). `gstart0..5` (START 0001 0003 0005 0008 0011 0014), `gloop0..3`, `gsel0..8`, `gtypeb0..7` (TYPEB 0001 0004 ... 0022): 128,208 + 87,472 + 196,812 + 174,944 bytes with the headers; the per-frame sequences are `GLASS_{START,LOOP,SELECT,TYPEB}_FRAMES` (START: 0..5 gstart then 6..9 = gloop0..3).

### Bottles, hands, HUD

| Names | Source | Texture | Format | Bytes |
|---|---|---|---|---|
| bottle_hellmouth, bottle_hellquila, bottle_water, bottle_hellspirytus | T_BOTTLE_I_00_Hellmouth_010, _00_Hellquila_020, _01_Water_030, _01_Hellspiritus_040 (whole 1500 x 1500) | 256x256, mipmaps | 5 | 87,408 each |
| pwait0 | T2DArray_Player_WaitCheer (1 slice), box 1338 444 582 636 of 1920 x 1080 | 256x256 | 2 | 32,776 |
| plate | the Choose plate: DialogueBox 9-slice drawn at 670 x 90 units (corners kept at their source size, margins 108 x 16 px) | 512x64 | 5 | 32,776 |
| obiwhite | DialogueBox_Obi_White, 500 x 34.5 units | 256x16 | 5 | 4,104 |
| bonus, bonusobi | daialgue_0316 (984 x 234 units), Fam_Obi header (570 x 38) | 512x128, 256x32 | 5 | 64 KB, 8 KB |
| coin, handcoin, moneyobi | coin_back (80 x 80), Hand_money_coin (50.5 x 50.5), Money_obi (456 x 107.5) | 64x64, 32x32, 256x64 | 5 | 4, 1, 16 KB |
| digminus, dig0..dig9 | N2_{-,0..9}_Number_blackborder | 64x64 each | 5 | 4 KB each |
| divider, underline | board face: shikiri (10 x 335 units), line (143.5 x 17) | divider 256x16 (turned 90 degrees, u runs top to bottom), underline 64x8 | 5 | 4 KB, 1 KB |
| obiL2, obiL2f, obiR2, obiR2f | WB_Choise two-line label strips, normal / focused (504 x 174.5 units) | 256x128 each | 5 | 32 KB each |

Sizes follow one unit = 640/1440 px, the next power of two up. The digits are all stretched to the same 114.5 x 165 cell: the widget calls `SetBrushFromTexture(texture, bMatchSize = False)` (read from the bytecode), so the 1 (136 x 328 source) is drawn as wide as the 0; hence `DIGIT_CELL_W/H` and no per-digit widths (the source sizes are in the header for reference). The widget scale is 0.6. The divider is stored turned so no texture is taller than wide (xemu hung once on a 128 x 256 DXT1). The Challenge Bonus text rows, the help "?" button, the Hand/Status buttons (`title03_Button_*`, in hud/ but not packed), the key glyphs and all text are not pictures (text is ui.pkl's fonts).

## Memory (textures only; DXT1 128 KB per 512 x 512, no mipmaps except the glasses and bottles)

Whole pack resident: 12.3 MiB, plus event.pkl's fcheer / pcheer / pdrink (2.1 MiB) and its choice hands (0.94 MiB) when those are wanted. Per-state subsets with `LoadPictures` by prefix:

| State | Prefixes | MiB |
|---|---|---|
| Always (HUD) | plate obiwhite bonus bonusobi coin moneyobi dig* divider underline + obiL2/R2 pairs | 0.30 |
| Bottle choice | the bottle icons on show (0.083 each), `wait*`/`yes*`/`no*` hands of event.pkl | 0.33 + 0.94 |
| Idle (every turn) | fidle1 + fblink (or fidle3 at alcohol >= 9) | 0.88 |
| Shuffle | fshuf | 1.00 |
| Glass choice | gstart gloop gsel (gtypeb only for the B glass) + pwait0 | 0.43 |
| Cheer | fcheer (event.pkl) + pcheer + pdrink | 0.88 + 0.44 + 0.75 |
| Drink | fdrw or fdrs | 1.63 / 2.50 |
| Result | fres, or frsbb + frsbf | 0.75 |
| Win | fpukeb + fpukef | 1.41 |
| Lose | fwinb | 0.50 |

A turn's worst set (idle, shuffle, glasses, cheer, strong drink, result, HUD) is about 8.3 MiB if everything is resident at once (9.3 with the choice hands); loading by state (free the shuffle, bottle and glass sets before the cheer; free the cheer set before the drink) keeps the peak near 4.5 MiB (idle + strong drink + result + HUD).

## Not found, not done, caveats

- Nothing in the task's list was missing from the game files. The mp4s have no alpha (a green screen), keyed with `make_ui.key_green`, so edge pixels have a faint dark fringe, as in the toast.
- Level-1 Femme clips the spec lists but I did not pack: Bow, PUKE_A_04 (overkill), the other STANDBY expressions (_02, _05 ... _15) and the Level B/C variants.
- Bottle / glass tint (`Change Color`) and the board's liquid are not pictures here.
- Frame rates: the flipbook `FramesPerSecond` 24 is read; FP_FAM_RESULT_* is 15 (the UE default for a flipbook asset that stores none), UNVERIFIED but its sprites hold 3 frames each as the 24 fps ones do at 8 fps.
- Size: 12.3 MiB. To get under 12 MB (decimal) by about 1 MB: `fres` and `fwinb` to 256 x 256 (about -0.98 MB together; both loop on screen, so they would look soft), or `fpukeb` to 512 x 256 (-0.59 MB); to go the other way (sharper, bigger) raise `FEMME_SCALE` in `make_battle.py`.
