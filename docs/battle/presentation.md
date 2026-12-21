# Battle presentation spec (drinking match, level 1 / first match)

Scope: how the match looks and sounds in the PC game, for a 640x480 (4:3) original-XBox rebuild that renders the bar in 3D. Rules/logic live in `rules.md`. The data comes from the shipped assets (CUE4Parse exporter + chobi scripts); inferred and unconfirmed points are marked where they appear.

Conventions
- UE units are cm. Camera looks toward -Y. X = lateral, Y = depth, Z = up. glTF metres = (X, Z, Y)/100 (as used by the rest of the repo).
- UI is authored on a 1920x1080 canvas. On 16:9 PC the full width is shown; on 4:3 the centre 1440x1080 is shown, so widgets anchored right (anchor x=1) or left (x=0) are pulled in by 240 units each side.
- Widget JSON: `assets/battle_json/ui/*.json` (25 files, listed at the end). Textures: `assets/ui_tex/battle/{glass,hud,fam,famflip}/`. All of those are gitignored.
- Sources: `Battle_CS_Battle_*.chobi`, out of version 1.0.1 (battle scripts, Japanese comments), the GA_MainGameState_* bytecode, level `LV_Sandbox_MainGame_GamePlay`, `assets/dumps/match.json` (live UE4SS dump), `assets/reference/match_ui_16x9.jpg` (screenshot of the HUD, late-game Hell mode, so values differ from level 1).

## 0. Level-1 data

| Item | Value | Source |
|---|---|---|
| Rounds | 3 (Fam alcohol max 6 / 12 / 18), FamTableLevel 0 | DA_GameLevel_01 |
| Player / Fam AlcoholMax | 13 each (initial data) | Data_Initialize_Player / _Fam |
| Fam level-up threshold | 4 | Data_Initialize_Fam |
| Deck | DA_DeckTemplate00: 3 strong + 3 weak drinks, Rate 60 | dj/DA_DeckTemplate00 |
| First drink | DA_Drink_0010: ID 10, Alcohol 1, TP 1, icon T_BOTTLE_I_00_Hellmouth_010 | dj/DA_Drink_0010 |
| BGM by alcohol | MinAlcohol 0 -> bgm020-1, 7 -> bgm020-2, 14 -> bgm020-4 | DA_GameLevel_01 `BattleBGMByAlcohol` |
| Search BGM | bgm070 | DA_GameLevel_01 |

## 1. Cameras and post-processing

### Seated base
- Player pawn BP_Drinker_Player (BP_PL0000) at (0,-20,170) yaw -90, with a GameplayCamera using `CA_PlayerCamera`.
- Camera rig `CR_FirstPerson_MainGame` (GameplayCameras ArrayCameraNode, in this order): Filmback (sensor 24x13.5 mm, constrain aspect ratio), AttachToPlayerPawn (rotation), Offset_2 translation (0,50,10) world, Offset_0 (interface offset, world; WatchBoard drives it), Offset_1 (variable set by `@SetCameraOffset`; camera-local X forward / Y right / Z up), FieldOfView 60.
- Resulting eye is approximately (0,30,180)+offsets. A chobi comment says the camera sits at (0,0,186). Which is exact isn't known (they differ by 30 cm in Y and 6 cm in Z). Use `assets/reference/looking_around_16x9.jpg` as the visual check. Seated talk camera elsewhere in the repo (STOOL_EYE) is glTF (0,1.86,0).
- FOV 60 with a 24x13.5 filmback and constrained aspect: it isn't confirmed whether 60 is horizontal or vertical. If the 16:9 value is horizontal, at 4:3 pick the horizontal FOV that keeps the vertical coverage identical to 16:9 (hFOV60 at 16:9 gives a vertical of ~36 deg; at 4:3 use ~ 2*atan(tan(18deg)*4/3) = ~46.5 deg horizontal). If the rig turns out to be vertical-FOV, use 60 vertical directly. Compare with the screenshots.
- Rigs: `CR_FirstPerson_MainGame_Near` and `_Far`: SmoothBlend 0.5 s; translation overrides read as zero. `_WatchBoard` = main rig with TranslationOffset (100,0,0) and PopBlend in/out; used by game camera mode tag `Bacchus.MainGame.Camera.Mode.WatchBoard` (cheers, judge). `_Far_BeforeStart` (before battle start): override translation (0,0,15) plus a rotation override (value not extracted).

### Per-action camera moves (chobi `@SetCameraOffset` etc.)
| Moment | Command | Detail |
|---|---|---|
| Choosing a glass | `@SetCameraOffset {X=20,Y=0,Z=-20} Duration=0.5`, `@SetVignette 0.7` | comment: 1.25 looked too heavy |
| Glass picked | `@Wait 0.05`, `@SetCameraOffset {0,0,0} Duration=0.2`, `@ResetVignette 0.3` | |
| Choosing a trick card | `@SetCameraOffset {X=20,Y=0,Z=0} 0.5`, `@SetVignette 0.7`, wait 0.5 | end: `@ResetVignette 0.3` + offset zero 0.2 |
| Judge (score settles) | `@RadialBlur 0.8 In=0.05 Duration=0.35` | camera shake was removed |
| Battle start | `@SetDepthOfField MainGameFam Fstop=0.45` | DOF focus is on Femme's plane group |

