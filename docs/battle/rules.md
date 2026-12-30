# PUKEY GODDESS SHOT TRICK: drinking-match rules for the first match, story LEVEL 1

Spec for a 1:1 C++ reimplementation. Everything here is read from the shipped game (UE5, module `/Script/Bacchus`).
Tags used on each fact:

- **[BP]** Blueprint bytecode of a gameplay ability or widget (exports in `assets/battle_json/`, offsets are ubergraph byte offsets of the decompile).
- **[DA]** a data asset field (`assets/battle_json/DA_*.json`).
- **[NAT]** native x64 code in `PUKEY_GODDESS_SHOT_TRICK-Win64-Shipping.exe` (virtual addresses, image base 0x140000000), read by disassembly. Class defaults that the JSON omits (UE writes no property equal to the C++ default) come from the C++ constructors, also [NAT].
- **[CHOBI]** event script text (`*.chobi`, out of version 1.0.1).
- **[INF]** inferred, not read directly. Treat as a hypothesis.

Level 1 = `DA_GameLevel_01`, entered after `CS_EVENT_000_01` runs `@StartMainGame`. Section 12 covers later levels.

---

## 0. Summary of the first match

- Three rounds in level 1. Round 1 is the first match: Femme's max intoxication is **6**, rounds 2 and 3 are **12** and **18** [DA].
- Each turn: the player picks (Lock In or Change) a hand of **three bottles**, three glasses are poured from them, shuffled face-down, the **player picks one glass first**, Femme picks one of the other two at random, both drink (**Femme first**), the leftover glass is revealed.
- A drinker's intoxication rises by the glass's ABV (Hellmouth 1, Hellquila 5). **A drinker busts when intoxication >= max** (not `>`) [NAT].
- Femme busts alone: player wins. Player busts alone: player loses (level 1 has 0 lives: `CS_EVENT_020_00`). Both: draw, the round restarts.
- Results are win, lose or draw; the state machine has no turn limit.

---

## 1. State machine: abilities in `/Game/Bacchus/Gameplay/MainGame/State/`

Every state is a gameplay ability `GA_MainGameState_*` (parent `BCS_MainGameStateAbility`). `NextStateAbilityClass` is the class default; `TransitionToNextState()` gives and activates that class. Blueprint code can also give another state directly. `BP_Drinker_Player` activates `GA_MainGameState_Start` on `OnStartGamePhase` (`Start Game Ability Class` default, [BP] BP_Drinker_Player ubergraph 988-1209).

```
Start ──> PlayDrinkToBoard ──> ShuffleDrinksOnBoard ──> SelectTrickCard ──> SelectGlassPlayer
                ^                                              (skipped if hand empty)    |
                |                                                                         v
        SuggestChangeRules <── DrawCard <── SelectedGlassBoth <── SelectGlassBartender
                                                    |
                                                    +--> Cheer ──(no bust)──> back to SelectedGlassBoth, then DrawCard
                                                           |
                                                           +--(bust)--> BustBartender | BustPlayer | BustBoth
```

| State | What it does [BP unless tagged] | Leaves to |
|---|---|---|
| **Start** | Init drink deck pool from unlocked drinks; `MainGameSubsystem.Reset()`; activate `GA_MainGame_UpdateDrunkEffect`; Femme idle anim; `Femme.AlcoholMax = GetCurrentFamAlcoholMax()`; `Player.CurrentAlcohol = 0`; `PlayerProgress.CurrentRoundIndex = ClearedRoundIndex + 1`; fade; run `CS_Battle_Start` and wait (cap 600 s); unload the two opening sub-levels. If entered from an event scene it takes the `Run By Event` branch (@616), else `Run` (@697). | `PlayDrinkToBoard` |
| **PlayDrinkToBoard** | The bottle-selection stage, every turn. See section 4. | `ShuffleDrinksOnBoard` |
| **ShuffleDrinksOnBoard** | Plays `LS_GlassShuffle`, binds left/centre/right glasses, sends `Bacchus.Event.Shuffle.Start/End`, native `GlassPlacementHandler.Shuffle(false)`, plays each drink's `ToGlass` effect. | `SelectTrickCard` |
| **SelectTrickCard** | If `PlayerProgress.GetCurrentSkillItems()` is empty it ends at once (@2185-2497). Otherwise shows the hand (`WB_MainGame_BeforeStart_V2`) and runs `CS_Battle_Trick_Wait_Select`. Using a card: `GetTrickUseCoinCost`, `CanUseTrick(item)`, `NotifyTrickUsed`, `SkillItemData.ActiveSkills`, remove the card; ends when the player confirms or a card has `bForceMoveToSelectGlass`. | `SelectGlassPlayer` |
| **SelectGlassPlayer** | Player picks a glass (`CS_Battle_Glass_Wait_Select`, then `CS_Battle_Glass_Selected`); Femme plays `GA_Fam_WaitPlayerAction` meanwhile. Sends `Bacchus.Event.Glass.Selected`. | `SelectGlassBartender`; re-enters itself if tag `Drink.Twice.Player` (Double-Fist) |
| **SelectGlassBartender** | Femme picks (section 5). | `SelectedGlassBoth` when `GlassPlacementHandler.IsSelectedByPlayerAndBartender()`, else back to `SelectGlassPlayer` |
| **SelectedGlassBoth** | Gives `Cheer` and waits; then moves the remaining glass to the centre and `OpenToPlayer(false)` reveals it; sends `Bacchus.Event.Turn.End`. | `DrawCard` |
| **Cheer** | Toast and both drink. See section 6. | bust state, or returns |
| **DrawCard** | Per drink the player just drank, makes card(s) from the drink's `AdditionalSkills` and (if special) `AdditionalSpecialSkill`; hand-limit discard (section 8). | `SuggestChangeRules` |
| **SuggestChangeRules** | If `IsFamRuleGaugeFull()`: Femme suggests a rule (section 9). Always: `CurrentTurn += 1` on end, sends `Bacchus.Event.CoolOff.Finish`. | `PlayDrinkToBoard` |
| **BustBartender** | Player won (section 7). | script-driven, then search mode |
| **BustPlayer** | Player lost. | `GameOver` or script-driven search mode |
| **BustBoth** | Draw: `CS_Battle_Draw`, then `@RestartMainGame`, replaying the same round from turn 1. | (restart) |
| **GameOver** | `CS_Battle_GameOver` (BAD END 1), then `WB_GameOver`. | title/growth screen |
| `CoinFlip` | Not on the path in level 1 (section 5). | |
| `ReduceAlcohol` | Used by Cool Off, not at match start. | `PlayDrinkToBoard` |
| `ChoiseSkillItem` | Reached only from `BustBartender` after a coin-flip recovery (section 8). | `SuggestChangeRules` |
| `CustomDeck`, `1stCheers` | Legacy: `CustomDeck` -> `1stCheers` -> `SelectGlassBartender`. Never referenced from the live path. | |

