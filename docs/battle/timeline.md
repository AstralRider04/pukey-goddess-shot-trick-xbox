# Battle timeline for level 1: order and delays per state

This file gives the order and the delays of everything the drinking match does in each state, for a frame-accurate port. It refines `rules.md` (what the states decide) and `presentation.md` (what the assets are); where they disagree, this file is newer (section 0 lists the corrections).

Sources are the Blueprint bytecode dumps of `GA_MainGameState_*`, `BP_Glass`, `BP_Board`, `WB_*`, `LS_GlassShuffle`, the chobi scripts in `extracted/chobi_src` and the native `GetAlcoholUpdateEffectDuration`. `t` is seconds from the start of the state (or "after X + d"). `[INF]` marks an inference that wasn't read from the data. Bytecode offsets are those of the `ExecuteUbergraph_<GA>` dump (`@n`). Frame counts at 24 fps: 1 frame = 0.041667 s; Blueprint delays written `N * 0.041667` are N frames.

Reading rules used for the bytecode:
- `Delay(d)` followed by `POP` continues the pushed flow at once (Sequence-node pins); the code after the latent call runs at once and the delayed part runs later.
- `WaitDelay(d)` is `AbilityTask_WaitDelay`; it fires `d` seconds later (next tick if `d` is 0).
- `RunScript(CS_*)` returns at once and the script runs in parallel; `RunScriptAsync` is the same with Started/Completed delegates.
- Fam clips: `PlayFamAnimaiton(tag)` fires `OnPlayed` when the first frame is on screen (assumed at once [INF], the movie preload hides the latency) and `OnFinished` when the clip ends (assumed = clip length [INF]).

## 0. Corrections to `rules.md` / `presentation.md`

| Item | Earlier text | Correct |
|---|---|---|
| Second `Drinking` SE | always, 0.3 s after the first (since corrected) | only when the player has 2 or more glasses (Double-Fist); first at drink start + 0.22 s |
| `CheersReaction` SE | at the toast | at the Result clip, after the Drink clip has finished |
| Bottle glasses on the board | 0.61 s apart | all three appear on consecutive ticks (about together), 0.4 s after Lock In; 0.61 s is the wait after the third one |
| SelectedGlassBoth wait | 0.1 s | 0.2 s before Cheer, then 0.1 s (no visible effect) while waiting |
| Strong drink test in the Cheer GA | sum >= 5 | sum >= 4 (`IsFamDrinkStrong?` / `IsPlayerDrinkStrong?`); the voice and NegaPulse tests still use 5 |
| WatchBoard camera | blends | hard cut in and out (`PopBlend`, no blend time) |
| Result pop-in `FadeIn_Fam` / `FadeIn_Player` | 0.1 s | animation length 0.25 s; number FadeIn 0.5 s |
| Hand-pointer widget `WB_Choise` | FadeIn 0.2 s | FadeIn animation is 1.25 s long, Yes 1.625 s, No 1.125 s, Focus 0.625 s |

## 1. Turn overview for a typical turn without bust, tricks or coin change

State order: `PlayDrinkToBoard` > `ShuffleDrinksOnBoard` > `SelectTrickCard` (ends at once with no cards) > `SelectGlassPlayer` > `SelectGlassBartender` > `SelectedGlassBoth` (runs `Cheer`) > `DrawCard` > `SuggestChangeRules` > `PlayDrinkToBoard`. `Start` runs once per match.

Machine time of one turn; the player's decision times (P) are extra:

| Segment | Duration | Source |
|---|---|---|
| PlayDrinkToBoard, before the bottles show | 1.0 s | section 3 |
| (player decides: change / lock in) | P1 | |
| Lock In to end of state | 0.667 + 0.15 + 0.4 + 0.61 = 1.83 s | section 3 |
| ShuffleDrinksOnBoard until the glass pick opens | 0.8 s | section 5 |
| (player picks a glass) | P2 | |
| Pick to Cheer start | 0.375 + 0.5 + 0.5 + 0.5 + 0.2 = 2.075 s (Femme pick at +1.375 s of that, see section 6) | sections 6, 7 |
| Cheer | 8.2 s weak/weak, 9.5 s strong/strong (formula in section 8.4) | section 8 |
| SelectedGlassBoth tail | 0.3 s (glass returns to centre) | section 7 |
| DrawCard (no card drawn) | 0.5 s | section 11 |
| SuggestChangeRules (gauge not full) | 0 s | section 11 |

Typical total without the two decisions: 1.0 + 1.83 + 0.8 + 2.075 + 8.2 + 0.3 + 0.5 = **14.7 s** (weak/weak), 16.0 s (strong/strong). Add P1 and P2.

## 2. Camera, vignette and global tags in all states