### Post process volume (live dump `assets/dumps/match.json`)
The running game loads the `LV_Sandbox_MainGame_Light_*_Backup` levels. Switched on in their volume: bloom 0.2, auto exposure bias 1 with min/max brightness 5 (EV100, so the exposure is 2 / 2^5 = 1/16), the film shoulder at its default. The volume also holds vignette 0.8, saturation 0.4, contrast 0.9 and gamma 0.8, but their `bOverride_` flags are off, so Unreal's defaults count (vignette 0.4, nothing graded). Drunk effect post process: see 1.1.

### 1.1 Drunk effect post process

Assets: `M_PostProcess_Drunk`, `MI_PostProcess_Drunk_00..04`. Code: title/src/graphics/drunk.cpp.

Who sets the level (bytecode of `GA_MainGame_UpdateDrunkEffect` and `BP_DrunkEffectPostProcess`, assets/ui_json/toast/): the ability spawns the actor when a match starts (level 0) and binds `OnUpdateAlcohol` of `Player.DrinkerStatus`; on each update `GetAlcoholPercent()` (alcohol / maximum) `> 0.6` gives `LevelUp(2)`, else `> 0.2` `LevelUp(1)`, else `LevelUp(0)`. `LevelUp(n)` swaps the post-process blendable (weight 1) to `MI_PostProcess_Drunk_0n` at once (no blend). A fresh actor has WaveIntensity and MaskOpacity 0 until the first `LevelUp`. Scripts: `CS_Battle_Lose`, `CS_Battle_Draw`, `CS_EVENT_END06_00` level 3 (2 under the black afterwards; END06 sets 0 and off in the comic); `CS_EVENT_020_00` 3, then 4 at Femme's punch (0.625 s after Win.A starts); `CS_EVENT_000_01` (the first toast) spawns its own actor, off until the drink, enabled at the drinking sound, level 3 0.3 s later. The console variable `Bacchus.Debug.DisableDrunkEffect` turns it off.

| Level | BrightScale | Speed X = Y | WaveIntensity | VignetteColor alpha | FullScreenAmount |
|---|---|---|---|---|---|
| 0 | 1.12 | -0.10 | 0.03 | 0 | 0 |
| 1 | 1.18 | -0.13 | 0.08 | 0.5 | 0 |
| 2 | 1.27 | -0.16 | 0.12 | 0.5 (default) | 0 |
| 3 | 1.27 | -0.20 | 0.01 | 0.5 | 1 |
| 4 | 1.27 | -0.20 | 0.12 | 0.5 | 1 |

The material's expression graph is cooked and unreadable. What can be read: its parameters (defaults MaskOpacity 0.5, BreathingSpeed 0.4, MaskMaxSize 0.9, MaskMinSize 0.7, WaveIntensity 0.01, Dark Enable/Add 0, Noise Add 0), its textures (`T_WaterNormal` 128 x 128, `T_DrunkPostProcessMask` 3840 x 2160, `bb3894f3e9c831c2` 1920 x 1080 black with an alpha vignette, `T2D_ColorNoise`) and its functions (ScreenPosition, Sine_Remapped, ExponentialDensity x2, RadialGradientExponential). Inferred (drunk.cpp marks each): the screen is refracted by the scrolling water normal times WaveIntensity through the mask; the mask is scaled about the middle between MaskMinSize and MaskMaxSize by Sine_Remapped(time x 0.4); BrightScale multiplies where the effect shows; the vignette colour darkens by its alpha through the mask; FullScreenAmount lifts the effect's area to the whole screen. `bb3894f3e9c831c2` and the noise array go with parameters (Dark Enable, Noise Add) that no level sets, so they are not drawn. How it is drawn here: the bar alone (drawn a second time into a 256 x 192 target, every 4th frame while the camera moves, else once a second) shown by a 32 x 24 grid whose texture coordinates are moved by T_WaterNormal x WaveIntensity x 2 (tiled 0.7 across, scrolled by Speed X/Y), blended in by the breathing mask, between the scene and Femme/the glasses/the hands; BrightScale as a brightening through the same area; the mask's own darkness at a quarter of the VignetteColor alpha (the bar's post vignette already darkens the rim). Tiling, bend, blend gain and darkness are tuned by eye against assets/reference/match_ui_16x9.jpg.

## 2. 3D board objects

All of these are in the bar, not the HUD.

World placement (LV_Sandbox_MainGame_GamePlay):
| Actor | Root (cm) | Notes |
|---|---|---|
| BP_DrinkBoard (chain shelf with bottles) | (0,-140,155) | board mesh +Z150; bottle slots Point00/01/02 at X -15/0/+15 |
| BP_DrinkPlacementHandler | (0,-140,120.142) | PlaceOffset (20,0,0) |
| BP_GrassPlacementHandler (glass handler) | (0,-140,141) | SpawnLocationOffset (26,0,0): glasses at X -26, 0, +26 |
| BP_Board (score board) | (71.06,-170.88,170) yaw 35 | the intoxication gauges |
| Femme billboard (BP_BT0000) | actor (0,-200,0.1) yaw 90; plane local (0,0,170) rot (0,-90,90) scale (2.816,1.584,5.28) | 281.6x158.4 cm (16:9), centre (0,-200,170), spans X +-140.8, Z 90.8..249.2 |