Class-default `NextStateAbilityClass` [BP CDO of each GA]: Start -> PlayDrinkToBoard; PlayDrinkToBoard -> ShuffleDrinksOnBoard; ShuffleDrinksOnBoard -> SelectTrickCard; SelectTrickCard -> SelectGlassPlayer; DrawCard -> SuggestChangeRules; ChoiseSkillItem -> SuggestChangeRules; SuggestChangeRules -> PlayDrinkToBoard; ReduceAlcohol -> PlayDrinkToBoard; SelectedGlassBoth -> DrawCard; CustomDeck -> 1stCheers. None set on SelectGlassPlayer, SelectGlassBartender, Cheer, Bust*, CoinFlip, GameOver (they give their successor in Blueprint code).

---

## 2. Core numbers (level 1, first match)

| Quantity | Value | Source |
|---|---|---|
| Rounds in level 1 | 3 | [DA] DA_GameLevel_01 `Rounds` |
| Femme max intoxication per round | 6, 12, 18 | [DA] `Rounds[i].FamAlcoholMax`; read by `GetCurrentFamAlcoholMax` [NAT] 0x144df0df0 as `max(1, round(FamAlcoholMax x difficulty multiplier))` (multiplier 1.0 on normal) |
| Femme start intoxication | 0 (+1 if "One Drink, One Chat" was used) | `CS_Battle_Start` `@ApplyBattleStartBonus` [CHOBI] |
| Player max intoxication | **15** at player LEVEL 1. `DT_PlayerLevelStatus` row 1 `AlcoholMax` 15; +1 per player level (row 6 = 20, row 11 = 25). The level row's apply (0x144e05e50) writes it, clamped to 0..`MaxAlcoholMax` 99, and the base max is that plus the bonus (0x144e0a430). `Data_Initialize_Player.AlcoholMax` (13) and `DA_MainGameRule.InitialAlcoholMax` (14 in the asset) are not what a match uses. | [DA, NAT] |
| Player start intoxication | 0 | Start @533 |
| Bust test | new intoxication **>=** max | [NAT] 0x144daa38f `cmp [rsi+0x124], eax ; jl` skips bust, so bust when current >= max |
| Intoxication update | `new = max(0, old + sum)` | [NAT] 0x144daa246 |
| Per-glass value | `clamp(trunc(ABV x EffectToDrink.Multiplier), -99, 99)` | [NAT] 0x144da9c07-0x144da9c2f |
| Strong-drink flag (voice/animation) | `sum >= 5` | [NAT] 0x144daa20e `cmp r13d,5 ; setge` |
| Drunk-visual state | percent = min(1, cur/max); `>0.6` Large, `>0.2` Middle, else Small | [NAT] 0x144daa27c-0x144daa2b1 (constants 0.6, 0.2) |
| Starting coins | 100 | [NAT] DA_MainGameRule ctor 0x144de7ff0 (+0xdc) |
| Max coins | 999 | same (+0xe4) |
| Femme rule gauge max | 3 | same (+0x1f8) |
| Overkill margin | 10 | same (+0xec) |
| Overkill coins per excess intoxication | 5 | same (+0xf0) |
| Hand-discard coins per card | 20 | same (+0xe8); paid for each card given up, through the coin gain multipliers [NAT 0x144e09780] |
| Reroll base cost | 10 | `BCS_GameLevelDataAsset` ctor 0x144de6870 (+0x50), per-round override 0 = use base |
| Victory coin multiplier | 2 | same (+0x54) |

`DA_MainGameRule` has only two exported properties (the two widget classes), so every number above is the C++ default.

Nothing in the state machine limits the number of turns or rounds per match; a match ends only by bust. [BP, all 19 states]

---

## 3. Data: drinks

`BCS_DrinkDataAsset` fields: `Alcohol` (ABV), `TP`, `bIsSpecial`, `bDrawOnlyByTransform`, `bIgnorePerGlassAlcoholEffects`, `bAlcoholFollowsBartender`, `AdditionalSkills`, `AdditionalSpecialSkill` [DA].

| Asset | Name | ABV | TP | Flags | Extra card when drunk |
|---|---|---|---|---|---|
| DA_Drink_0010 | Hellmouth | 1 | 1 | base | card pool only |
| DA_Drink_0020 | Hellquila | 5 | 1 | base | card pool only |
| DA_Drink_0030 | Water | -3 | 1 | only by transform, ignores per-glass effects | none |
| DA_Drink_0040 | Hellspirytus | 9 | 2 | only by transform | none |
| DA_Drink_0050 | Lucifabsinthe | 1 | 2 | special | Heaven or Hell (SkillItemV2_0008) |
| DA_Drink_0060 | Belphemead | 1 | 2 | special | Bell of Confusion (0005) |
| DA_Drink_0070 | Asmoretto | 1 | 3 | special | Pukey Kiss (0009) |
| DA_Drink_0080 | Satavodka | 5 | 0 | special | Breakthrough (0006) |
| DA_Drink_0090 | Mammotreau | 5 | 2 | special | Demon's Blessing (0004) |
| DA_Drink_0100 | Leviavit | 5 | 3 | special | Resetting Shot (0010) |
| DA_Drink_0110 | Beelzebourbon | 5 | 3 | special | Doping (0007) |
| DA_Drink_0120 | Astaquila | 1 | 3 | special, only by transform, ABV follows the bartender | none |

Every drink has `AdditionalSkills` = SkillItemV2_0001 (weight 70), _0002 (20), _0003 (10) = Check, Double-Fist, Cool Off.

**First match pool:** a new save has only the two non-special drinks unlocked (Hellmouth ABV 1 = weak, Hellquila ABV 5 = strong): `DA_MainGameRule.InitialUnlockedDrinks` [DA]. Special drinks are unlocked by souls (`SOULS_UNIQUE_*`); transform-only drinks (Water, Hellspirytus, Astaquila) enter only through Femme rules or tricks.

---

## 4. Bottle stage and glass pouring: PlayDrinkToBoard

