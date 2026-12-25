# The battle's moving props

How the drinking-match props move in the game, and the files `tools/make_props.py` makes so the console can draw them.
Sources are read from the game's Blueprint exports (`assets/battle_json/*.json`, fresh exports of BP_Board, BP_GrassPlacementHandler
and LS_GlassShuffle, bytecode decompiles) and from the level (`assets/level_json/LV_Sandbox_MainGame_GamePlay.json`, live dumps in
`assets/dumps`). "bc N" is the byte offset inside the Blueprint's `ExecuteUbergraph_*` bytecode. UE units are cm, Z up; glTF
metres = (UE X, UE Z, UE Y) / 100. Anything marked UNKNOWN is native C++ whose values are not in the pak (the disassembler
was not reachable while this was written).

## 1. What the title gets

`python tools/make_props.py` (repo venv, `tools/.venv/Scripts/python.exe -I`) writes, all 688 KB together:

| file (`title/data/`) | contents | local frame / pivot (glTF metres) |
|---|---|---|
| `props_board.pkl` | SM_Board01 (512x512 DXT1, the material's tint DBCDD8 baked in) plus both SM_BoardTube01 tubes at x -0.20 / +0.20 | BoardMesh origin (0,0,0); board x +-0.233, y -0.252..0.350, z -0.053..0.115 (front is +z); tubes y -0.2135..0.2221 |
| `props_liquid_fam.pkl` | SM_BoardLiquid_Wave in DF3B83 (pink, left tube) | bottom centre (0,0,0); x/z +-0.0104, y 0..0.3947 at scale 1 |
| `props_liquid_player.pkl` | the same mesh in 05D39A (green, right tube) | same |
| `props_eye.pkl` | UV sphere of diameter 1 m (the engine's Sphere is 100 cm) in EB479F | centre (0,0,0) |
| `props_shelf.pkl` | SM_ChainShelf01, plank and chains (512x512 DXT1 T_ChainShelf01_C), unthinned 19k triangles | bottom centre of the plank (0,0,0); x +-0.30, y 0..1.579 (chains rise), z +-0.040 |

All are PKL1 version-2 scenes as `cook.py` writes (TEXR, MATL, LMAP with 0 pages and `unseen_light`, VERT, INDX, DRAW, empty
COLL, a dummy SPWN the loader insists on, TDAT). Every draw is page -1, so a pixel is texture (or material colour for the
untextured ones) times `min(1, unseen_light * 2)` and the scene's `tint`: the shelf uses 0.4 (0.8 brightness, the bar is dim
there), the board, the flat liquid and the eyes 0.5 (colour as it is). The board's light is its `tint`, `BOARD_LIGHT` in
`title/src/game/battle.cpp`: the PC's board in a match over the plain texture, measured on a screenshot. Textures are power-of-two DXT with a full mip chain.

Drawing: `DrawScene` loads each draw's own dequantisation matrix into GL_MODELVIEW (replacing it), so the model matrix of a
prop has to be folded into the projection argument: `DrawScene(props, proj * view * model, light)`. The frustum test uses the
draw boxes in the local frame with the same matrix, so it stays right. A prop placed at UE location L with UE rotation R:
`model = UE_TO_GLTF * T(L) * R * S * GLTF_TO_UE` (`tools/scene.py`); in glTF space that is a translation by `(L.x, L.z, L.y) / 100`
and, for yaw about UE Z, a rotation about glTF Y (negated, the axis swap mirrors it).

What a draw cannot do (DrawScene disables blending; only alpha-test and two-sided exist):
- The tube is 20% opaque translucent in the game (MI_SRS_ScoreBoardTube: Highlight Opacity 0.2, Non-Highlight Opacity 0.2, unlit).
  `props_board.pkl` keeps it as an alpha-tested thin highlight stripe (front and back of the column), so the liquid stays visible.
- The eye halos (MI_BoardEyeHalo, additive two-sided plane, HaloColor FF4FAF, StreakCoreColor FFE4F3) are not exported; the game draws
  an 8 cm plane (centre eye) / 11.2 cm (side eyes) additive behind each eye. The title draws eyes and halos itself as blended
  discs (`DrawEyes` in `title/src/game/battle.cpp`), fitted to a PC screenshot; `props_eye.pkl` is not used.
- The liquid is translucent and wavy in the game (M_BoardLiquid, unlit; WaveLength 3, WaveFreq 1.5, MeniscusHeight 0.06, Rate 10 Fam / 8
  player, GlowColor F6B8D7 / B8FAEC, VeinColor FF59D7 / 05FDD5). The file is the flat column in the base colour; bobbing the top is not possible
  without per-vertex work.

## 2. BP_Board, the scoreboard

Actor `StaticMeshActor_0` (class BP_Board_C) in `LV_Sandbox_MainGame_GamePlay`; root at UE (71.063623, -170.88393, 170), yaw 35 deg.
It is NOT in the cooked bar. Components (relative to their parents; BoardMesh is a child of TiltPivot, the rest of BoardMesh):

| component | mesh / widget | relative transform |
|---|---|---|
| TiltPivot | scene | child of root |
| BoardMesh | SM_Board01, material MI_SRS_ScoreBoard (masked clip 0.3333, T_Board01_C, Base Color Tint DBCDD8 = 0.704/0.606/0.683) | origin |
| SM_BoardTube_Left / _Right | SM_BoardTube01 | (-20,0,0) / (20,0,0) |
| LiquidMesh_Left / _Right | SM_BoardLiquid_Wave, MI_BoardLiquid_Fam / _Player | (-20,1,-19.5) / (20,1,-19.5) |
| EyeMesh_Center | engine Sphere, MI_BoardEye_P1_R1 | (0,8,29) scale 0.005 (0.5 cm) |
| EyeMesh_Left / _Right | engine Sphere | (-3,4,26) / (3,4,26) scale 0.007 (0.7 cm) |
| EyeHalo_* | Plane child of each eye, MI_BoardEyeHalo | scale 16 of the eye's (about 8 / 11.2 cm) |
| RuleIcon_Left | Plane, unlit masked, texture Bacchus_GUI_09_BOARDlayout_02_rule01 | (-9,3,-17), pitch 20 roll 90, scale 0.1 |
| RuleIcon_Right | Plane, texture RuleIcon_01 (Fam's skill/rule icon), hidden by default | (7,3,-18), pitch -10 roll 90, scale (0.175,0.1075,0.0025) |
| BoardWidget | WB_MainGame_Board, DrawSize 512x512 | (0,4,5), yaw 90, scale 0.075 (38.4 cm square) |
| BoardWidgetBack | WB_MainGame_Board_Back, draw at desired size | (0,-2,0), yaw -90, scale 0.046875 |
| BubbleFX_Left / _Right | Niagara NS_BoardLiquidBubbles | |
| ForCustomDepth_Front / _Back | planes, not rendered | |

Defaults: Hide Actor Offset (0,0,200), Init Actor Rotation set from the placed actor at BeginPlay (yaw 35), sounds FamTrickGlowSound = GainTP,
TiltSound = Bodyfall. Eye colours (MI_BoardEye_P1_R1, unlit): CenterColor EB479F, EdgeColor 780D43, HighlightColor FFF5FC, BodyEmissive 0.7,
EmissiveScale 13. The face widget layout (FEMME / YOU columns, back face shows the hovered drink) is in `presentation.md` section 2.1; it needs a
render-to-texture (512x512, placed as above on the board's front, the back widget on the rear) and is not part of the mesh files.

### Visibility: search mode vs battle

The board is not shown outside the battle. Event_000 (the intro) runs `@HideBoard 1`; `CS_Search_Continue` runs `@HideBoard 10` for the
map-opens-with-board blackout; `@ShowBoard 1` comes with `@StartMainGame` when the intro is skipped; the battle's Start script runs
`@ShowBoard`; `Battle_Win` runs `@TiltBoard Reset=true` two seconds after the win. `OnStartMainGame` (bc 1075) un-hides the actor and binds
`DrinkerStatus.OnUpdatedAlcohol` of the player and bartender; `OnEndMainGame` (bc 4547) hides it at once. The search-mode scene
`Search_CS_Search_BarDrink` shows it with `@PrepareBoardDrinkPreview / @ShowBoardDrinkPreview / @BoardFaceToCamera / @BoardEndFaceToCamera /
@HideBoard 10 / @EndBoardDrinkPreview` and `@ShowBoard` when the glass drops. Live dumps: `boot.json` root Z 170 (shown at boot), the
pre-match and late-match dumps root Z 370 (170 plus the 200 hide offset), `match.json` Z 170; the liquid and eye components are
visible = False while the match runs (nothing to show at 0 alcohol / no eyes).

### Show / Hide (position)

- Timeline `Show`, 0.5 s, CurveFloat_3 cubic 0 at t 0.0145 to 1 at t 0.5. Update (bc 5297): `SetActorLocation(VEase(A = InitLoc + HideOffset (0,0,200), B = InitLoc, alpha, Linear, 2.0, 2))`, so it slides down 200 cm. Play rate = the `SpeedRate` argument.
- `Show(SpeedRate)` (bc 4563): SetPlayRate, un-hide, PlayFromStart. `Hide(SpeedRate)` (bc 5223): SetPlayRate, ReverseFromEnd. When the timeline finishes with direction Backward the actor is hidden (bc 4490 / 4521). `@ShowBoard` / `@HideBoard N` are the chobi commands; N is the speed rate (default 1, 10 = effectively instant).
- Shown position: root Z 170; hidden: Z 370.

### Rotate (front / back)

Timeline `Rotate`, 0.25 s, CurveFloat_2 cubic 0 to 1. `Rotate()` toggles `IsFront`, calls the native `BCS_Board:Rotate`, plays SE RotateBoard and
sets BoardMesh's relative rotation to `REase(start, ComposeRotators(start, yaw 180), alpha, shortest path, linear)` (bc 6011 / 6073 / 6141); if
already playing it first snaps to start + 180. `ToBack()` calls Rotate when IsFront, `ToFront()` when not. Hovering a BP_Drink
(`OnBeginCursorOverDrink`, bc 3602) sets WB_MainGame_Board_Drink on the back and turns to the back; ending the hover turns back (bc 3800); a hovered
BP_Glass with `bIsOpenedToPlayer` does the same (bc 5565 to 5807). `Start Watch Drink Focus` (bc 3460) and `Start Watch Glass Focus` (bc 5451) collect
the BP_Drink_C / BP_Glass_C actors and bind their cursor events; `End Watch Glass Focus` (bc 5822) clears them and calls ToFront.
The back widget never sets `TextBlock_Plus`, so it always shows its designer text "+5"; its `Points` array is empty, so the TP pips show nothing.
Ours: `UpdateBoardTurn`, `BoardMeshYaw` and `DrawBoardBack` in battle.cpp, for the glasses in the player's pick. The bottles' hover needs a mouse
on the PC (a pad picks the hands there), so it is not made.

### Shake

Timeline `Shake` (0.2 s). CurveVector_0 has only the Z channel: keys (0, 0), (0.0823, 0.1851), (0.1191, -0.089), (0.2, 0), linear, set as BoardMesh's
relative location (cm). Each update also undoes the previous pitch and adds pitch `-3 deg * max(0, sin(47.1239 * t))` for t in 0..0.4 (so over 0.2 s two bumps,
at 0 to 0.067 s and 0.133 to 0.2 s). `ShakeBoard` (bc 7628 to 15) calls the native `BCS_Board:SloshLiquids(1.0)` and plays the timeline from the start.

### Face To Camera

`Start Face To Camera` (bc 4398): `SetActorRotation(yaw 10)` then ShakeBoard, a snap (no interpolation; initial yaw 35). `End Face To Camera` (bc 4459):
`SetActorRotation(Init Actor Rotation)`. The cheer state (GA_Cheer) switches to the WatchBoard camera and calls StartFaceToCamera and ShakeBoard.

### Tilt

`TiltBoard` is native (class BCS_Board has TiltRotation, TiltDuration, TiltOvershoot, TiltSound = Bodyfall, TiltPivot). Read from the program: 15 degrees
clockwise on the board's face in 0.18 s, the part done at t (0 to 1) being 1 - (1 - t)^3 + 0.25 t sin(pi t).
Used on an overkill win; `@TiltBoard Reset=true` puts it back under the black. Ours: `BoardMatrix` in battle.cpp, from `Op::COINS_WIN`.

### Liquid fill

`On Update Alcohol Player` (bc 1373) / `Bartender` (bc 1616): `pct = DrinkerStatus.GetAlcoholPercent()` (alcohol / maximum); the Blueprint stores
`Vector2D(current LiquidMesh scale Z, pct)` and plays a 0.2 s timeline (cubic 0 to 1, CurveFloat_0 / _0_1) but its update function is empty, so the native
BCS_Board does the lerp and spring (BCS_BoardLiquidSettings: FillFrequencyHz, FillDampingRatio, FillOvershootMaxCm, tilt/inertia, slosh impulse, agitation;
values UNKNOWN). Rule for the console: the liquid mesh's scale Z (UE up, glTF Y) equals `alcohol / max`, 0 to 1 (more than 1 on overkill), eased over 0.2 s with a
little overshoot; position (-20,1,-19.5) left = Fam (pink), (20,1,-19.5) right = player (green); the mesh origin is at the bottom so scaling alone fills it
(full height 39.5 cm, which reaches the tube's top at 20). Hidden at 0.

### Eyes

`EyeMeshs` array order = [Right, Left, Center] (added at BeginPlay, bc 714 to 850). `Update Eye Mesh Visiablity(count)` (bc 2524 / 4681) and
`OnFamRuleGaugeChanged(NewGauge, GaugeMax)` (bc 7578) play a 1.0 s timeline with events at 0.1, 0.3 and 0.5 s; event n shows or hides `EyeMeshs[n-1]` through the
native `SetEyeVisibleAnimated` when `(count >= n)` differs from the eye's current state, with SE GainTP. So the eyes light up one by one (right, left, centre) as
Fam's rule gauge fills. The animation lengths (EyeHideDuration / EyeHaloDuration / EyeFlareDuration) are native, UNKNOWN; use a 0.15 s scale-in with a halo flash.

## 3. BP_DrinkBoard, the chain shelf

Actor `BP_DrinkBoard_C_1` in `LV_Sandbox_MainGame_GamePlay`, root (0,-140,155); component `Board` = SM_ChainShelf01 at relative (0,0,150) when idle.

| state | Board relative | shelf origin (UE) | glTF y of its bottom |
|---|---|---|---|
| raised / idle (what the static bar shows) | (0,0,150) = `Saved Relative Locaiton` | Z 305 | 3.05 (matches the cooked boxes y 3.05 to 4.63) |
| lowered (choosing drinks) | (0,0,0) | Z 155 | 1.55 |

- Timeline `Timeline`, 0.25 s, CurveFloat_0 linear 0 to 1. Update (bc 3497): `Board.SetRelativeLocation(VEase(Saved(0,0,150), (0,0,0), alpha, Linear, 2.0, 2))` so it falls 150 cm in 0.25 s, linearly. BeginPlay (bc 2933): save location, make the Points array, bind OnStartGamePhase (un-hide) / OnEndGamePhase (hide) / the status check, `Timeline.Reverse()` (the raised pose), hide the god rays.
- `Show()` (bc 1441): destroys the previous spawned drinks, `Drink Options = GetSortedDrinks([DrinkDeck[0], [1], [2]])`, spawns a BP_Drink_C at Point00 / 01 / 02 (DrinkData set, attached keep-world to the point so they ride down), SE SpecialBottleApper for a special drink, then `Timeline.PlayFromStart` and SE RackDown (bc 2897).
- `Hide()` (bc 3385): `Timeline.Reverse` (it rises again) and turns off the drinks' collision and visibility.
- When: `GA_MainGameState_PlayDrinkToBoard` calls `Drink Board.Show()` after SetupDrinkDeck / ShuffleDrinkDeck(5) (and again on a reroll, after Hide and a 0.5 s delay), `Hide()` when a drink is confirmed or the choice is left, plus `Start Watch Drink Focus`, SE BottleChange and ToFront at the end. The status-check screen opens it at `StatusCheckBase + (-65,0,0)` and closes with Hide.
- Points (children of Board): Point00 (-15, 0.1, 0), Point01 (0,0,0), Point02 (15, -0.1, 0); lowered, the bottles' origins are UE (-15,-139.9,155), (0,-140,155), (15,-140.1,155).
- SM_GodRays / SM_GodRaysDepth (light shaft; relative (1.37108, 39.9353, -10.2138), rotation pitch 24.643 yaw -269.048 roll 2.10775, scale (0.2,0.2,0.1975)) are `bVisible = false` and only shown when the timeline has finished forward and no status check is open. They are not in the cook. Optional.

### Removing the shelf from the static bar

The part in `bar.pkl` is `LV_Sandbox_MainGame_GamePlay:PersistentLevel.BP_DrinkBoard_C_1.Board` (the dump's component name is
`StaticMeshComponent /Game/Bacchus/Maps/Sandbox/MainGame/LV_Sandbox_MainGame_GamePlay.LV_Sandbox_MainGame_GamePlay:PersistentLevel.BP_DrinkBoard_C_1.Board`;
`tools/cook.py` `load_parts` sees it as `c["name"]`, `short(c["name"])` is `PersistentLevel.BP_DrinkBoard_C_1.Board`). Its six draws (pages 0 to 4 and -1, about
10 000 vertices, box x +-0.30, y 3.05..3.94, z -1.44..-1.36) and its collision triangles should both be left out:
add a set such as `NO_DRAW = {"BP_DrinkBoard_C_1.Board"}` in `cook.py` and skip any component whose name ends with an entry in `load_parts`
(`comps = [c for c in comps if not c["name"].endswith(tuple(NO_DRAW))]`), which drops both the drawing and the collision (collision is built from the same parts). The
cook was not run again for it. The battle then draws `props_shelf.pkl` at the shelf pose from the table above (translation `(0, y, -1.40)` with y = 3.05 raised, 1.55
lowered; no rotation, no scale). Outside the battle a separate raised draw is needed if the shelf should still be visible (it is in the game, up by the ceiling).

## 4. BP_Drink, a bottle on the shelf

Components: `Plane` (SM_DrinkPlane, BaseM_UnLitMasked_RemovePostProcess, texture parameter `Texture` = `DrinkData.GetIcon`; roll 90, scale 0.6, so a 60 x 60 cm quad
standing on the point: x +-30, Z 0..60 above the point, origin at the bottom centre); its child `Box` (BoxExtent (15,32,1) at (0,-34,0), BlockAllDynamic) is the hover / click volume
(about 18 cm wide, roughly Z 1..40); `Plane1` aura (M_BOTTLE_Aura at (0,-1,0)) only when `DrinkData.bIsSpecial`.

Number label: `Scale` scene at (0,0,35) above the point (bottle top is 60, so the label sits over the bottle's middle-upper) with three SM_DrinkPlane children
(BaseM_T2DArrayAnimation, texture array T2DA_Number, scalar `Index`): centre plane scale (0.075,0.1,0.075) = 7.5 x 10 cm at (0,1,10); left / right planes at
(-4 or -3, 1, 10) / (4 or 3, 1, 10), shown only when the alcohol is below 0 or at least 10 (two digits). One digit: Index = |alcohol| mod 10 (+11 when focused). Two digits: tens
= alcohol / 10 (+11 focused), units in the second plane; a negative value uses Index 22 (23 focused) for the minus sign. `UpdateNumber` runs at ReceiveActorBegin/EndCursorOver. Focused: the Scale
component scales to 1.3 (1.0 otherwise).

Animation: idle timeline, 1.95 s looping; CurveFloat_0 gives pitch with keys (-0.5,-1), (0,0), (0.5,1), (1,0), (1.5,-1), (2,0), CurveVector_0 xyz keys
(-0.448,-0.315), (0,0.001), (0.46,1.226), (1.016,0.074), (1.544,-0.787), (2,0). BeginPlay (bc 1623): start time random 0..2 s, play rate random 0.3..0.8. Update (bc 15):
`Scale.SetRelativeLocationAndRotation(CurveVector * 0.5, pitch = CurveFloat * 8)` then add (0,0,35): the label rocks +-8 deg and bobs at most 0.6 cm. Popup timeline 0.5 s: CurveVector_1, only Z, keys (0,0), (0.1,5), (0.2,0),
(0.3,5), (0.4,0) set `Plane`'s relative location (0,0,z): the bottle hops 5 cm twice when the cursor enters (not if already playing). Click sends the gameplay event `Bacchus.Event.Drink.Selected`.
`UserConstructionScript` plays `DrinkData.PlayEffects(ToDrink)`. There is no fade or scale-in: the bottles appear by riding down with the shelf.

## 5. Glasses

`BP_GrassPlacementHandler` (the level instance named `BP_Glass_C_0`) at UE (0,-140,141), SpawnLocationOffset (26,0,0) (class default 30). The native `AddGlassToBoard`
places three glasses at X -26, 0, +26 and calls RestartAnimation on each. `BP_DrinkPlacementHandler` root (0,-140,120.14152), PlaceOffest (20,0,0).

BP_Glass: `PaperFlipbook_Glass` sprite at (0,0,-10), scale 0.025, MI_SpriteMaterialMask; flipbooks Start / Loop / Pick / Selected = PF_GLASS_A_TYPEA_START / LOOP / TYPEA_SELECT / TYPEB;
`PaperFlipbook_OpenToPlayer` (PF_TRICKEFFECT_FIRE_A, (0,0,16), scale 0.06, hidden), `NS_Glass` Niagara (0,0,-20), `Scale` scene with two SM_DrinkPlane number planes at (-7,0,9) / (7,0,9),
scale (0.13125,0.175,0.13125), roll 90 and `LabelWidget` (WB_GlassLabel 480x240 at (0,0,12), yaw 90, scale 0.105). The same idle bob as the bottle (1.95 s loop, random start 0..2,
rate 0.3..0.8, pitch * 8 on Scale).

- `NS_Glass` is the turning circle under a glass whose number the player sees (OpenToPlayer starts it, CloseFromPlayer ends it): Shape_Plane (1 m) at 0.21,
  up to 1.1 times that and back each 5 s, 1 radian a second clockwise from above, white x 2000 at an opacity of 0.7144, so it blooms. `DrawCircles`.
  On the screen its lines are full white, the thinnest too, because a small part of a pixel is enough. Ours is two pictures (`circle` in tools/make_battle.py):
  the lines, which turn, and the wide light, which does not. Their strengths are fitted to the three circles at 42.3 seconds of the first trailer on Steam: 0.35 to
  0.354 of white on average round the glass, ours 0.357 to 0.365; 18.6 to 19.8 % of the pixels over 0.8 of white, ours 19.1 to 20 %.
- Check's second glass opens in the same step as the one picked (GA_SkillEffect_SelectGlass_CheckGlassAlcohol: OpenToPlayer, then RandomOpen).
- Put (drink from Fam): `Timeline_0`, 0.3 s cubic 0 to 1, moves the actor in Y from handlerY - 20 to handlerY (slides 20 cm toward the player), SE PutGlass. `Timeline_1`, 0.5 s, scales NS_Glass's world scale 0 to 1 when opened to the player; `Timeline_2` 0.1 s reverses it.
- Hover: label scale 0.6 to 0.8, SE FocusGlass, sprite colour Default (0.8,0.8,0.8) or, for a negative drink, 3D3DDA (focused 6666FF); Focus Color FFEDED. `ShuffleBrightness` lerps the sprite colour from black.
- Pick: collision off, SE SelectGlass, flipbook Pick (0.375 s) then Selected loop (TYPEB) for the chosen glass, or hidden (`HideNow` / `HideAfterPick`: `AddActorLocalOffset(PendingHideOffset)` and hidden) for the others.
- Move to centre (`GA_MainGameState_SelectedGlassBoth`): after 0.1 s the first remaining glass whose `GetGlassLocationOffset` is not zero runs `Start Return Glass to Center(glass, offset)`, a timeline of `CurveFloat_GlassMoveToCenter`
  (0.3 s, cubic 0 to 1) setting `SetActorLocation(VLerp(handlerLocation, handlerLocation + offset, 1 - alpha))`: the glass slides from its slot (X +-26) to the handler's centre (0,-140,141) in 0.3 s. Then `Remain Glass.OpenToPlayer(false)` and the Cheer ability.

### LS_GlassShuffle (the shuffle, played by `GA_MainGameState_ShuffleDrinksOnBoard`)

A LevelSequence (28000 ticks at 24000 per second = 1.1667 s, displayed at 30 fps; its keys end at 0.867 s). The ability creates the player (`CreateLevelSequencePlayer`, bc 1433), binds the handler to tag `Root` and the glasses to `Left`, `Center`, `Right`, plays it and sends `Bacchus.Event.Shuffle.Start` (bc 2767 / 2893). After a 0.8 s wait (bc 1266) it calls `GlassPlacementHandler.Shuffle(false)`, which swaps the glasses' slots while they are lifted and crossed, sends `Bacchus.Event.Shuffle.End`, plays `DrinkData.PlayEffects(ToGlass)` on each glass on the board and ends (a separate branch, bc 1093, hands over to GA_MainGameState_SelectTrickCard). Bindings BP_Glass_L / _R / _C are spawnables of BP_Glass_C attached to the handler (`Actor0`, default transform (0,-140,141)); the transforms below are offsets (cm) from the handler:

| glass | X keys (seconds: value) | Y | Z keys |
|---|---|---|---|
| Left | 0.167: -26, 0.367: 0, 0.533: 3, 0.596: 0, 0.7: -26 | -1 constant | 0.167: 0, 0.367: 20, 0.533: 20, 0.596: 20, 0.7: 0 |
| Center | 0 constant | 0 | 0.167: 0, 0.367: 20, 0.658: 20, 0.762: 0 |
| Right | 0.167: 26, 0.367: 0, 0.533: -3, 0.762: 0, 0.867: 26 | 0.167: -0.5, 0.867: 0 | 0.167: 0, 0.367: 20, 0.762: 20, 0.867: 0 |

All keys are cubic (interp mode 2) with small tangents; rotations 0 and scales 1 throughout. So the glasses lift 20 cm, the outer two slide into the middle (and cross over by 3 cm), and settle back,
the left one first (done at 0.7 s), the centre at 0.762, the right at 0.867. Each glass also has a `ShuffleBrightness` double curve (property on BP_Glass): 1 at 0, 0 at 0.367 and 0.467, back to 1 at 1.167 (the sprites go dark while shuffled). An event track fires director functions at 0, 0.533, 0.7 and 0.7625 s (`PlaySE_ShuffleGlass`, `PlaySE_PutGlass`).

## 6. Femme's battle picture and the search-mode standing picture

- Battle: BP_BT0000, actor root (0,-200,0.1) yaw 90; `PlaneMovie` (engine Plane, MI_Fam_Movie) at (0,0,170) in the actor, rotation (0,-90,90), scale (2.816,1.584,5.28), i.e. a 281.6 x 158.4 cm movie plane centred (0,-200,170). Flipbook_Root (0,0,170) scale 0.075 holds the `PaperFlipbook_Front` / `_Back` sprites (hidden, yaw -90). The actor is hidden in search mode: `OnStartSearchMode` runs `SetActorHiddenInGame(true)` (bc 224) and `OnEndSearchMode` shows it again (bc 283) and re-inits the media player.
- Search mode: the standing picture is in the sublevel `LV_Sandbox_SearchMode_Fam` (`LevelStreamingDynamic_7` of `LV_Sandbox_MainGame`): a `BP_LookPlayerCamera_C` billboard (texture T_FAM_STAND1_I_TYPEA through BaseM_UnLitMasked_RemovePostProcess; plane relative (0,0,215.6) scale (2.22,4.312,0.001) in a parent at (6,2,114) / (1,1,2) under a root at (0,-244,-1) scale 0.5), a capsule collision (radius 60, half height 200, at (0,0,226), BlockAllDynamic: she is solid) and a `BP_SendEventVolume` box.
- The scripts that switch the standing picture off and on: hidden in `Search_CS_Search_BarDrink` (the toast / drink video shows the video Femme, so the standing one would be a second Femme; shown again at its end), `Battle_Win` (if she is in the room), `Search_Continue`, `EVENT_060_01` (shown again inside it after the lean-back), `EVENT_END07_01`, `EVENT_END08_00`;
  shown again by `EVENT_090_01` and `FamRoomDoor`. The intro (`CS_EVENT_000_00`) only spawns `BP_Event000_FamWave` at (100,-133,170) yaw -90 (an arm-only sheet that removes itself after four waves) and has no HideSubLevel / ShowSubLevel call. Nothing in the scripts shows the sublevel before EVENT_060, so
  in the game the standing picture should not be visible during the intro; if the console shows two Femmes there, check which drawn thing is the second one (the cooked bar, the wave sheet, or a standing picture added to the bar) rather than assuming the sublevel. Not verified in a running game.

## 7. UNKNOWN and not done

- The liquid's spring values; the eye animation durations (native `BCS_Board` / `BCS_BoardLiquidSettings`).
- Drawn by `title/src/game/battle.cpp` itself since this was written: the board's face, the eyes with their halos, the liquid (its colour by how full it is, its
  wave and its bubbles), the rule icons and the "no vomit" poster (RuleIcon_Left).
- Per-prop lighting is a guess (0.4); the cooked bar's lightmap values near the shelf were not sampled.
- The cook was not re-run; the bar still contains the shelf until `cook.py` gets the exclusion above.