### 2.1 Intoxication gauges = BP_Board (scoreboard)
Not a 2D HUD. Components: BoardMesh SM_Board01 (MI_SRS_ScoreBoard), two tubes SM_BoardTube01 at X -20 / +20 (MI_SRS_ScoreBoardTube), liquid meshes SM_BoardLiquid_Wave at (-20,1,-19.5) (MI_BoardLiquid_Fam) and (+20,1,-19.5) (MI_BoardLiquid_Player), bubble Niagara NS_BoardLiquidBubbles left/right, three eye spheres at (0,8,29)/(-3,4,26)/(3,4,26) with halo planes (scale 16), RuleIcon_Left/Right planes, widget (DrawSize 512x512). Timelines: Player, Bartender, Update Eye Mesh, Rotate, Show, Shake. Functions: Start/End Face To Camera, Start Watch Glass/Drink Focus, ShakeBoard, ToFront/ToBack, TiltBoard (also used to tilt on overkill and Reset after win).
- Liquid fill level, colours, eye behaviour: material params of MI_BoardLiquid_* not extracted. (Fam = left tube, player = right tube.)
- Board face widget `WB_MainGame_Board` (WidgetSwitcher, Score page): two `WB_MainGame_Board_Score` columns "FEMME" (SYS_05BTN_BOARD_000) and "YOU" (SYS_05BTN_BOARD_010), each SizeBox 150 wide, divider image `Bacchus_GUI_09_BOARDlayout_02_shikiri` 10x335, spacers 10 and 30. Each column: name Font_Heading 27 (padding T11 B3); current score Amarante-Regular 112.5 (padding T/B -15); underline image `..._line_Dup_0` 143.5x17; MAX value Amarante 67.5. Screenshot reads "20/193" and "118/250" (score / max).
- Back face `WB_MainGame_Board_Back` (bDrawAtDesiredSize, component scale 0.046875, yaw -90, offset Y -2) shows `WB_MainGame_Board_Drink`: SizeBox 664x604, bottle image 440x440 (1500x1500 source), `line_alcohol` 308x36 rotated 180, name Font_Main 63 colour (1,1,0.83), bonus "+5" colour (0,1,0.305) size 67.5.

### 2.2 Bottles (BP_Drink / BP_DrinkBoard)
- Up to 3 bottles in slots at X -15/0/+15 on the chain shelf; each is a plane (SM_DrinkPlane scale 0.6 rot R90) textured with the bottle icon (e.g. T_BOTTLE_I_00_Hellmouth_010, 1500x1500). Numbers (alcohol) hang under them (see screenshot: "5 5 1").
- Special bottle appearance plays SE SpecialBottleApper (1.73 s), set in BP_DrinkBoard.
- Dialogue above the bottles ("This one?") comes from the Bottle_* scripts (CS_Battle_Bottle_Wait_Select/Confirm/Cancel).
- Bottle flipbook/glow materials haven't been examined.

### 2.3 Glasses (BP_Glass, PF_GLASS_A_* flipbooks)
Glass actor components: PaperFlipbook_Glass (scale 0.025, location (0,0,-10), material MI_SpriteMaterialMask, PixelsPerUnrealUnit 1, so the 1200 px source = 30 cm quad; opaque art about 392x555 px = 9.8x13.9 cm), PaperFlipbook_OpenToPlayer (PF_TRICKEFFECT_FIRE_A, scale 0.06, loc (0,0,16)), NS_Glass (0,0,-20), two SM_DrinkPlane0/1 quads (T2DArray animated material, loc (-7,0,9), scale (0.131,0.175,0.131) rot R90) for the liquid, WB_GlassLabel widget (DrawSize 480x240). Idle bob: timeline 1.95 s looping (pitch curve + vector curve) producing +-10 cm Y wobble in the live dump (Y -150..-130). Other timelines: 0.3 s, 0.5 s, 0.1 s (hover scale 0.6-0.8, pick, hide).

All flipbooks 24 fps, 1200x1200 source frames (exported 27 sprites to `assets/ui_tex/battle/glass/`):
| Flipbook | Frames | Sequence (each sprite id held n frames) | Duration |
|---|---|---|---|
| PF_GLASS_A_TYPEA_START | 28 | A_START 0001x2, 0003x2, 0005x3, 0008x3, 0011x3, 0014x3, then A_LOOP 0001x3, 0004x3, 0007x3, 0010x3 | 1.167 s |
| PF_GLASS_A_TYPEA_LOOP | 12 | LOOP 0001, 0004, 0007, 0010 each x3 | 0.5 s (loops) |
| PF_GLASS_A_TYPEA_SELECT | 9 | 0001..0009 | 0.375 s |
| PF_GLASS_A_TYPEB | 24 | 0001..0022 step 3, each x3 | 1.0 s |

Files: `T_GLASS_A_TYPEA_START_{0001,0003,0005,0008,0011,0014}`, `T_GLASS_A_TYPEA_LOOP_{0001,0004,0007,0010}`, `T_GLASS_A_TYPEA_SELECT_{0001..0009}`, `T_GLASS_A_TYPEB_{0001,0004,...,0022}`. Glass art is a pink shot glass. Per-glass tint comes from `Change Color(LinearColor)` (value supplied by the caller, not known). The glass label widget shows the lie text / numbers when relevant (`Update Text V2`).