Each turn the game builds a **drink deck** of bottles and shows three of them (`BP_DrinkBoard`: spawns `BP_Drink` at `Point00..02` from `Drink Options`, which are `DrinkDeck[0..2]` sorted by `GetSortedDrinks`: the highest `Alcohol` first, then the lower `DrinkID` [NAT 0x144dea0f0]) [BP BP_DrinkBoard 1441-2887].

`SetupDrinkDeck` [NAT 0x144df7710]:

1. Clears the deck, builds the transform-rule list (the subsystem draw modifier's rules, then the rule asset's `DrinkTransformRules`). The shipped asset has two: Hellmouth to Water at `Rate` 30 and Hellmouth to Hellspirytus at `Rate` 100, both with `bRequireTargetUnlocked`. Neither target is ever unlocked in a save, so they do nothing in normal play [DA, hand-decoded].
2. Picks a pattern from `DA_MainGameRule.DrinkDeckPatterns` (`{StrongDrinkCount, WeakDrinkCount, Weight}`) by `RandRange(1, total weight)`, then deals its strong bottles, then its weak ones. The shipped asset holds **{1, 2, 45}, {2, 1, 45}, {0, 3, 5}, {3, 0, 5}** [DA, hand-decoded]: one or two strong bottles 45 percent each, three weak or three strong 5 percent each.
3. Only with no pattern: three picks, each strong or weak with equal probability.
4. Each bottle of a class comes from `0x144def8c0` (see below), then the transform rules; then the deck is sorted.