| When | What | Source |
|---|---|---|
| SelectGlassPlayer start | `CS_Battle_Glass_Wait_Select`: camera offset {X=20, Y=0, Z=-20} over 0.5 s, vignette 0.7, voice line (turn 1: `BATTLE_B-CHOICE_PHASE000_000`; later: random 010..050; `Auto=true`), then `@WaitSelectGlass false` blocks the script until a glass is picked | chobi `Battle_CS_Battle_Glass_Wait_Select` |
| glass picked | `CS_Battle_Glass_Selected`: wait 0.05 s, camera offset back to 0 over 0.2 s, `ResetVignette` 0.3 s. (The script's own `ResetVignette 0.5` after `@WaitSelectGlass` runs at the same moment; the last one wins [INF].) | chobi `Battle_CS_Battle_Glass_Selected` |
| Result clip start (Cheer) | tag `Bacchus.MainGame.Camera.Mode.WatchBoard` added: rig `CR_FirstPerson_MainGame_WatchBoard`, translation offset (100,0,0) world, PopBlend = hard cut | Cheer @9721 |
| Cheer end | tag removed 0.25 s before `K2_EndAbility` (0.0833 s before `Busted()` on a bust) | Cheer @2193-2327, @10818-2930 |
| DrawCard | tag `Bacchus.MainGame.Camera.Mode.BeforeStart` added at activation (rig `_Far`, SmoothBlend 0.5 s) and removed at the fade-out | DrawCard @3826, @3353 |
| Start | `@SetDepthOfField MainGameFam Fstop=0.45` | chobi `Battle_CS_Battle_Start` |

## 3. PlayDrinkToBoard (`GA_MainGameState_PlayDrinkToBoard`)

Activation @4442.

| t | Action | Source |
|---|---|---|
| 0 | Update Reroll Cost; `PlayFamAnimation(Idle)` (async, loops); `WaitDelay(1.0)` | @4442 |
| 1.0 | `SetupDrinkDeck`, `ShuffleDrinkDeck(5)`, `DrinkBoard.Show()` (BP_Board `Show` timeline 0.5 s, board slides down 200 cm to its place), `Board.StartWatchDrinkFocus` | |
| 1.0 + 1 tick | `WB_MainGame.RoundTurnCount.FadeIn()` (In = 0.25 s), `CurrentFamRule.Start In()` (0.25 s), `Pop Coin UI()`; create `WB_MainGame_DrinkDeckBonus` and add (FadeIn 0.5 s); create `WB_Choise` ("Change" left, "Lock In" right, `IsNoLoop` true, `UseMoney` with the reroll cost, z-order 10000; FadeIn 1.25 s); `RunScript CS_Battle_Bottle_Wait_Select` (voice `BATTLE_BOTTLE_PHASE000_000..040` random, level 1 non-challenge) | |

Player input (hand pointer, `WB_Choise`; stick/d-pad left-right moves focus between the two hands, focus plays `Focus_HandLeft/Right` 0.625 s and SE `FocusHand`; the data doesn't give the initial focus [INF: none until a direction is pressed]):

| Event | Actions | Source |
|---|---|---|
| Left (Change), fires on press (`OnPressedLeftFast`) | `AddCoin(-RerollCost)`; `RerollCost += 5` and recomputed by `Update Reroll Cost`; Left is disabled if coins < new cost; Hand_L plays `T2DArray_Choise_No` (32 frames = 1.33 s), SE `ClickHand`, Right disabled while it plays, then Hand_L back to the `Choise_Wait` loop (24 frames) and Right re-enabled. At once: `DrinkBoard.Hide()`, `DrinkDeckBonus.End()`, `RunScript CS_Battle_Bottle_Cancel`; after 0.5 s: `SetupDrinkDeck`, `Board.Show`, `StartWatchDrinkFocus`, SE `BottleChange`, new `DrinkDeckBonus` widget | WB_Choise, @reroll chain |
| Right (Lock In) | Hand_R `T2DArray_Choise_Yes` (15 frames = 0.625 s), SE `ClickHand`, after 0.3 s SE `ClickRightHand2`, Left disabled; `OnPressedRight` fires after the animation + 0.15 s (about 0.78 s after the press) | WB_Choise |
| Lock In handler (t = 0 here) | `DrinkBoard.Hide()` (0.5 s reverse), remove `WB_Choise`, `DrinkDeckBonus.End()` (FadeOut 0.75 s), `CalcDrinkDeckBonus` then `AddCoin(bonus)`, `RunScript CS_Battle_Bottle_Confirm` (voice `B-CONFIRM_PHASE000_000..030`) | |
| t = 0.4 | three chained `Delay(0.0)`: `AddGlassToBoard(DrinkOptions[0])`, `[1]`, `[2]`, each `.OpenToPlayer(false)`; each glass `BeginPlay` plays SE `PutGlass` and its START flipbook (1.167 s) then LOOP | |
| t = 0.4 + 0.61 | `K2_EndAbility` | |
| End | `Board.ToFront`, `bIsFinished1stCheer = true`, `WB_MainGame.Out Coin UI`, `DrinkBoard.Hide()`, `RoundTurnCount.FadeOut()` (Out = 0.625 s), `CurrentFamRule.Start Out()` (0.625 s), remove `WB_Choise` and bonus widget, `TransitionToNextState` | `K2_OnEndAbility` |

## 4. Start (`GA_MainGameState_Start`)

Normal path (`bIsEventScene` false; used by the first match when the intro `CS_EVENT_000_01` ends with `@EndMainGame`, `@Wait 1.5`, `@StopBGM 1`, `@StartMainGame`, `@ShowBoard 1`; also retries, next rounds, draw restart):

| t | Action | Source |
|---|---|---|
| 0 | `Run` > `Init`: `SetCurrentRoundIndex(ClearedRoundIndex + 1)`; `MainGameSubsystem.Reset()`; `Init Drink Deck` (`InitDrinkDeckOption(unlocked drinks)`); give and activate `GA_MainGame_UpdateDrunkEffect`; `PlayFamAnimation(Idle)`; Bartender `SetAlcoholMax(CurrentFamAlcoholMax)`; Player alcohol 0; `Init UI` (create and add `WB_MainGame` if none); unload streamed levels `LV_Sandbox_Opening_Light` and `_Prop` | @2230-@616, @1206 |
| 0 | `RunScript CS_Battle_Start` (not awaited yet): `SetDepthOfField MainGameFam 0.45`; `ApplyBattleStartBonus`; `ShowBoard` (0.5 s slide); `AfterRetry` > SE `me008`; level-up scripts only for levels 2, 3, 4, 5 (not level 1); `SetFamInRoom false` | @1752, chobi |
| next tick | `SetManualCameraFade(1.0, black)` | @1804 |
| next tick | `WaitDelay(0.0)` | @1044 |
| about 0.03 + 0.5 | `StartCameraFade(1 > 0, 1.0 s)`; then `WaitScriptFinished(CS_Battle_Start, 600 s)`; its finish calls `TransitionToNextState` (immediately if the script already ended, which it does at level 1 [INF]) | @882, @1370, @1483 |
| about 0.55 | state ends; `PlayDrinkToBoard` starts, its 1.0 s Idle wait overlaps the last 0.5 s of the screen fade-in | |

Event path (`@StartMainGame EventScene=true`, only inside the intro event): `Run By Event` does only `Init UI` and `StartCameraFade(1 > 0, 1.0 s)` (so the script immediately `@FadeOut 0`s again) and never calls `TransitionToNextState`; the event script drives the staged first toast (`@AddGlass 10`, `@WaitSelectGlass`, `@PlayPlayerAnim T2DArray_Player_Cheer MaxFrame=1`, `@SetCameraOffset` pulls as in `Glass_Wait_Select`, Fam `Cheers.1frame`, `@Wait 0.3`, `@SetCameraOffset 0 over 0.2`). This path isn't part of the match.

## 5. ShuffleDrinksOnBoard

Activation @1428.

| t | Action | Source |
|---|---|---|
| 0 | create `LS_GlassShuffle` player (range 0 to 1.1667 s, 24000 ticks/s, display 30 fps), bind Root = `GlassPlacementHandler`, `Left`/`Center`/`Right` = the three glasses; play; send `Bacchus.Event.Shuffle.Start`. A `CT_MovieSource_Fam_V3_Demo` chooser is evaluated and compared with `DA_FamAnim_Idle_A_00`, but both branches continue the same way: no Femme clip is started here [INF: the chooser result is unused] | @1433-@2893 |
| 0.1667 to 0.867 | glass offsets (relative, cm): L X -26 > 0 (0.367) > +3 (0.533) > 0 (0.596) > -26 (0.700), Z 0 > 20 (0.367 to 0.596) > 0 (0.700); R X +26 > 0 (0.367) > -3 (0.533) > 0 (0.762) > +26 (0.867), Z 20 from 0.367 to 0.762; C only Z 0 > 20 (0.367 to 0.658) > 0 (0.762). All three return to their start | LS_GlassShuffle tracks |
| 0.533 | sequence event: every glass `Change Color(white)`, and `CloseFromPlayer()` unless the director has `Bacchus.SkillEffect.Glass.All.Alcohol.Open` | LS event key 12800 |
| 0.700, 0.7625 | SE `PutGlass` | LS event keys |
| 0.8 | give and activate `GA_MainGameState_SelectTrickCard` (ends at once with no cards, then SelectGlassPlayer starts) | @1266 |
| 1.1667 | LS finishes: SE `PutGlass`; `GlassPlacementHandler.Shuffle(false)` (the logical shuffle of the three drinks); send `Bacchus.Event.Shuffle.End`; each glass `DrinkData.PlayEffects(ToGlass)`; `K2_EndAbility` | `On Finished` @3091, @15 |

The logical shuffle happens 0.367 s after the glass pick state has opened [INF: keep input disabled until 1.1667 s, a human cannot pick that fast]. The first Femme `Shuffle` clip (0.958 s, `T_FAM_SHUFFLE_A_TYPEB`) isn't started by this ability.

## 6. SelectGlassPlayer and SelectGlassBartender

SelectGlassPlayer (start at about ShuffleDrinks t 0.8, or later if the hand is non-empty):

| t | Action | Source |
|---|---|---|
| 0 | if tag `Drink.Skip.Player`: skip to the Bartender pick. Else: give `GA_Fam_WaitPlayerAction` to the Femme (no behaviour), bind `OnSelected` on every glass of `GlassesOnBoard`, `Board.Start Watch Glass Focus`; the `Watch Input` loop sets `BCS_ActorSelectionSubsystem.SetSelectionEnabled(true)` every tick; `CurrentFamRule.StartIn()` (0.25 s); `SelectGlassGuide.StartIn()` (0.375 s); `RunScript CS_Battle_Glass_Wait_Select` (camera, vignette, voice, as section 2); `WallEmissiveRate` pulse: `CurveFloat_WaitSelectedGlass_EmissivePlane` 1.0 > 0.0 over 0.1 s, then > 1.0 at 0.5 s, restarted forever (period 0.5 s) | @3339, @79, @2979 |
| hover (mouse `BeginCursorOver`, or the selection subsystem moving focus) | only while tag `Bacchus.MainGame.State.PlayerSelectGlass` is present: `IsFocused = true`, sprite colour x2, label update, SE `FocusGlass`; `EndCursorOver` clears it | `BP_Glass` @4531, `CanSelect` |
| confirm (click / confirm button) | `Select(Player)`: collision off, SE `SelectGlass`, glass plays `Flipbook Pick` (TYPEA_SELECT 9 frames = 0.375 s), `IsSelected = true`; handler: `Pending Hide Offset = (0, +-10, 0)` (sign from `bIsReverseGlassSelect`), `HideAfterPick()` (hidden when the pick flipbook ends), `RunScript CS_Battle_Glass_Selected` (section 2), create `WB_PlayerAnimation` WaitCheer hand (`T2DArray_Player_WaitCheer`, loops, `FadeIn` 0.625 s), `SelectGlassGuide.StartOut()` (0.375 s) | @405, @5740, `BP_Glass` @1561 |
| pick + `GetPickDuration` (0.375 s) | then `WaitDelay(0.5)` | @6150, @4822 |
| pick + 0.875 | if tag `Twice.Player` re-give SelectGlassPlayer, else give `GA_MainGameState_SelectGlassBartender`; `K2_EndAbility`. End: Femme wait ability ends, `CurrentFamRule.Start Out()`, `SetSelectionEnabled(false)`, `Board.End Watch Glass Focus`, `WallEmissiveRate = 1.0`, send `Bacchus.Event.Glass.Selected` | |

As built (Double-Fist, `title/src/game/battle.cpp`, Phase::PICK): the first glass is taken with the left hand (`Use Reverse`, the same drawing mirrored), and the
second can be chosen only after the 0.375 + 0.5 s above.

Input mapping (mouse versus gamepad): hover and click are `ReceiveActorBeginCursorOver` / `OnClicked`; for the gamepad `BCS_ActorSelectionSubsystem` keeps `SelectedActor`, `DefaultActor` and per-actor `Neighbors {Up, Down, Left, Right}`, with `OnSelectedActorConfirmed`. The three glasses sit at X -26, 0, +26 so Left/Right move between them and the neighbour links and default glass are set in native code [INF; not read].

SelectGlassBartender (starts at the player's pick + 0.875 s):

| t | Action | Source |
|---|---|---|
| 0 | give `GA_Fam_SelectGlass` to the Femme, `WaitAbilityEnd` | @1056 |
| 0 (in `GA_Fam_SelectGlass`) | `WaitDelay(0.5)` | |
| 0.5 | build the list of glasses whose `SelectedBy` is not valid; `Array_Random` picks one with equal weights; `Glass.Select(Bartender)` (SE `SelectGlass`, pick flipbook 0.375 s, then hidden with the same pending offset); `K2_EndAbility` of the Femme ability | `GA_Fam_SelectGlass` @197 |
| 0.5 + 0.5 = 1.0 | `WaitDelay(0.5)`; if tag `Twice.Fam`: send `Bacchus.Event.Glass.Selected.Fam`, `WaitDelay(0.5)`, a second `GA_Fam_SelectGlass`; else give `SelectedGlassBoth` (or `SelectGlassPlayer` if the player has not picked: `IsSelectedByPlayerAndBartender` false) | @1056 |

So SelectedGlassBoth starts at pick + 0.875 + 1.0 = **pick + 1.875 s**.

## 7. SelectedGlassBoth

| t | Action | Source |
|---|---|---|
| 0 | `WaitDelay(0.2)` | Activate |
| 0.2 | give and activate `GA_MainGameState_Cheer`; `WaitDelay(0.1)` (@15) then bind `Turn.End` wait and `WaitAbilityEnd(Cheer)` | |
| Cheer ended | end the Turn.End task; `After Cheer` (@1404): while `GlassesOnBoard` is not empty: `Remain = GlassesOnBoard[0]`; if its offset from the handler location is about 0 go straight to `ToEnd`, else `BCS_AbilityTask_TimelineFloat(CurveFloat_GlassMoveToCenter)` 0.3 s, cubic ease-out 0 > 1, lerp from the glass offset to the handler location | |
| +0.3 | `ToEnd`: `Remain.OpenToPlayer(false)` (reveal the drink: START effect), send `Bacchus.Event.Turn.End`, `TransitionToNextState` (DrawCard) | |

## 8. Cheer (`GA_MainGameState_Cheer`)

T0 = activation (SelectedGlassBoth + 0.2 s). Times below are for the weak/weak case unless stated; `fs` = Femme sum, `ps` = player sum (`FTrunc(ABV x Multiplier)` of the drunk glasses).

### 8.1 Pre-toast and toast

| t | Action | Source |
|---|---|---|
| 0 | take the selected glass(es) for the Player (up to 3 loops, Double-Fist) and the Femme, sums computed; `UpdateFamDefeatSealedOnCheer` | @13641, @12129, @12690, @13323 |
| 0 | `Delay(8 frames = 0.3333)`, then `Delay(2 frames = 0.0833)` | @13409, @737 |
| 0.4167 | `PlayFamAnimaiton(Bacchus.Anim.Fam.MainGame.Cheers)` (sealed-final variant uses `GetFinalCheersAnimTag`, not at level 1) | @871 |
| 0.4167 (OnPlayed) | `PreOpenFamMovie(Drink.Weak` or `Drink.Strong` by `fs >= 4)`; `RunScript CS_Battle_Cheers` (voice random `BATTLE_CHEERS_PHASE000_000..040` for phase <= 1; non-blocking); remove every `WB_PlayerAnimation` widget (the WaitCheer hand); create `WB_PlayerAnimation` (default texture `T2DArray_Player_Cheer`, MaxFrame 24, Auto Remove false, Use Reverse if the player has more than 1 glass, opacity 0 if tag `Drink.Skip.Player`), bound to `On Finish Cheer Anim`, `AddToPlayerScreen` | @5682, @6894, @6792 |
| 1.4167 | Fam Cheers clip finishes (clip 1.0 s) (`OnFinished` @5667) | |
| 1.4583 | Cheer hand finishes (frames 0..24 at 24 fps: (24 + 1) / 24 = 1.0417 s after being added) | WB_PlayerAnimation timer |
| 1.4583 | join: the second of the two finishes calls `To Drink` (DoOnce) | @13558-@13636, @14546 |
| 1.9583 | `Delay(0.5)` | @14617 |
| 2.2917 | `Delay(8f)`; 2.375 `Delay(2f)` | @1641, @15 |

### 8.2 Drink

| t | Action | Source |
|---|---|---|
| 2.375 | `PlayFamAnimaiton(Drink.Weak` if `fs < 4` else `Drink.Strong)`: clip 3.29 s weak, 3.58 s strong | @149 |
| 2.375 (OnPlayed) | `NegaPulse.ArmForDrinkAnimation(SelectInt(0 if Skip.Player else ps), WouldBustOnDrink(player))` (pulse only if the player sum >= 5: starts 0.711 s after the player drink start, In 0.435 / Hold 0.07 / Out 0.835 s, so it ends about 2.05 s after the player drink start); `PreOpenFamMovie(Result.Strong)` and `(Result.Weak)`; remove every `WB_PlayerAnimation`; create `WB_PlayerAnimation` with `T2DArray_Player_Drink`, MaxFrame 35 (finishes 36 / 24 = 1.5 s later), Auto Remove false, reverse + offsets (350,0) / (-350,0) when the player has 2+ glasses, opacity 0 if `Skip.Player`; add to screen | @7390, @8386, @8451 |
| 2.375 + 0.22 = 2.595 | SE `Drinking` | @9664, @5303 |
| 2.375 + 0.52 = 2.895 | second SE `Drinking` only if the player has 2+ glasses | |
| 2.375 + 1.5 | strong Femme drink (`fs >= 4`) only: remove every `WB_PlayerAnimation` (the weak case leaves the hand on its last frame until the Result step removes it) | @8386, @1775 |
| clip start + 1.8 (weak) / + 2.2 (strong) | the clip's own script runs `CS_Battle_Drink_Low` / `CS_Battle_Drink_High` (Femme drink voice) | `CS_FamAnim_Drink_*_A_00` |
| 5.665 (weak) / 5.955 (strong) | Drink clip `OnFinished`: `NegaPulse.NotifyDrinkAnimationFinished()`; `After Drink Animation`: `PlayTrickAfterCheerScript` then `WaitScriptFinished(<= 40 s)` (returns at once when no trick script) | @7313, @11549, @11792 |

### 8.3 Result and judge

| t (weak/weak) | Action | Source |
|---|---|---|
| 5.665 | `Cheer()` event: `Delay(0.75)` unless a trick-after-cheer script was played this turn (then 0: `SelectFloat(A, B, bPickA)`); cast the board; `WaitNegaPulse(6.0)` (its pulse has ended, returns at once [INF]); then `Delay(8f = 0.3333)` unless the trick script played (then 0), so the drink clip's last picture is held 1.17 s in all | @11849, @1327, @1479, @11288 |
| +0.0833 = 5.748 | `Delay(2f)`; remove every `WB_PlayerAnimation`; create and add `WB_MainGame_DrinkResult`; `PlayFamAnimaiton(Result.Strong` if `fs >= 4` or `ps >= 4`, else `Result.Weak)` (loops); SE `CheersReaction` (1.29 s) | @5532, @3097, @4442, @3456, @4406 |
| 5.748 (OnPlayed of Result) | `PreOpenFamMovie(Idle)`; add camera tag `WatchBoard` (hard cut, offset (100,0,0)); `BP_Board.Start Face To Camera` (board actor yaw set to 10 at once, then `ShakeBoard`: `SloshLiquids(1.0)` and the 0.2 s `Shake` timeline (Z 0 > 0.185 at 0.082 > -0.089 at 0.119 > 0, plus a pitch shake)); `RunScript CS_Battle_Judge_Start` (`@RadialBlur 0.8 In=0.05 Duration=0.35`, camera shake removed); `DelayUntilNextTick` x2 | @9721 |
| about 5.78 | `Apply Drink Bartender` (Femme `DrinkerStatus.Drink`; board liquid target = alcohol percent over 0.2 s via `OnUpdateAlcohol`); `WB Result.Show Result Fam` (SE `JudgeBottleSlotin`, `FadeIn_Fam` 0.25 s, number FadeIn 0.5 s); if the Femme busted: `WaitDelay(0.1)` then `StopAllBGM(1.0)` | @4686 |
| 5.78 + D(fs) + 0.2 | `WaitDelay(D(fs) + 0.2)` with `D(sum) = 0.5 + 0.5 x clamp((sum - 1) / 4, 0, 1)` (sum 1 > 0.5, 3 > 0.75, 5 or more > 1.0 s). Then `Apply Drink Player` (updates `IsBustedBartender` OR), `Show Result Player` (SE `JudgeBottleSlotin`, `FadeIn_Player`); if either busted: `WaitDelay(0.1)` then `StopAllBGM(1.0)` | @14672, native `GetAlcoholUpdateEffectDuration` 0x144de95d0 |
| + D(ps) | `WaitDelay(D(ps) + 0.0)`; `PreOpenFamMovie(Idle)`; `GlassPlacementHandler.Reset()` (native, behaviour unknown; the remaining glass still exists afterwards) | @12064, @10294 |
| + 1.0 | `WaitDelay(1.0)`; broadcast `OnFinishCheer` > `After Cheer` (judge) | |
| Judge, no bust | `Back to Deck`; events `Bacchus.Event.Glass.ReturnToDeck` and `Bacchus.Event.Drank`; `Delay(4f = 0.1667)`; `Delay(2f = 0.0833)`; remove tag `WatchBoard`; `PlayFamAnimaiton(Idle)` > OnPlayed > `K2_EndAbility` | @13651, @2193, @2327, @13543 |
| End | `K2_OnEndAbility`: `Board.End Face To Camera` (restores the initial rotation), `BP_BT0000.Finish Flipbook Animation`, remove the Result widget | @15180 |
| Judge, any bust | `Delay(0)`; `Delay(2f = 0.0833)`; remove tag `WatchBoard`; `Busted()`: remove the Result widget, give `GA_MainGameState_BustBoth` (both) / `BustPlayer` / `BustBartender`, `Back to Deck`, events `ReturnToDeck`, `Drank`. Cheer never calls `EndAbility` on a bust | @10818, @2796, @2930 |

### 8.4 Totals

Weak/weak (fs = ps = 1): 0.4167 + 1.0417 (join) + 0.9167 + 3.29 + 0.0833 + 0.033 + 0.7 + 0.5 + 1.0 + 0.25 = **8.2 s**.
Strong/strong (fs = ps = 5): 0.4167 + 1.0417 + 0.9167 + 3.58 + 0.0833 + 0.033 + 1.2 + 1.0 + 1.0 + 0.25 = **9.5 s**.
General: `T = 2.375 + C + 0.0833 + 0.033 + (D(fs) + 0.2) + D(ps) + 1.0 + 0.25 = 3.941 + C + D(fs) + D(ps)`, with `C = 3.29` when `fs < 4` and `3.58` otherwise, `D` as in 8.3 (2.375 s is the Drink clip start, the Cheers join included).
Assumptions [INF]: `OnPlayed` fires at the call and `OnFinished` at the clip length; a trick-after-cheer script adds 0.75 + 0.3333 s.

## 9. BustBartender on the first win: `GA_MainGameState_BustBartender`, then `CS_EVENT_010_00`

Starts at Cheer judge + 0.0833 + 0.0833 (see 8.3). The Femme-bust SFX already did `StopAllBGM(1.0)` during the Result step.

| t | Action | Source |
|---|---|---|
| 0 | `K2_ActivateAbility` @6087: if `bIsRecoverCoinFlip` start the coin-flip recovery (not at level 1), else `Bust()` > @4319: `PlayerProgress.MarkFamWon()`; true (the very first win) > `RunScriptAsync(CS_EVENT_010_00)`, false > `CS_Battle_Win` | @4319-@4546 |

`CS_EVENT_010_00`, S = script start (voice durations from `audio.md`; `@Dialogue` without `Auto` waits for the player's next input after the line finishes [INF], voice length is the minimum):

| t from S | Action | Source line |
|---|---|---|
| 0 | `@PlayFamAnim DA_FamAnim_Event_010_00` (a still: `PF_FAM_PUKE_A_02` frame 9, FRONT+BACK, Z offset +5, no loop); `@RemoveAllGlasses`; `@SetBGMVolume 0 Duration=0.3`; `@PlaySE me002` (3.84 s); if `FamOverkill`: `@TiltBoard` and `@ShowOverkillBonus SYS_05BTN_ING_070`; `@AddCoinBattleWin` | 1-12 |
| 0.2 | `@SetBGMVolume 1 Duration=0.3`; `@PlayBGM bgm130` | 14-16 |
| 0.2 | `@Dialogue EVE_010_000` (voice 4.6 s) | 17 |
| after line | `@PlayFamAnim DA_FamAnim_Event_010_01` (still: PUKE frame 10); `@Dialogue EVE_010_010` (1.1 s) | 18-19 |
| after line | `@PlayFamAnim DA_FamAnim_Event_010_02` (flipbook `PF_FAM_PUKE_A_02` frames 11-37 = 27 frames = 1.125 s, no loop, Z +5); the animation's own script `CS_EVENT_010_01` waits 0.54 s then `@SpawnEffect NS_Firefly_Fam` at (0,-170,120) named `Firefly` (runs parallel with the dialogue); `@Dialogue EVE_010_020` (5.1 s) | 20-21, `CS_EVENT_010_01` |
| after line | `@HideCoin`, `@HideOverkillBonus`, `@FadeOut 1`, `@StopEffectImmediate Firefly`, `@TiltBoard Reset=true` (board back upright), `@PlayFamAnim DA_FamAnim_Idle_A_03` (haggard = `T_FAM_STANDBY_A_TYPEA_04`, 2.0 s loop) | 22-27 |
| +1.0 (fade) + 0.5 | `@Wait 0.5`; `@FadeIn` (the data doesn't give the default duration [INF 1 s]); `@PlayFamAnim STANDBY_A_TYPEA_04` | 28-30 |
| after fade | `@Dialogue EVE_010_030` (9.0 s), `040` (5.7 s), `050` (6.7 s), `060` (5.0 s) | 31-34 |
| after line 060 | `@Wait 1`; `@FadeOut 1`; `@HideCoin`; `@Dialogue ""` (clears the text box) | 35-38 |
| next | `@ShowLevelUp` (growth screen; waits until the player closes it); `@StartSearchMode` (loads the bar exploration); `@StopBGM 1`; `@Wait 1`; `@EnablePlayerControl`; `@FadeIn 1`; `@ShowBlackBelt SYS_BAR_SEARCHSTART`; `@Dialogue EVE_010_070` (4.6 s, `Auto=true`) | 39-46 |

BustBartender never calls `K2_EndAbility` in the first-win path; the script ends the match by `@StartSearchMode`. (Its other branches, `CalcVictoryCoinReward`, reward item selection and `WB_Ending_Kari` ids 5 and 6, are for later levels.) Not-first-win win (`CS_Battle_Win`) is in `presentation.md` section 8.

## 10. BustPlayer at 0 lives and GameOver; BustBoth

BustPlayer (starts at Cheer judge + 0.1667, as BustBartender):

| t | Action | Source |
|---|---|---|
| 0 | if `PlayerProgress.GetLP() == 0`: `RunScriptAsync(CS_EVENT_020_00)` (with Completed > give `GA_MainGameState_GameOver`, `K2_EndAbility`; Failed and Aborted do the same). Else (lives left): `CS_Battle_Lose` with `RemainLife` and `K2_EndAbility` | @863, @1089 |

What Femme shows until `CS_EVENT_020_00`'s own clip: her result clip, still looping (`Result.Strong` or `Result.Weak`, both set to loop). A bust leaves the cheer at
@10818 > @2796, past the `PlayFamAnimaiton(Idle)` at @2479 that a turn without a bust ends with; the bust abilities cancel nothing, and the cheer is not
ended. At level 4 that is the squeezing clip (T_FAM_STANDBY_A_TYPEC_07) when either drank 4 or more in the last toast, else the rolling one
(T_FAM_STANDBY_A_TYPEC_02). The port does the same. [read from the code, not watched on the PC]

`CS_EVENT_020_00` and `CS_Battle_GameOver` are in `title/src/game/event.cpp`, with their times.

BustBoth (draw; at Cheer judge + 0.1667): `RunScriptAsync(CS_Battle_Draw)`, then `K2_EndAbility` on any end. `CS_Battle_Draw` (S = start): `@RemoveAllGlasses`; `@SetBGMVolume 0 0.3`; `@PlaySE me004`; drunk effect on, level 3; `@Dialogue ""`; `@PreloadFamAnim Puke Wait=true`; `@PlayFamAnim Puke`; `@Wait 0.96`; `NS_Firefly_Fam` at (-80,-250,100) (`FamTableLevel < 2`) else (0,-170,120); `@AddCoinBattleWin`; `@Wait 2`; `@FadeOut 1`; `@HideCoin`; `@StopEffect Firefly`; haggard idle; `@Wait 0.5`; `@FadeIn 1`; one random `BATTLE_DRAW_000..040` (8.8 to 11.2 s); `@Wait 1`; `@FadeOut 1`; drunk level 2; Fam Idle; `@RestartMainGame` (same round from turn 1, a new `Start`); `@Wait 0.5`; `@FadeIn 0.5`. Time from S to restart: 0.96 + 2 + 1 + 0.5 + 1 + voice + 1 + 1 = 7.46 s + the voice line.

## 11. DrawCard and SuggestChangeRules (turn end)

DrawCard (`GA_MainGameState_DrawCard`), no card drawn (the usual case with an empty draw list; each drunk glass may add a card, see `rules.md` section 8):

| t | Action | Source |
|---|---|---|
| 0 | add camera tag `BeforeStart`; `ApplyReplaceHandOnDraw`; show the hand widget (`WB_MainGame_BeforeStart_V2` via `ShowHandCards`), SE `Framein` | @3826, @15, @131, @194 |
| 0 | no card: `Finish()` > not in discard mode > `OutCoinUI`, `UI Fade Out` (hide the hand, `DrawCard.RequestFadeOut`), remove the `BeforeStart` tag, `WaitDelay(0.5)` | @4058, @3298, @3502 |
| 0.5 | `TransitionToNextState` > SuggestChangeRules | @4074 |

With cards drawn: create `WB_MainGame_DrawCard`; `WaitDelayOrInput(0.5, IA_Common_Next)` > `Change To Card`; `WaitDelay(0.5)` > `Start Draw` (draw animation, length unmeasured); per card `On Drawed` adds it to the hand; `WaitDelayOrInput(1.0, Next)` > `Finish()` > `EnterDiscardMode()` if over the limit (then waits for the player's discards, then `WaitDelay(0.8)`) > fade out as above; adds 0.5 + 0.5 + draw + 1.0 s.

SuggestChangeRules: if `IsFamRuleGaugeFull()` (or forced) the Femme suggests a rule (`CS_Battle_FamRule_Suggest`, `Suggest` clip, `WB_Choise` accept/change, `FamTrickSuggestUIDelay` 0.4 and 0.2 s scaled, 0.9 s, 0.5 s waits, `CS_Battle_FamRule_CutIn`, `Suggest.Yes`); else at once `PlayFamAnimation(Idle)` and `TransitionToNextState`. On end (`K2_OnEndAbility`): `AddCurrentTurn(1)` and event `Bacchus.Event.CoolOff.Finish`.

## 12. Unresolved timings and native behaviour

- `OnPlayed` / `OnFinished` latency of `PlayFamAnimaiton` in native code (assumed 0 / clip length).
- `GlassPlacementHandler.Reset()`, the native `Shuffle(false)` and the neighbour links and default focus in `BCS_ActorSelectionSubsystem` (native).
- Default `@FadeIn` / `@FadeOut` duration, the `@Dialogue` auto-advance delay (`WaitTimeAfterFinishTextAnimation`).
- `NegaPulse` class defaults (`BeatCount`); `WaitNegaPulse` assumed to return at once.
- Length of the DrawCard draw animation, the Timeline_0 of `Play Put Glass From Fam` and which of the three glasses are placed by the Femme.
- `WB_Choise` initial focus and how long FadeIn (1.25 s) blocks input.