Glass count at level 1 isn't confirmed. Live dump shows 3 glasses and 3 bottles at X -26/0/+26; the chobi comment in one script mentions "remaining 5"; deck template is 3 strong + 3 weak. Treat 3 visible glasses as the base and check `rules.md`.

### 2.4 Glass states (in turn order)
1. ShuffleDrinksOnBoard: Femme plays SHUFFLE (DA_FamAnim_Shuffle_A_00 = T_FAM_SHUFFLE_A_TYPEB.mp4, 0.958 s) or Idle; glasses appear with `Play Put Glass From Fam` + SE PutGlass (0.5 s) per glass; flipbook TYPEA_START then TYPEA_LOOP; drink effect "DrinkEffect ToGlass"; script waits 0.8 s.
2. SelectGlassPlayer: hover = bob + scale 0.6->0.8 + SE FocusGlass (0.338 s); click = SE SelectGlass (0.338 s) and TYPEA_SELECT flipbook (0.375 s); camera offset in / vignette 0.7 (section 1); guide "Choose" appears (section 3). Wait 0.5 s after pick.
3. SelectGlassBartender: Femme picks (delay 0.5 s), same select flipbook.
4. SelectedGlassBoth: delay 0.1 s, Turn.End event, glasses move together via SetActorLocation + timeline toward the centre for cheers.
5. Unpicked glasses are removed / hidden (HideAfterPick, RemoveAllGlasses on win/lose/draw).

## 3. HUD (WB_MainGame, 1920x1080 canvas)

Canvas children (anchor, offsets, size):
| Widget | Anchor | Offset | Notes |
|---|---|---|---|
| WB_Coin | (0,0.5) | (-32,-150) autosize | Collapsed by default; shown by `@ShowCoin`; coin count ("908" in screenshot) |
| WB_Common_OperateGuide | (0,1) | (60,-40) align (0,1) | Collapsed by default; key guides (ESC etc.) |
| WB_MainGame_RountTurnCount | (1,0) | (-50,180) autosize | render scale 0.5, pivot (-1,0) |
| WB_MainGame_CurrentFamRule | (0,0) | (50,187) autosize | render scale 0.5, pivot (0,0) |
| GameMenuOpenButton | (0,0) | L40 T30 R125 B50 (125x50) | menu button with ESC key icon |
| WB_MainGame_SelectGlassGuide | (0.5,1) | L0 T-80 R670 B90, align (0.5,1) (670x90) | HitTestInvisible |
| WB_MainGame_StatusCheckButton / HandCheckButton | (1,0) | L80 T615 align (1,0.5) autosize | labels "View Status" (SYS_05BTN_ING_090) and "View Hand"; Phase GlassSelect; opens StatusCheck / HandCheck |
| WB_MainGame_DrinkDeckBonus | (0.5,0.5) | T150 align (0.5,0) autosize | "Challenge Bonus" panel |
| WB_MainGame_DrinkResult | full | | after cheers |
| WB_OverkillBonus | | | "Overkill Bonus" (SYS_05BTN_ING_070) banner on overkill win; tree not parsed |

### 3.1 Round / turn banner (`WB_MainGame_RountTurnCount`, top right)
Image DialogueBox_Obi_White 1000x69. HBox: "Level {0}" (SYS_05BTN_TURN_000), padding R40, "Round {0}" (SYS_05BTN_TURN_010), Font_Heading 31.5, black text; help button (WB_Guide_Button, HelpKind Round, scale 1.4, padding R40). Second overlay "TURN" (SYS_05BTN_TURN_020) Font_Heading 48 plus count text size 48 (padding L150), overlay padding L-50 T100.
Anim: In 0.1 s (overlays slide X 400->0); Out 0.25 s (X 0->500 by 0.2 s, fade 1->0 over 0.25 s); RoundUp 0.2 s (turn count scale 1->3 at 0.05 s, ->1 at 0.2 s).
(Level labels in the screenshot differ because it is Hell-mode.)

### 3.2 Femme's rule banner (`WB_MainGame_CurrentFamRule`, top-left under the menu)
Label "Femme's Deception" (SYS_05BTN_ING_060), colour grey 0.8; bar image DialogueBox_Obi_White 1000x69 tinted (1,0,0.102); rule description line below (e.g. "Limit"). Anim: In 0.1 s slides X -400->0; Out 0.25 s (slide to -500 by 0.2 s with fade). Shown only when a rule is active (not at level 1 in normal circumstances; visible in the screenshot due to Hell mode).

### 3.3 "Choose" guide (`WB_MainGame_SelectGlassGuide`, bottom centre)
Overlay opacity 0; Image_Plate 670x90 (`Bacchus_GUI_01_DaialogueBASE-01_DialogueBox`, 1970x660 source, 9-slice margin L/R 0.055, T/B 0.025) + TextBlock "Choose" (SYS_BATTLE_GRASSCHOSEN) Font_Main 28 centred, padding bottom 4. Anim: In 0.15 s opacity 0->1, Out 0.15 s 1->0. Shown during SelectGlassPlayer.

### 3.4 Status / hand buttons (`WB_MainGame_StatusCheckButton`, `HandCheckButton`, right edge)
SizeBox 440x86; backplate `T_StatusCheckButton_Fill` tinted black alpha 0.55; button images `title03_Button_Normal_`, `_Hovered_`, `_Pressed_` (725x142 source); label Font_Main 26, padding R40 B4. Two buttons stacked on the right ("View Hand", "Lock In" in the screenshot belongs to the card phase).