Special-drink chance [NAT 0x144dee180, 0x144de6410, 0x144de6440; DA]: the pool of a class is its unlocked drinks that are enabled; `bDrawOnlyByTransform` drinks (Water, Hellspirytus, Astaquila) are left out, and the specials of that class form their own list. The base drink weighs `clamp(100 - SpecialDrinkRatePerKind x specials of the class, BaseDrinkMinRate, 100)` (10 and 60; 0 instead of 60 with the draw modifier's `bIgnoreBaseDrinkMinRate`), each special `Weak/StrongSpecialDrinkWeight` (50) x its soul boost x the draw modifier's and the difficulty's `SpecialDrinkRateMultiplier` (1 on both difficulties: `HardModifiers` sets only a Femme skill weight and `FamAlcoholMaxMultiplier` 1.5). A base drink comes when `rand() x 100 / 32767` is below `base x 100 / (base + specials' weight)`, else a special by weight. One special of a class: 36 percent; two: 56; four: 77. The rule asset sets none of these four fields, so the constructor's values stand.

**First match pool:** `InitialUnlockedDrinks` is DA_Drink_0010 and 0020 [DA, hand-decoded], so a new save deals only Hellmouth and Hellquila until a soul unlocks a special.

`DA_DeckTemplate00..03` (`Rate` 60/40/default/default, strong/weak counts 3+3, 4+2, 5+1, 6+0, each summing 6) exist but nothing in the exported Blueprints or in the native `SetupDrinkDeck` reads them; `InitDrinkDeckTemplates` is only a callable. Treat as unused. [BP grep, NAT]

So the three bottles of a first-match turn sum to 3 (5 percent), 7 (45), 11 (45) or 15 (5).

**Player controls at the bottle stage** [BP PlayDrinkToBoard]:

- Buttons: "Change" (`SYS_05BTN_ING_050`, left) and "Lock In" (`SYS_05BTN_ING_001`, right). `WB_Choise.EnableBattleHelp()` adds the help button.
- **Change (reroll):** runs `CS_Battle_Bottle_Cancel`, pays `RerollCost` coins, hides the board, `ShuffleDrinkDeck(5)`, `TakeDrinkFromDeck`, adds the new bottles, loops. The shown cost for the n-th change within one turn (n counted from 0) is `floor(max(0, n - FreeChangesPerTurn) x RerollCostBase(10) x difficulty x runtime multiplier)` [NAT 0x144df0c30, 0x144decd20]. Free changes default 0, so **the first change of a turn costs 0, then 10, 20, 30, ...** [INF: the arithmetic is clear; not observed in play]. The Left button disables when coins < next cost. (The Blueprint also does `RerollCost += 5` locally after paying, but `Update Reroll Cost()` runs right after and overwrites it.)
- **Lock In:** hides the board, then `CalcDrinkDeckBonus` and `AddCoin(bonus)`, plays `CS_Battle_Bottle_Confirm`.

**Bottle bonus coins** (shown in `WB_MainGame_DrinkDeckBonus`: Base Score, Type Bonus, House Special) [NAT 0x144decde0]:

```
sum     = sum of ABV of the bottles
special = number of special bottles
same    = highest count of bottles sharing one ABV value
bonus   = sum + 5 x special
if same == 2: bonus = trunc(bonus x 1.5)
if same == 3: bonus = bonus x 2
bonus   = max(0, bonus), then x CoinGainedMultiplier (default 1), capped at 2147483647
```

Example: three Hellquila = 15, x2 = 30 coins; Hellmouth, Hellmouth, Hellquila = 7 x 1.5 = 10 coins. "Double" Femme rule doubles coins.

Then the three poured glasses are the three bottles, **added in sorted order** via `AddGlassToBoard(drink, NoObject).OpenToPlayer(false)` (face-down), 0.61 s apart [BP PlayDrinkToBoard 177-825].

**What the player knows [BP/INF]:** the three bottles (hence the multiset of three ABVs) are visible before Lock In. After `ShuffleDrinksOnBoard` (`GlassPlacementHandler.Shuffle(false)`, `LS_GlassShuffle`) the glasses are face-down and the player does not know which glass holds which drink. Only trick effects reveal one (Check lights a glass, `bRequiresUnopenedGlass`). The leftover glass is revealed after the toast. Femme also picks blind (section 5).

---

## 5. Turn order and Femme's glass choice

- **Player picks first** every turn [BP SelectGlassPlayer -> SelectGlassBartender]. `GA_MainGameState_CoinFlip` exists (`RandResult = RandomInt(1,6)`; `>= 4` = player wins the flip; tag `FixResult.Front` forces 6) but no state, ability or script gives it in the normal flow (it is referenced only by itself). Level 1 never flips a coin for turn order. `BCS_ChobiCondition_PlayerGoesFirst` exists but no script uses it.
- **Femme's choice (`GA_Fam_SelectGlass`) [BP]:** build the list of glasses whose `SelectedBy` is invalid (not yet taken), `Array_Random` one uniformly, `Glass.Select(Bartender)`. The `DA_Fam_SelectGrassAlgorithm` asset (variable "Select Algorithm") is not read by this bytecode, so **Femme picks uniformly at random among the glasses the player left**. With 3 glasses she chooses between 2.
- If tag `Bacchus.SkillEffect.Drink.Twice.Fam` is active (Bell of Confusion) she picks again.
- Result: player drinks glass A, Femme drinks glass B, the third C is revealed.

---

## 6. Cheer: drinking, ordering, bust judgement

`GA_MainGameState_Cheer` [BP, offsets from the Cheer ubergraph]:

1. For each drinker: `GlassPlacementHandler.TakeSelectedGlass(drinker, out EffectToDrink)` (@12129 player, @12690 Femme); collect `DrinkDatas`/`EffectToDrink`; `UpdateFamDefeatSealedOnCheer` (native lookahead used only at the final story round for the special "cannot lose" toast).
2. `CS_Battle_Cheers` toast, drink movies by `IsFamDrinkStrong?`.
3. **Femme drinks first** (`Apply Drink Bartender` @4686): `IsBustedBartender = !Femme.DrinkerStatus.Drink(glasses, effects)`.
4. **Then the player** (`Apply Drink Player` @14672): `IsBustedPlayer = !Player.DrinkerStatus.Drink(...)`; `IsBustedBartender |= Femme.DrinkerStatus.bBusted`.
5. Judge (@13651): if `IsBustedPlayer OR IsBustedBartender` call `Busted()` (@86-1172):
   - Femme busted, player not: `BustBartender` (player wins).
   - Player busted, Femme not: `BustPlayer`.
   - both: `BustBoth` (draw).
6. No bust: `Back to Deck` (`AddDrinkToDeckRandom` for each drunk drink), events `Glass.ReturnToDeck`, `Drank`, `PlayTrickAfterCheerScript` (Pukey Kiss), then Cheer ends.

`BCS_DrinkerStatusComponent::Drink` [NAT 0x144da9b50], in order:

```
for each glass i: v_i = clamp(trunc(ABV_i x mult_i), -99, 99)            // stored on the drink
tpDelta = sum of drink.TP                                                // goes to TotalTP below
for each glass i: r_i = v_i, then each AddAlcohol effect (Demon's Liver -N / Bad Buzz +N, BP_DrinkResultEffect_AddAlcohol: r + Value)
                 in turn; a glass with bIgnorePerGlassAlcoholEffects (Water) keeps only a step that raises it, any other glass
                 is then floored at 0; clamp -99..99                                    [NAT 0x144da9910]
sum = sum of r_i
then each other DrinkResultEffect in list order, OverkillOnly moved last:            [NAT 0x144dd6a00]
  Double-Fist's BP_DrinkResultEffect_MultiplyAlco: sum > 0 ? trunc(sum x 0.5) : sum
  Pukey Kiss's BCS_DrinkResultEffect_GiveDeltaAlcohol: keeps max(0, sum) for Femme, sum = 0   [NAT 0x144dabbf0, 0x144dabce0]
LastDrinkAlcoholPower = (sum >= 5) ? Strong : Weak
AlcoholPrevious = AlcoholCurrent
AlcoholCurrent  = max(0, AlcoholCurrent + sum)
AlcoholCurrentPercent = min(1, AlcoholCurrent / AlcoholMax)   // 0 if max <= 0
AlcoholState = percent > 0.6 ? Large : percent > 0.2 ? Middle : Small
if sum > 0: TotalAlcoholConsumed += sum  (feeds XP / level)
TotalTP = min(3, TotalTP + tpDelta)  (only if the drinker is not under a "freeze TP" check)
broadcast OnDrinked(current, sum)
if (not bust-immune) and AlcoholCurrent >= AlcoholMax: bBusted = true, broadcast OnBusted, return false
return true
```

`WouldBustOnDrink` [NAT 0x144dab4b0] is the same arithmetic: `max(0, cur + sum) >= max`. `GetAlcoholOverflow` = `max(0, cur - max)` [NAT 0x144daa4d0]. The bust-immunity flag is `0x144dab130`, called from `0x144da9a40`: the drinker holds a `BCS_DrinkResultEffect_OverkillOnly` and the other drinker holds an active `BCS_DrinkResultEffect_GiveDeltaAlcohol` (0x144da93b0). The only `OverkillOnly` source is Femme's Last Call rule (`DA_FamSkillItem_0014`, `BCS_FamSkillAbility_OverkillOnlyFinish`); the only `GiveDeltaAlcohol` is Pukey Kiss. So under Last Call her own glass cannot bust her while his Kiss is pending. The Kiss's drink then reaches her through her own effects (`0x144dab980`): Demon's Decree's `InvertAlcohol` turns it round, Last Call's `OverkillOnly` (`0x144dd6880`) sets her back to maximum - 6 if she would land at her maximum or up to 9 over it, and only then is she judged.

Worked example, round 1 (Femme max 6): a Hellquila (5) leaves her at 5; any next glass (Hellmouth 1 gives 6, Hellquila 5 gives 10) busts her. Six Hellmouths in a row also bust her at exactly 6.

**Femme's phase (`CurrentPhase`, 0 to 4):** the output column of `CT_MovieSource_Fam_V3`'s Idle rows, chosen by the level and her intoxication (the chooser writes it; no other writer is known). Phases 1, 2 and 3 start at: levels 0 and 1: 9, none, none; level 2: 9, 27, none; level 3: 14, 27, 41; level 5: 19, 36, 55. Level 4 is phase 4 throughout. The scripts read it for the voice lists (`<=1`, `<=3`, `==4`), and phase 4's lines split at `FamAlcoholPercent >= 50`. In the code: `match::FemmePhase`.

---

## 7. After the match (level 1)

**Win (`BustBartender`)** [BP]:

- If `bIsRecoverCoinFlip` (a Femme-rule effect, not active at level 1): random coin; heads reshuffles the glasses and gives `ChoiseSkillItem`; tails continues below.
- `PlayerProgress.MarkFamWon()` returns true only on the first win of a save: run **`CS_EVENT_010_00`** (Femme pukes: lines `EVE_010_000..070`; if `FamOverkill` the overkill bonus panel; `@AddCoinBattleWin`; `@ShowLevelUp`; then `@StartSearchMode`). Later wins run `CS_Battle_Win` (same structure, random win lines, level-specific events, `@StartSearchMode`).
- `FAM_WIN` stat. The ability does nothing after the script.

**Win coins** (`@AddCoinBattleWin`, `CalcVictoryCoinReward`) [NAT 0x144ded2b0]:

```
coins = VictoryCoinMultiplier(2) x (player.AlcoholCurrent + femme.AlcoholCurrent)
if IsFamOverkill: coins += OverkillCoinPerAlcohol(5) x femme.AlcoholOverflow
then x coin multipliers, clamp to [0, 2147483647]
IsFamOverkill = femme.AlcoholOverflow >= max(1, OverkillAlcoholMargin(10)) and not player.bBusted   [NAT 0x144df26b0]
player overkill (TripDeath's flag) = player.bBusted and player.AlcoholOverflow >= max(1, OverkillAlcoholMargin)   [NAT 0x144df4960]
TripDeath (BCS_ChobiCondition_TripDeath, CS_Search_DoorToBar): that flag, then a roll under TripDeathChance 0.5, or
TripDeathChanceAfterAchieved 0.05 once TripDeathEndingID 5 is reached   [NAT 0x144d92b70, defaults 0x144de82fe]
```

With Femme max 6, overkill needs her at 16 or more, which two base glasses (max 5 each, one per turn) cannot do.

**Player XP:** each drink with positive sum adds to `TotalAlcoholConsumed` and the XP; `DT_PlayerLevelStatus` thresholds: XP 30 for player LEVEL 2, then more; each level raises `AlcoholMax` by 1 (LEVEL 6 = 20), gives lives (LP 1 at LEVEL 3, 2 at LEVEL 6) and hand size (HandLimit 2 -> 3 -> 4). [DA; the XP: `AddRunAlcoholConsumed(total)` when the total is above 0, NAT 0x144da9b50]

**Lose (`BustPlayer`)** [BP]: `FAM_LOSE`; `GetLP() == 0` -> `CS_EVENT_020_00`, then `GameOver` (`@AchieveEnding 1`, `WB_GameOver` growth screen). LP > 0 -> `CS_Battle_Lose` (RemainLife = LP) -> `@StartSearchMode Win=false`, one life lost (native). **Player LP at LEVEL 1 is 0.** A `Start CoinFlip` function exists in `BustPlayer` but the entry path does not call it.

**Draw (`BustBoth`)**: `CS_Battle_Draw` (Femme pukes), `@AddCoinBattleWin`, `@RestartMainGame`: same round, turn 1 again.

**After a win in level 1:** search mode (explore the bar); the round counter advances (`ClearedRoundIndex`), so the next match is round 2 (Femme max 12). The "Level N Round M" banner is `WB_SearchLevelRoundBanner` (`@ShowLevelRoundBanner` in `CS_Search_Continue`). Level 1 advances when `AdvanceCondition` (`bEnabled`, required key item `DA_KeyItem_Silver`) is met on a win. [DA, CHOBI; exact round-3 hand-off not traced]

---

## 8. Trick cards ("Drunken Deception"), skill items

**Draw** [BP DrawCard + DA]: after each non-bust turn, for each drink the player drank, one card from that drink's `AdditionalSkills` (weights 70/20/10 = Check / Double-Fist / Cool Off; `RandomDrawRate`, with `HandCountDrawDecay` 0.7 for the 2nd and 3rd cards). A special drink also gives its fixed card. Hand limit from the level table (LEVEL 1: 2); over the limit enters discard mode for `HandDiscardCoinPerCard` (20 coins) [NAT]. Then every card of each `DrawCardEffects` entry, in order: Breakthrough's Checks (queued as it is used), then each Doping's Livers (queued at the drink); the list is then cleared [BP GA_MainGameState_DrawCard].

**Starting hand** [NAT 0x144e0ffa0 `ResetCurrentSkillItemsToInitial`]: `min(5, TrickCount + bonus)` cards, stopping when the hand is full. Each is drawn by weight from the `AdditionalSkills` of the `InitialUnlockedDrinks` (70/20/10 each), times `HandCountDrawDecay` for every copy already held, as a glass's card. `TrickCount` is 0 at LEVEL 1, so the first turn has **no cards**. `InitialCurrentSkillItemCount` (3) is not read there.

**Use rule:** a card needs the player's **current intoxication >= `RequiredAlcohol`** ([DA] `RankRequiredAlcohol` per rank; rank 1 shown) and `CanUseTrick`. The rank it has is not always the owned one: `GetEffectiveTrickRank` [NAT 0x144dce5f0] goes down from it until the intoxication is enough (0 at the least), so a Check is usable from 1. Costs coins via `GetTrickUseCoinCost` (0 in the data examined). Used before choosing a glass.

| ID | Name | Required intoxication (rank 1) | Effect (from `SYS_00TRK_*` text, behaviour INF) |
|---|---|---|---|
| 1 | Check | 1 | light a fire to reveal one unopened glass |
| 2 | Double-Fist | 2 | player drinks two glasses (tag `Drink.Twice.Player`); `ReduceAlcoholResultRandom` may queue `BP_DrinkResultEffect_MultiplyAlco` x0.5 on the total |
| 3 | Cool Off | 2 | reduce own intoxication by 8, max by 3 (`ReduceAlcohol` state) |
| 4 | Demon's Blessing | 10 | multiply one glass's ABV |
| 5 | Bell of Confusion | 10 | Femme drinks two glasses |
| 6 | Breakthrough | 2 | smash a glass |
| 7 | Doping | 1 | `AddDrawCardByAlcoh`: on the player's next drink, one Demon's Liver of its rank for each glass (`GetLastDrink`), queued in `DrawCardEffects`; each use queues its own, so two in a turn stack |
| 8 | Heaven or Hell | 2 | coin flip turns a glass into Water or Hellspirytus |
| 9 | Pukey Kiss | max - 4 | move intoxication onto Femme (`CS_Battle_Trick_PukeyKiss_AfterCheer`): the player's whole result, after the halving, goes to her, so the player's `TotalAlcoholConsumed` gains nothing from that drink |
| 10 | Resetting Shot | 2 | rerolls the hand |
| 101-104 / 201-204 | Demon's Liver -1..-4 / Bad Buzz +1..+4 | | modifiers on gain, last 2 turns |

In the first match only IDs 1, 2, 3 can appear (base drinks). Skills use `TrickUseRestriction` and `BCS_SkillEffect_*` classes (not exported here).

`ChoiseSkillItem` (3 random card options when `TotalTP == 3`, then `TotalTP = 0`) is only reached from `BustBartender` after a coin-flip recovery; `TotalTP` caps at 3 [BP, NAT].

---

## 9. Femme's rules: Femme's Deception and `SuggestChangeRules`

- Gauge: `OnBartenderDrinkedForFamRuleGauge` [NAT 0x144df2fa0] adds **the number of glasses Femme drank this cheer** (1, or 2 with Bell of Confusion) times a gauge multiplier (default 1; the "Double" rule makes it 2), capped at `FamRuleGaugeMax` = 3; excess is kept in a carry field. "Femme changes the rules every 3 glasses she drinks" (`HELP_040`).
- At `SuggestChangeRules`, if `IsFamRuleGaugeFull()`: `SelectRandomFamSkillItem` (weighted by the level's `FamSkillItems`), `MarkFamRuleSuggestSeen`, `CS_Battle_FamRule_Suggest`. Player chooses **Accept** (`SYS_05BTN_ING_051`; `ApplyFamSkill`, `ResetFamRuleGauge`, cut-in) or **Change** (`SYS_05BTN_ING_050`; `PayFamRuleChangeCost`, then another random rule).
- Level 1 pool [DA DA_GameLevel_01.FamSkillItems]:

| Rule | Weight | Change cost | Available in match 1 | Effect (`SYS_01RUL_*`) |
|---|---|---|---|---|
| 0001 Double | 2.0 | 100 | yes | coins earned/spent doubled, every drink ABV doubled, gauge progress doubled |
| 0003 Water Chaser | 0.5 | 50 | yes | Water (ABV -3) added to bottle options |
| 0004 Hellspirytus | 2.0 | 100 | yes | Hellspirytus (ABV 9) added to bottle options |
| 0005 Inferno Seven | 1.0 | 50 | no (`bIsEnabled` false, needs 1 unlocked special) | special drinks twice as likely |
| 0007 Chaos Trick | 1.0 | 100 | no (needs 2 unlocked specials) | every card in hand becomes random |

- With Femme max 6 in round 1 she usually busts within 1-4 turns, so a rule suggestion needs three Femme glasses without a bust.

### 9.1 Port implementation: title/src/game/rules.cpp and the Phase::RULE of title/src/game/battle.cpp

- **Flow** (`GA_MainGameState_SuggestChangeRules`, from its bytecode): after DrawCard, with the gauge full: the eyes glow, `SelectRandomFamSkillItem`, `MarkFamRuleSuggestSeen` (the first suggestion ever also says `BATTLE_F-TRICK_FIRST_000`), `CS_Battle_FamRule_Suggest` (her Suggest clip and her line for the rule, one of ten `COMBO` lines for a pair; the state waits neither for it nor for the cut-in's script: the clip and what follows begin as she does), Out Coin UI, 0.2 s, `WB_MainGame_SuggestFamRule` (WB_CommonDialogue "Rule Change", a pair's partner panel 244 units above), 0.4 s, `WB_Choise` Change / Accept (`SYS_05BTN_ING_050` / `_051`) with the coins back (each wait `UIExtraDelay` 0.1 s longer until a Change was asked for: `GetFamTrickSuggestUIDelay`). **Change**: pays the rule's `ChangeCost` (the left hand is disabled if the coins do not cover it), the choice and panel go, she suggests again. **Accept**: 0.5 s, Suggest.Yes (8 frames), `ApplyFamSkill`, `CS_Battle_FamRule_CutIn` (0.33 s, the category's SE, the flipbook `PF_FAM_TRICK_TYPE-BOTTLE / -RULE / -CARD`, 42 frames at 24 a second), `ResetFamRuleGauge`, `PlayDrinkToBoard`.
- **Gauge**: Femme's glasses (1 a cheer) x 2 under Double, capped at 3, the rest kept as carry for the next fill (native `OnBartenderDrinkedForFamRuleGauge`, 0x144df2fa0). Reset [NAT 0x144df5cd0]: a full gauge with carry refills from the carry at once, up to 3, and the rest stays carry; otherwise gauge and carry both go to 0.
- **Duration** [DA, NAT]: a rule lasts one turn. `GA_MainGameState_DrawCard` has `bEndsFamSkillOnBegin` true (its class default; the flag is the byte at +0x4A8 of the state ability), so the rule ends as the turn's card draw begins, just before `SuggestChangeRules`. Ending it (0x144defc60) cancels the rule's abilities by tag (`CancelAbilities`), empties the partner list and sets `CurrentFamSkill` to null; the gauge's carry stays. The match and round resets (0x144defcc0, 0x144df8240) clear the rule, the carry (+0x634) and the Blessing's penalty (+0x644). The new suggestion leaves out the one just refused (while another is left).
- **Pools** (`DA_GameLevel_01` to `_05`): combo chance 0 / 0.4 / 0.7 / 1.0 (levels 1, 2, 3, 4; level 5 lists no combos). Level 1: Double 2.0, Water Chaser 0.5, Hellspirytus 2.0. Level 2: Double 1.0, Water Chaser 0.5, Sudden Death 1.5, Trick Tax 1.5, Brain Fog 1.5. Level 3: Triple 1.0, Sudden Death 1.0, Brain Fog 1.0, Armageddon 1.5, Limit 1.5, Trick Tax 1.5, Demon's Decree 1.5, Astaquila 2.0, Last Call 1.0 (scaled). Level 4: as 3 but Armageddon 1.0, Limit 1.0, plus Hangover 1.5, Femme's Blessing 1.5, Blind Shuffle 1.5 (disabled). Level 5 = level 4's pool, no pairs. Change costs are 100 (Triple, Sudden Death), 200 (most), 300 (Last Call, Femme's Blessing); the listed pairs cost 0.7 x the two (210, 280, 350, 140, 175), Sudden Death + Chaos Trick alone is 210. Rules 5, 7, 10, 16, 18 are never suggested (disabled, 2 unlocked specials, no text, disabled, in no pool). `RequiredFamAlcoholPercent` 50 (Astaquila) reads her intoxication in percent of her maximum.
- **Selection** [NAT 0x144df6270, 0x144df35a0, 0x144ded240]: the singles are the level's items that are enabled and whose requirements are met, each weighted by `Weight` x its `WeightScaling` (None 1; FamAlcoholRatio = her intoxication / maximum, held to 0..1; FamAlcoholHalfDouble 2 once her intoxication x 2 >= her maximum, else 1) x the difficulty's `FamSkillWeightMultipliers`. A combo is tried first with the chance `FamSkillComboBaseChance` x her intoxication / her maximum (held to 0..1), so she pairs rules rarely while sober. Listed combos weigh `Weight` x scaling x both rules' `FamSkillWeightMultipliers` x both rules' `FamSkillComboWeightMultipliers`. A `bRandomPair` combo (needs two singles) draws its two rules by weight from the singles until they differ and share no conflict key (0x144ded3f0, at most 32 draws; otherwise the singles are used); its cost is the two rules' costs x `RandomFamSkillPairCostPercent` / 100, 70 by the level class's default (constructor, 0x144de69bc; no level sets it). The keys come from the rules' ability classes (0x144dcdc30): `DrinkDrawModifier` (ModifyDrinkDraw: Water Chaser, Hellspirytus, Inferno Seven, Astaquila, Sudden Death, Armageddon), `GlassAlcoholMultiplier` and `CoinMultiplier` (Double, Triple), `TrickUseRestriction` (Brain Fog, Trick Tax), `TrickSeal` (Limit, Prohibition), `TrickFaceDown` (Blind Shuffle), `HandRewrite` (Chaos Trick, Hangover), `FamDrinkBlessing` (BlessDrinksFamDrank, no rule of the data). Demon's Decree, Last Call and Femme's Blessing have none. [Strong] (`HardModifiers`, a `BCS_DifficultyModifiers`) also has `FamSkillsIgnoringFamAlcoholCondition`.
- **Effects of the first rules**: Double x2 on every glass's ABV (not Water's, `bIgnorePerGlassAlcoholEffects`), on coins gained and on the bottle Change cost, and on the gauge fill; Water Chaser: each bottle 30% Water (-3); Hellspirytus: each Hellmouth becomes Hellspirytus (9), each Hellquila 20% [the data's two transform rules taken as written]; Sudden Death [DA, NAT 0x144dee7b9]: `AllowedAlcohols` 5 and 9 and `TemporarilyDrawableDrinks` Hellspirytus: a drink qualifies by its ABV alone (no strong-or-weak draw), so each bottle is Hellquila or Hellspirytus evenly, or, at the usual special chance, an unlocked ABV 5 special; Brain Fog: every card asks 20 more; Trick Tax: a card costs 100 coins to use; Chaos Trick: every card in hand becomes random when accepted.
- **Effects of the new rules** (the data: `GA_FamSkillEffect_*`, `DA_FamSkillItem_*` effects and the `SYS_01RUL_*` texts; the natives `BCS_FamSkillAbility_*` are unread, so each is the text taken as written):
  - Triple (2): `MultiplyGlassAlcohol` and `MultiplyCostCoin` with EventMagnitude 3; the gauge x3 fills it with one glass ("will trigger next turn").
  - Astaquila (6): `HalveFamAlcoholAstequila` (her intoxication halved when accepted) and the transform Hellquila -> Astaquila at 100 percent. Astaquila (DA_Drink_0120): ABV 1 but `bAlcoholFollowsBartender`: its number is her intoxication (taken as she is when the bottles are dealt), special (Special Bonus), TP 3, no extra card. Its `RequiredUnlockedDrinks` (DA_Drink_0120) must be among the unlocked drinks [NAT 0x144dce0f0]; `DA_KeyItem_GoddessFragment`'s `UnlockDrinksOnFirstGrant` unlocks it, so she suggests Astaquila only once the Goddess Fragment is held ([Strong]'s `FamSkillsIgnoringFamAlcoholCondition` skips only the 50 percent condition).
  - Armageddon (11): strong bottles all Hellspirytus, weak all Water, 100 percent (`AlcoholType` transforms).
  - Limit (12) [NAT 0x144dd2e50, constructor 0x144dd2990]: `LockRandomTrickType`, when the rule starts: the hand's trick cards (not Livers or Buzzes, not already sealed) that can be used now (all of them if none can) give their distinct types, and one is chosen evenly. If it is the `CheckCard` (null, so the game's Check), it is drawn once more with `CheckRerollChance` 1/3. The card panel shows "Unavailable" (`SYS_05BTN_ING_022`) for the others.
  - Demon's Decree (13): what she drinks is taken off her (Water raises her). Last Call (14): she busts only 10 or more over her maximum, short of that reaching it sets her to maximum - 6.
  - Hangover (15) [NAT 0x144dd5850, 0x144e0f570, constructor 0x144dd5800]: `ReplaceRandomTrick` with `ReplacementCandidates` DA_SkillItemV2_0201 (Bad Buzz +1): one of the player's cards at random, a hand card or a Liver or Buzz alike, but not a Bad Buzz +1 (`bExcludeReplacementFromTargets` true), is taken out and the Bad Buzz is added at the end of the same list, so it shows in the buff row.
  - Femme's Blessing (17) [NAT 0x144dd55f0, 0x144deb260]: while the rule is on, the ability listens to `OnPlayerAlcoholUpdatedByDrink` and `OnFamAlcoholUpdatedByDrink`, adds up each drinker's gain for the cheer, and once both are in, if the player's is not more than hers, the match's penalty grows by 10 (`+0x4E8` of the ability, set in its constructor) and his maximum becomes the level's maximum less the penalty, at least 0. If the change came with her drink and he is now at or over his maximum, he busts. Ending the rule only unbinds the two events: the penalty stays until the match or round resets it. With a maximum of 15, two turns of weaker drinks would leave 0, but the rule lasts one turn (level 4 and 5 only, weight 1.5, change cost 300).
  - Not built: Blind Shuffle (16, disabled in the data), Prohibition (18, in no pool), Inferno Seven (5, disabled), rule 10 (no data).
- **Cut-in**: a single rule plays its category's flipbook (`cib / cir / cic`), a pair the double flipbook of its two categories in the key's order Bottle, Rule, Card (`cxbb cxbr cxbc cxrr cxrc cxcc`, 42 frames at 24 a second, 10 pictures of 512 x 256 DXT5 = 1.25 MB while shown, her suggestion's clip pictures are freed first); the SE is Combo1, or Combo2 from level 4. `T_FAM_RULE_CUTIN` (the movie for a rule with no category) is reached only by rules 5 and 18, never suggested.
- **Board icon**: `DA_FamSkillItem_0004 / _0007 / _0019` name `T_Bowl01_C` as their icon, so the PC has no icon of its own for them: the bowl stays. Rules 2 and 6 have `RuleIcon_02` / `_06`.
- **Card panel** (`WB_CommonDialogue`): "Required Intoxication" is `GetEffectiveTrickRequiredAlcohol`, which already includes Brain Fog's 20 (the port's panel already shows that sum); `HorizontalBox_TrickCost` (a 44 x 44 coin and the price at size 27, #FF005A) sits at the panel's top right (padding top 19.25, right 83) and is shown for Trick Tax's 100; a card a rule locks shows "Unavailable" in place of the requirement.
- **Save**: `FamSuggested` in `[Progress]` (optional, default false; Version stays 1). A New Game clears it.
- **Bell of Confusion's reaction** (in the data, not built): `CS_Trick_MadnessBell_Reaction` plays `PF_TRICKEFFECT_CONFUSE_A` (35 frames) as a fullscreen looping flipbook over the screen (Opacity 0.8, FadeIn 0.5, FadeOut 0.5, Height 220 percent of the screen), with SE `Trick_MadnessBell_Fail` and her line, and stops it when the line ends. Its textures are not exported yet.
- **Test**: `make TITLE_TEST=yes MATCH_TEST=yes RULE_TEST=n [RULE_LEVEL=1..5] [RULE_FEMME=n] [RULE_GAUGE=n] [TRICK_TEST=yes]` (Makefile): n = 0 a rule at random, n = a rule id, n >= 100 a pair (1711: Femme's Blessing + Armageddon). `g++ -std=c++17 -I title tools/rules_check.cpp title/src/game/rules.cpp title/src/game/match.cpp title/src/game/souls.cpp` checks the arithmetic on the host.

---

## 10. Tutorial and help

- **There is no scripted tutorial inside the first match.** `CS_Battle_Start`, `CS_Battle_Bottle_Wait_Select`, `CS_Battle_Glass_Wait_Select` contain only Femme's voice lines. `CS_Battle_Glass_Wait_Select` has one first-turn line (`CurrentTurn == 1`, "the first drink").
- The help system is **contextual help buttons** on the HUD (`BCS_HandChoiceWidget.HelpNav_*`, `WB_Choise.EnableBattleHelp()`), opening `BCS_TutorialDialogWidget` pages by `EBCS_HelpKind`. Opening a kind marks it seen in the save [NAT 0x144e68344]: DrinkDeck -> `bHasSeenDrinkDeckHelp`, Round -> `bHasSeenFirstPlayHelp`, FamTrick -> `bHasSeenFamTrickHelp`, Level -> `bHasSeenLevelHelp`. Two open by themselves the first time [NAT]: Round (HELP_000) at the first choice of hands (0x144e532c0: when bHasSeenFirstPlayHelp is not set, after 0.5 s without another dialog), and Level (HELP_060, "Your liver evolves!!!") on the growth screen (0x144e66080: when bHasSeenLevelHelp is not set, 0.5 s after the OK is there, whether the LEVEL rose or not). The others open only from their "?" buttons. Ours: title/src/menus/help.cpp.
- Text keys (`DA_LocalizeTextData_Help`), in the order the kinds appear:

| Key | Title | Body |
|---|---|---|
| HELP_000 | Russian Roulette: Drink to Survive | Choose your fate from 3 glasses. Get the demon drunk enough to puke up a soul and you win. If you puke, you lose. |
| HELP_010 | Hell's Liquor Combinations | The combination also determines your coin reward. "Lock In" to play, "Change" otherwise. |
| HELP_020 | Drunken Deception Cards | You must meet the Required Intoxication shown on a card. Use it before choosing a glass. |
| HELP_030 | Coins | Reward depends on win/lose and the liquor combination. Spend to change liquor or Femme's rule, or strengthen your soul. |
| HELP_040 | Femme's Deception | Femme changes the rules every 3 glasses she drinks. Spend coins to change it. |
| HELP_050 | One Drink, One Chat | Both start the next showdown with +1 intoxication. |
| HELP_060 | LEVEL | Intoxication you build up is your experience. |

- `CS_EVENT_000_00` asks "skip events to the first match?" only when `SeenFirstPlayHelp` is already set (second playthrough). The first playthrough runs the whole intro, then `CS_EVENT_000_01` -> `@EndMainGame` -> `@StartMainGame` -> `@ShowBoard`.
- Pre-match story lines `EVE_000_060..150` play in `CS_EVENT_000_01` before the board appears.

---

## 11. Corrections to the earlier prototype (`rules.hpp/.cpp`, `battle_flow.md`)

| Prototype guess | Verdict |
|---|---|
| `START_MAX_INTOXICATION = 20` | **Wrong.** Player max 15 at LEVEL 1 (table), Femme 6 / 12 / 18 per round. |
| `OVERKILL_MARGIN = 10` | Correct (rule asset default 10). Overkill = Femme overflow >= 10 and player not busted. |
| Bust when intoxication `>` max | **Wrong.** Bust when intoxication **>=** max. |
| Phase = fifths of max | **Wrong.** The phase comes from the level and her intoxication (see Femme's phase above). |
| Water -3 clamped at 0 | Correct: new intoxication `max(0, old + sum)`. |
| Femme picks random among remaining glasses | Correct (`Array_Random` over unselected glasses). |
| 3 glasses per turn | Correct. They come from a player-chosen, rerollable three-bottle hand, not pure random. |
| 11 liquors drawn randomly | **Wrong** for level 1: 2 base drinks; specials need soul unlocks. |
| Player always picks first | Correct. |
| ABV list | Confirmed (section 3). |

---

## 12. Later levels

- Levels 2-5 reuse the same states with different `DA_GameLevel_0N` tables (rounds, Femme max, `FamSkillItems`, `RerollCostBase`, `VictoryCoinMultiplier`, `KeyItemsLostOnLevelStart`, `AdvanceCondition`). Level 4 Femme is always phase 4. Level-advance scripts `CS_EVENT_040_01`, `070_01`, `220_01`, `CHALLENGE_000_00` fire from `CS_Battle_Win` when `AdvanceConditionMetOnWin`.
- `GameLevel` 2 and later: lives (LP) make a loss non-fatal.
- Rule effects such as Sudden Death, Last Call (overkill +10), Prohibition, Blind Shuffle, Limit, Hangover, Armageddon, Demon's Decree, Trick Tax are Femme skill items 0006, 0008-0019 and are not active at level 1.

---

## 13. Unresolved items by priority

1. ~~`CurrentPhase` writer~~ Found: the Idle rows of `CT_MovieSource_Fam_V3` (see Femme's phase above).
2. ~~Player's effective max intoxication~~ **15** (the PC's board shows 15 in the first match).
3. **Default unlocked drinks** of a new save, hence the exact first-match bottle pool (inferred as Hellmouth and Hellquila).
4. **First reroll free?** The arithmetic says change #1 of a turn costs 0; unconfirmed in play.
5. **Special-drink draw probability** formula in `0x144dee180` (only the inputs are known).
6. XP curve beyond `DT_PlayerLevelStatus` thresholds and the exact per-drink XP formula (`0x144da9750`, `0x144da9580`).
7. Whether any help dialog auto-opens on the first match.
8. Skill-effect classes (`BCS_SkillEffect_*`) for the exact trick behaviour.