### 3.5 Challenge Bonus panel (`WB_MainGame_DrinkDeckBonus`, shown in PlayDrinkToBoard)
Panel image `daialgue_0316` (1968x468 source, drawn 984x234); header `..._Fam_Obi` 570x38 with Font_Heading 22.5 (Y scale 0.85) "Challenge Bonus" (SYS_05BTN_ING_010); rows Base Score / Type Bonus / House Special (Font_Main); coin icon `..._coin_back` 80x80 with "+28" Font_Main 36; help button scale 0.8 (HelpKind DrinkDeck). Anim: FadeIn 0.2 s (opacity 0->1, slide Y 50->0), FadeOut 0.3 s.

### 3.6 Drink result (`WB_MainGame_DrinkResult`, after cheers, before drinking)
Fam block anchored bottom-left (0,1), Player block anchored bottom-right (1,1); each holds two 480x480 bottle-icon SizeBoxes (translated +-200 / +-800) and two number widgets (scale 0.6, translate Y -50). Anim: FadeIn, FadeIn_Fam, FadeIn_Player 0.1 s slide X 100->0. Numbers (`WB_MainGame_DrinkResult_Number`): digits `N2_{-,0..9}_Number_blackborder`, each cell 114.5x165, FadeIn 0.2 s (opacity 0 until 0.1 s, 1 by 0.2 s). Digit sources: N2_- 232x332, 0 232x332, 1 136x328, 2 208x344, 3 192x348, 4 216x324 (others similar).

### 3.7 Other exported widgets
`WB_MainGame_{StatusCheck, HandCheck, SelectSkillCard, SelectSkillItem, SelectSkillItem_Hover, DrawCard, SkillCard, SkillCard_Draw, BeforeStart, BeforeStart_V2, Rope, Board_Score, Board_Drink, Board_Back, Board}`. Card hand: bottom corners in the screenshot (player hands) with "View Hand" button. Card UI appears only if a trick card or skill item is available; by that condition the first level-1 match shows none apart from the draw tutorial (not confirmed).

### 3.8 Fonts and text
Font_Main, Font_Heading (composite fonts), Amarante-Regular (scores), promptfont (key glyphs). Exports are in `assets/fonts` / `assets/ui_json`. Text colours: white on dark boxes, black on white obi, green (0,1,0.305) for bonuses, cream (1,1,0.83) for drink names.

## 4. Player hand animations (T2DArray_Player_*)
Sprite hand animations shown full-screen under the HUD via WB_PlayerAnimation (T2DArray textures + BCS_TextureArrayFrameMap; material BaseM_T2DArrayAnimation). Frame rate not determined; the other flipbooks run at 24 fps.
- WaitCheer: used during SelectGlassPlayer (slice count not read).
- Cheer: 24 frames -> 7 slices, frame map [0,0,0,1,1,1,2,2,2,3,3,4,4,5,5,5,6x8].
- Drink: 35 frames -> 12 slices, frame map [0,0,1,1,1,2,2,2,3x4,4x3,5x3,6x3,7x3,8x3,9x3,10,10,11,11,11].
Slice textures not exported.

## 5. Femme (movies and flipbooks)

Femme is a 16:9 plane (281.6x158.4 cm) at (0,-200,170) playing a media player texture (MI_Fam_Movie) or a front+back paper flipbook for puke/win/result. Media players ignore time dilation. Chooser `CT_MovieSource_Fam_V3` keys: AlcoholCurrent (Fam), CurrentGameLevel, bIsMultipleOfTenRound, CurrentPhase. Level-1 rows only (higher levels switch to *_B_*/*_C_* variants):

| Tag (BCS) | Level-1 asset | Medium | Length | Notes |
|---|---|---|---|---|
| Idle, Fam alcohol 0..8 | DA_FamAnim_Idle_A_00 | T_FAM_STANDBY_A_TYPEA_01.mp4 | 2.0 s loop | |
| Idle, Fam alcohol >= 9 | DA_FamAnim_Idle_A_02 | T_FAM_STANDBY_A_TYPEA_03.mp4 | 2.0 s loop | (row CurrentPhase 1) |
| Idle.* (expressions) | DA_FamAnim_STANDBY_A_TYPEA_01..15, MABATAKI | same folder | 2.0 s loops | used by scripts for emotes |
| Haggard idle (after win/draw) | DA_FamAnim_Idle_A_03 = STANDBY_A_TYPEA_04 | 2.0 s loop | |
| Cheers | DA_FamAnim_Cheer_A_00 | T_FAM_CHEERS_A_TYPEA.mp4 | 1.0 s | also `Cheers.1frame` = T_FAM_CHEERS_A_TYPEA_Still |
| Drink.Weak | DA_FamAnim_Drink_Weak_A_00 | T_FAM_DRINK_A_TYPEA_01.mp4 | 3.29 s | has script CS_FamAnim_Drink_Weak_A_00 |
| Drink.Strong | DA_FamAnim_Drink_Strong_A_00 | T_FAM_DRINK_A_TYPEA_02.mp4 | 3.58 s | has RunEventScript + CS_FamAnim_Drink_Strong_A_00 |
| Result.Strong | DA_FamAnim_Result_A_00 | T_FAM_RESULT_A_TYPEA_02.mp4 | 0.54 s, loops | |
| Result.Weak | DA_FamAnim_Result_B_01 | flipbook FP_FAM_RESULT_A_TYPEB_01 FRONT+BACK, default fps 15, looping | 20 frames | sprites 0001 (frames 0..8), 0010 (9..11), 0013 (12..14), 0001 (15..19) |
| Puke (win) | DA_FamAnim_Puke_00 | flipbook PF_FAM_PUKE_A_01 FRONT+BACK, 24 fps, no loop, +5 cm Z offset | 33 frames = 1.375 s | sprites 0001x3, 0004x3, 0007x3, 0010x4, 0014x5, 0019x3, 0022x3, 0025x3, 0028x6 |
| Puke overkill | DA_FamAnim_Puke_03 | T_FAM_PUKE_A_04.mp4 | 4.958 s | overkill only (Fam alcohol >= max+10); not level-1 normal play |
| Suggest / Suggest.Yes | DA_FamAnim_Suggest_A_00 / _Yes_A_00 | T_FAM_SUGGEST_A_TYPEA.mp4 (0.583 s, reopen on replay) / T_FAM_YES_A_TYPEA.mp4 (0.333 s) | rule-change proposal |
| Shuffle | DA_FamAnim_Shuffle_A_00 | T_FAM_SHUFFLE_A_TYPEB.mp4 | 0.958 s | |
| Win.A | DA_FamAnim_Win_00 | flipbook PF_FAM_WIN_A_TYPEA FRONT+BACK, 24 fps, 32 frames | 1.33 s | script CS_FamAnim_Win_00; sprites 0001 x16, 0017, 0018 x2, 0020 x13 |
| Win.B (used on LOSE) | DA_FamAnim_Win_01 | T_FAM_WIN_A_TYPEB.mp4 | 0.5 s, loops | |
| Bow | DA_FamAnim_Bow_A_01 | T_FAM_BOW_A.mp4 | 1.417 s | (not in the traced level-1 battle path) |

All mp4: H.264 2560x1440 yuv420p, 24 fps, AAC 48 kHz stereo (voice is baked into some, e.g. the Drink clips; chobi also plays separate voice assets). Exported sizes (`assets/ui_tex/battle/fam/`): BOW 1.34 MB, CHEERS 0.87, DRINK_01 1.67, DRINK_02 3.00, PUKE_A_04 5.67, RESULT_A_TYPEA_02 0.66, SHUFFLE 0.39, STANDBY_01 1.17, STANDBY_03 1.17, STANDBY_04 1.18, STANDBY_MABATAKI 1.22, SUGGEST 0.71, WIN_B 0.60, YES 0.51 (total 19.7 MB). Level-1 essential subset (Idle_01/03, Cheers, Drink_01/02, Result_A, Suggest, Yes, Shuffle, WIN_B, STANDBY_04) = about 11.5 MB at 2560x1440; reencode for XBox (640x360 or 512x288).
Flipbook frames exported to `assets/ui_tex/battle/famflip/` (24 textures, 1920x1080 DXT5, 3.3 MB as PNG): `T_FAM_PUKE_A_01_{FRONT,BACK}_{0001,0004,0007,0010,0014,0019,0022,0025,0028}`, `T_FAM_RESULT_A_TYPEB_01_{FRONT,BACK}_{0001,0010,0013}`. The Win.A flipbook sprites aren't exported. FRONT/BACK are two layered planes (back drawn behind the glasses/board, front in front); the back/front split rule isn't confirmed.

State to animation map (level 1):
- Start: Idle (A_00). Shuffle: Shuffle clip, then Idle. Cheers: Cheers clip; the actual drinking starts when Femme's cheers VOICE clip finishes (mod README). Drink: Drink.Strong if the bottle is strong (alcohol >= ~5 per chobi) else Drink.Weak; then Result.Strong/Weak loop while the score judges; back to Idle.
- Win: Puke flipbook (preloaded), NS_Firefly_Fam spawned at (-80,-250,100) after 0.96 s (FamTableLevel < 2), then haggard idle.
- Lose: Win.B loop. Draw: Puke + haggard.

### Femme voice (per state, from the chobi scripts)
Voice assets under `/Game/Bacchus/Audio/Voice`. Cheers (CS_Battle_Cheers) random pick by CurrentPhase: phase <= 1: BATTLE_CHEERS_PHASE000_000..040; <= 3: PHASE020_000..050; == 4: PHASE040_000..050; FamDefeatSealedOnCheer: PHASE999_000. Drinks: Drink_High (bottle alcohol >= 5) / Drink_Low (<= 1) random lines `BATTLE_D-HIGH_PHASE000_*` / `D-LOW` (PHASE000 for phase <= 3, PHASE040 for 4). Glass choose: turn 1 `BATTLE_B-CHOICE_PHASE000_000` ("first glass" line), later turns random 010..050. Bottle choose / confirm / cancel: `BATTLE_B-CHOICE`, `B-CONFIRM`, `B-CANCEL` (PHASE000/020/040). Win: `BATTLE_WIN_PHASE000_000/010/020` at phase 0, `PHASE010_000/020/040` phase <= 3, `PHASE040_000/010` phase 4 (level 1 uses phase 0). Lose: EVE_021/022/023 by RemainLife. Draw: `BATTLE_DRAW_000..040`. Durations/sizes of these clips haven't been read; that affects lip-sync-free timing only, since Femme is a looping video.

## 6. Sound

### BGM (SC_BGM, all loop, 48 kHz stereo)
| Asset | Samples | Length | PCM16 size | Use |
|---|---|---|---|---|
| bgm020-1 | 4,608,000 | 96.0 s | 17.6 MB | level-1 base, Fam/Player alcohol 0..6 |
| bgm020-2 | 4,608,000 | 96.0 s | 17.6 MB | alcohol >= 7 |
| bgm020-4 | 4,608,000 | 96.0 s | 17.6 MB | alcohol >= 14 |
| bgm130 | 5,214,316 | 108.6 s | 19.9 MB | win |
| bgm150_2 | 2,924,308 | 60.9 s | 11.2 MB | lose / game over |
| bgm010 | 5,760,000 | 120 s | | title/other, not battle |
| bgm070 | 5,026,910 | 104.7 s | | search (after the match) |
The three bgm020 variants are identical length, so they are time-synced versions of one arrangement (a crossfade switch is inferred from that). The switch is done in C++ `BCS_*`, not in Blueprint/chobi; which drinker's alcohol picks the tier, and the fade time, aren't known. ADPCM on XBox: about 3.5:1, so about 5 MB each. Win/lose scripts: `@SetBGMVolume 0 0.3` first, then bgm130 FadeIn 1 (vol 1 over 1 s) / bgm150_2 FadeIn 1.5; fade out 1 to 3 s at the end.

### Jingles and SEs (48 kHz stereo; length, PCM16 KB)
| Asset | Used for | Length | KB |
|---|---|---|---|
| SwitchPhase | on each game phase start (AudioDirector; 0.2 s delay variant; skipped in event scenes) | 1.83 s | 342 |
| PutGlass | each glass placed in ShuffleDrinksOnBoard | 0.50 s | 93 |
| BottleChange | cycling bottle selection (PlayDrinkToBoard) | 0.375 s | 70 |
| SpecialBottleApper | special bottle appears (BP_DrinkBoard) | 1.73 s | 324 |
| JudgeBottleSlotin | bottle slots into judge (Judge_Start) | 0.92 s | 173 |
| FocusGlass | glass hover (BP_Glass) | 0.34 s | 63 |
| SelectGlass | glass pick (BP_Glass) | 0.34 s | 63 |
| CheersReaction | on cheers (GA_MainGameState_Cheer) | 1.29 s | 242 |
| Drinking | played twice, 0.3 s apart, during the drink | 0.40 s | 74 |
| DrinkingReaction | drink reaction | 2.5 s | 468 |
| PaperPuke / LEVEL4_OVERKILL_PUKE_SE | puke SE / overkill | 3.43 s / 5.5 s | 643 / 1031 |
| Blackout | lose fade | 1.79 s | 336 |
| me002 | win jingle (also puke) | 3.84 s | 720 |
| me004 | lose / draw jingle | 4.80 s | 900 |
| me008 | retry jingle | 4.91 s | 920 |
| FemmeTrick_{Bottle,Rule,Card,Combo1,Combo2} | Femme trick intros | 1.09-1.2 s | about 210 each |
Level-1 SE set about 5.4 MB PCM16 (about 1.5 MB as XBox ADPCM). No pour/shuffle loop SE is known beyond PutGlass; the pour sound may be inside the Fam Drink mp4 audio and the glass flipbooks (not confirmed).

## 7. Turn flow with presentation timings (level 1)

All times from chobi/GA bytecode delays.
1. Start (CS_Battle_Start): Fam Idle, `@SetDepthOfField MainGameFam 0.45`, ShowBoard, fade-in, apply start bonus. Camera `_Far_BeforeStart` then SmoothBlend 0.5 s to main. BeforeStart widget (V2) shown (sound SwitchPhase).
2. PlayDrinkToBoard: WB_MainGame_DrinkDeckBonus fades in (0.2 s); a hand-pointer widget (WB_Choise) picks a bottle; SE BottleChange; bottle scripts Bottle_Wait_Select / Confirm / Cancel; delays 0.61, 0.5, 0.4 s.
3. ShuffleDrinksOnBoard: Femme Shuffle clip (0.96 s); glasses placed with PutGlass; wait 0.8 s.
4. SelectGlassPlayer: WaitCheer hand animation; "Choose" guide; Glass_Wait_Select (camera in, vignette 0.7, voice); pick -> Glass_Selected; wait 0.5 s.
5. SelectGlassBartender: Femme picks, 0.5 s.
6. SelectedGlassBoth: 0.1 s, glasses slide together.
7. Cheer: camera mode WatchBoard (+100 X); Fam Cheers clip (1.0 s) + player Cheer hand (24 frames); SE CheersReaction; WB_MainGame_DrinkResult fades in; CS_Battle_Cheers voice; Drinking SE x2 (0.3 s apart); player Drink hand animation (35 frames); Fam Drink.Weak/Strong clip (3.3/3.6 s); Result.Weak/Strong; 1.5 s delay; CS_Battle_Judge_Start (WatchBoard camera, radial blur 0.8, board gauges update and shake; `WaitNegaPulse` up to 6.0 s; delays 0.22/1.0/0.1/0.5).
8. Next turn: RoundTurnCount RoundUp anim (turn number pops 1->3->1 in 0.2 s), loop to PlayDrinkToBoard.

## 8. End-of-match presentations (CS_Battle_Win / Lose / Draw / GameOver)

Win (player wins, e.g. first match): RemoveAllGlasses; BGM vol 0 over 0.3 s; me002; `@PlayFamAnim Puke` (preloaded); wait 0.96 s; spawn NS_Firefly_Fam at (-80,-250,100) (FamTableLevel < 2; centre (0,-170,120) for level >= 2); AddCoinBattleWin; bgm130 FadeIn 1; win voice (WIN_PHASE000_000/010/020); FadeOut 0.2 s; haggard idle STANDBY_A_TYPEA_04; greeting BAR_F_START000; FadeIn 0.2 s; wait 1 s; FadeOut 1 s; BGM vol 0 over 3 s; HideCoin / HideOverkillBonus; wait 2 s; TiltBoard Reset; ShowLevelUp (growth screen); StartSearchMode; StopBGM 1 s; greeting BAR_F_START010; ShowBlackBelt "SYS_BAR_SEARCHSTART".
Overkill (Fam alcohol >= max+10): TiltBoard, ShowOverkillBonus "Overkill Bonus", special puke mp4 (T_FAM_PUKE_A_04, 4.958 s; voice WIN_PHASE010_010/030 with 3.35 s silent lead; effect after 4.5 s); level 4 uses T_FAM_PUKE_A_06 (5.5 s) plus LEVEL4_OVERKILL_PUKE_SE.
Lose: RemoveAllGlasses; BGM 0 over 0.3 s; me004; EnableDrunkEffect level 3; Fam Win.B loop; voice EVE_021/022/023 by RemainLife; bgm150_2 FadeIn 1.5; Blackout SE; BGM 0 over 1 s; FadeOut 1 s; drunk level back to 2; wait 1 s; StartSearchMode Win=false.
Draw: RemoveAllGlasses; me004; drunk level 3; Puke played, 0.96 s, firefly, AddCoinBattleWin; wait 2; FadeOut 1; HideCoin; haggard idle; FadeIn 1; voice BATTLE_DRAW_000..040; wait 1; FadeOut 1; drunk level 2; Idle; RestartMainGame (same round from TURN 1); wait 0.5; FadeIn 0.5.
GameOver: AchieveEnding 1; ShowEnding `T_ENDING_000` (FadeSeconds 0.3); FadeIn 0.5; BGM vol 0.3; wait 2; WaitNext; HideEnding (fade 0.3, KeepBack 0.2) then WB_GameOver growth screen without fade. Ending image `T_ENDING_000` not exported.
Bust (BustPlayer / BustBartender / BustBoth) lead into Win/Lose/Draw; their own presentation is the Drink anim + Judge pulse above (no separate widgets known).

## 9. Asset size estimate for level 1 (XBox-targeted)

| Group | Source | Reduced estimate |
|---|---|---|
| Glass sprites 27 x 1200^2 DXT5 (art uses ~400x560 px each) | 1.8 MB PNG / 39 MB GPU | crop + 256^2 DXT5: ~1.7 MB |
| HUD textures (24 PNGs) | 1.66 MB PNG | ~1 MB (DXT5, downscaled to 640 px design) |
| Femme mp4 (level-1 subset) | ~11.5 MB at 2560x1440 | re-encode to 512x288/24 fps: ~2-3 MB, or frame-sequence DXT |
| Femme flipbook frames (24 at 1920x1080) | 3.3 MB PNG | 512x288 DXT5: 3.5 MB |
| SE + jingles | 5.4 MB PCM16 | ~1.5 MB ADPCM |
| BGM (3x bgm020, 130, 150_2) | ~84 MB PCM16 | ~24 MB ADPCM |
| Total | | roughly 35-40 MB |

## 10. Open unknowns
1. Exact base camera position/FOV semantics at 4:3 (30 cm discrepancy between pawn math and chobi comment).
2. BGM tier switch rule and crossfade (C++), glass count at level 1, glass/board liquid colour parameters.
3. FRONT/BACK flipbook layering order for Femme; Win.A sprites and the T2DArray_Player_* slice textures not exported; player hand frame rate.
4. Voice durations and the pour sound source; drunk post-process look.

## 11. Exported widget JSON (`assets/battle_json/ui/`)
WB_MainGame, WB_OverkillBonus, WB_MainGame_{DrinkDeckBonus, Rope, RountTurnCount, StatusCheck, HandCheck, HandCheckButton, StatusCheckButton, DrinkResult, DrinkResult_Number, SelectSkillCard, SelectGlassGuide, DrawCard, SkillCard_Draw, Board_Drink, Board, Board_Back, Board_Score, BeforeStart_V2, SkillCard, BeforeStart, SelectSkillItem, SelectSkillItem_Hover, CurrentFamRule}.json. Tree printer: scratch `wt.py` (keys by ObjectPath index because slot names collide).
Existing exports to cross-check: `assets/ui_json` (WB_Coin, WB_Common_OperateGuide, WB_GameMenu_OpenButton, WB_Choise, WB_PlayerAnimation).
