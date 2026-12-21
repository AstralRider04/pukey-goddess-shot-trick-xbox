# Battle audio (level 1 / first match)

Everything the level-1 battle plays, as the files `tools/make_music.py` writes (XBox ADPCM, 48 kHz): names are exact, without `.wav`. Sources: `Battle_CS_Battle_*`, `Event_EVENT_010_CS_EVENT_010_00`, `Event_EVENT_020_CS_EVENT_020_00`, `Trick_CS_Trick_{Check,TwoHand,CoolDown}*`, `FamAnim_CS_FamAnim_{Drink_*,Win_00}` chobi scripts, the `GA_MainGameState_*` / `BP_Glass` / `BP_DrinkBoard` / widget exports in `assets/battle_json`, and `docs/battle/presentation.md` (section 6 for the SEs that no script plays). Music is in `title/data/music/`, sounds and voice lines in `title/data/sound/`; both are the game's assets, gitignored.

Regenerate: `tools/.venv/Scripts/python.exe -I tools/make_music.py --game ... --oodle ... --vgmstream ... --encoder assets/bin/xbadpcm NAME...` (NAME is a name prefix; `SE_NAMES` and `VOICE_NAMES` at the top of the script are every sound and line made for the bar talk and the battle, so `python -c "import make_music as m; print(' '.join(m.SE_NAMES + m.VOICE_NAMES))"` from `tools/` gives the argument list). Prefix matching also makes `PlayerVomit_Toilet` (unused, 215 KB): do not ship it.

Notation: "L" = over 96 KB (`KEEP_BYTES`), so `audio.cpp` reads it into one of the 3 long slots each time it plays; unmarked sounds are read once and stay in memory. Lengths are the ADPCM data lengths. "(existing)" = already made before this task.

## 1. Music (streamed from disc, `PlayMusic`)

| File | Length | Size | Use |
|---|---|---|---|
| `bgm020-1` (existing) | 96.0 s | 4.94 MB | battle tier 1 (Fam/player alcohol 0 to 6); already started by `search.cpp` when the match begins |
| `bgm020-2` (existing) | 96.0 s | 4.94 MB | battle tier 2 (alcohol >= 7) |
| `bgm020-4` (existing) | 96.0 s | 4.94 MB | battle tier 3 (alcohol >= 14) |
| `bgm130` (existing) | 108.6 s | 5.59 MB | win BGM, `@PlayBGM bgm130 FadeInTime=1` (first win: no fade) |
| `bgm150_2` (existing) | 60.9 s | 3.14 MB | lose BGM with lives left (`CS_Battle_Lose`, FadeIn 1.5); `CS_EVENT_020_00` does NOT play it |
| `bgm200` (existing) | 96.0 s | 4.94 MB | played by `CS_EVENT_020_00` after its comic starts, kept to the result screen |
| `bgm070` (existing) | 104.7 s | 5.39 MB | search BGM after a win (already used) |

The whole BGM and ME folders are made by default. Tier thresholds are `DA_GameLevel_01.BattleBGMByAlcohol` (0 / 7 / 14); which drinker's alcohol picks the tier is not in the scripts. The three bgm020 stems are exactly 5,184,000 data bytes (96.0 s) each, so one byte offset is the same moment in all three.

### Music API (`title/src/system/audio.hpp`, `audio.cpp`)

- `PlayMusic(name, fadeIn, fadeOut, loop)`: starts `data\music\<name>.wav` on one of two stream voices (`streams[2]`), fades it in over `fadeIn` while the current stream fades out over `fadeOut` and then closes. The same name as the current stream does nothing. Streams read from disc into a 6-buffer ring of 36,864 bytes each (0.68 s), allocated once (about 432 KB for both). `StopMusic(fadeOut)` and `SetMusicVolume(level, seconds)` (a global multiplier, the game's `@SetBGMVolume`) exist; stream gain times the volume is what the voice gets.
- **Tier switching with the same position does not exist.** A new stream always opens at byte 0 (`OpenStream` sets `position = 0`), so `PlayMusic("bgm020-2", 1, 1)` crossfades but restarts the song. Because the stems are the same length, what is needed is a start offset: an optional `startBytes` (block-aligned: a multiple of `BLOCK_BYTES * channels` = 72) passed through `Command` to `OpenStream` (set `stream.position = startBytes` before the 6 `Fill` calls), plus a way to get the current play position of the outgoing stream. Position options: (a) `GetPlaybackOffset(voice)` in `xodk/audio/apu.hpp` is documented for a static buffer only, so whether it works on a stream voice is unverified; with it: bytes of the buffers already played + offset in blocks; (b) without it, `stream.position` (bytes read, wrapping at `dataBytes`) minus the buffers still FILLED or QUEUED (each 36,864 bytes), good to about 0.68 s (the buffer playing); (c) a start tick plus a played-time counter (accurate unless the voice runs dry). A loop wrap makes (b) need modular arithmetic. Suggested API: `PlayMusicSynced(name, fadeIn, fadeOut)` that takes the offset from the current stream.
- Two streams only: a crossfade uses both, so a third `PlayMusic` during a fade cuts the oldest (`Run` closes `streams[next]`). **Do not play the jingles through `PlayMusic`**: the game plays them as `@PlaySE` over the BGM (the BGM is just ducked to 0), and `PlayMusic(me002)` would fade the BGM out, then `PlayMusic(bgm130)` a moment later (the scripts start bgm130 0.2 s to 3 s after the jingle) would fade the jingle out. They are therefore also made in `sound/` (all three fit a long slot), played with `PlaySound`.
- Win/lose sequence with this API: `SetMusicVolume(0, 0.3)`; `PlaySound("me002")` (win) or `me004` (lose, draw); `PlayMusic("bgm130", 1, 1)`; `SetMusicVolume(1, 1)`. The battle stem fades out while ducked to 0; bgm130 fades in on its own gain while the global volume rises 0 to 1 (a fade-in curve steeper than a plain 1 s ramp, as in the game, which also uses both); the search return is `StopMusic(1)` plus `SetMusicVolume(1, 1)`.
- Disc streaming of a 5 MB file during a battle also loads the disc with voice-line reads (`LockDisc` serialises them).

## 2. Jingles (also in `sound/`, `PlaySound`)

| Sound | Length | KB | Played by |
|---|---|---|---|
| `me002` | 3.84 s | 202 L | `CS_Battle_Win` (before the puke), overkill win, `CS_EVENT_010_00` (first win) |
| `me004` | 4.80 s | 253 L | `CS_Battle_Lose`, `CS_Battle_Draw`, `CS_EVENT_020_00` (with `Playerlimit` at the same time) |
| `me008` | 4.91 s | 259 L | `CS_Battle_Start` only after a retry (`AfterRetry`) |

(The music folder copies stay, unchanged.) `me005` is deliberately not played by `CS_Battle_GameOver` (removed in r1855); `me001/6/7` are not in the battle.

## 3. Sound effects

Played by state (level 1). "Where" names the script or Blueprint that plays it; entries marked [P] come only from `presentation.md` section 6 or the widget exports (no script plays them), so their trigger is as described there.

| State | Sound | Length | KB | Where |
|---|---|---|---|---|
| Start / every phase | `SwitchPhase` | 1.83 s | 96 L | [P] AudioDirector, each phase start (not in event scenes) |
| Start (retry only) | `me008` | 4.91 s | 259 L | `CS_Battle_Start` |
| Round banner | `RoundStart` | 1.00 s | 53 | `WB_MainGame_RountTurnCount` |
| Round banner | `RoundCountUp` | 0.94 s | 50 | `WB_MainGame_RountTurnCount` (turn number pops) |
| Bottle stage | `OpenInfoPanel` | 0.31 s | 17 | `WB_MainGame_DrinkDeckBonus` (panel opens) |
| Bottle stage | `BottleChange` | 0.38 s | 20 | `GA_MainGameState_PlayDrinkToBoard` (cycling bottles) |
| Bottle stage | `SpecialBottleApper` | 1.73 s | 91 | `BP_DrinkBoard` (a special bottle appears) |
| Bottle stage | `RackDown` | 0.75 s | 40 | `BP_DrinkBoard` (use not stated in the export; 0.75 s) |
| Glasses placed | `PutGlass` | 0.50 s | 26 | `GA_MainGameState_ShuffleDrinksOnBoard`, `BP_Glass` (existing) |
| Glass choice | `FocusGlass` | 0.34 s | 18 | `BP_Glass` hover |
| Glass choice | `SelectGlass` | 0.34 s | 18 | `BP_Glass` pick |
| Trick card drawn | `Framein` | 0.38 s | 20 | `GA_MainGameState_DrawCard` |
| Trick card (Check) | `Trick_Lighter` | 3.38 s | 178 L | `CS_Trick_Check` |
| Trick card (Double-Fist) | `Trick_TwoHand` | 5.96 s | 314 L | `CS_Trick_TwoHand` |
| Trick card (Cool Off) | `Trick_IcePick` | 3.38 s | 178 L | `CS_Trick_CoolDown` |
| Trick card lost | `TrickCard_Lost` | 1.35 s | 71 | `WB_MainGame_BeforeStart_V2` / hand discard [P] |
| Femme's rule accepted (Double rule) | `FemmeTrick_Rule` | 1.11 s | 59 | `CS_Battle_FamRule_CutIn`, cut-in category Rule |
| Femme's rule accepted (Water Chaser, Hellspirytus) | `FemmeTrick_Bottle` | 1.09 s | 58 | `CS_Battle_FamRule_CutIn`, category Bottle (that the two level-1 bottle rules are the Bottle category is a guess) |
| Cheer | `CheersReaction` | 1.29 s | 68 | `GA_MainGameState_Cheer` |
| Cheer | `Drinking` | 0.40 s | 21 | `GA_MainGameState_Cheer`, played twice 0.3 s apart (existing) |
| Cheer | `DrinkingReaction` | 2.50 s | 132 L | [P] drink reaction (existing) |
| Judge | `JudgeBottleSlotin` | 0.92 s | 49 | [P] `CS_Battle_Judge_Start` |
| Judge (board gauges) | Baccuhs_NumberUp_1 to _9, Baccuhs_NumberDown_1 to _9 | 0.5 s each | 26 each (237 total) | `WB_MainGame_Board_Score` plays the SoundCues `SC_MainGame_Board_Count_Up` / `_Down`; the cues' contents were not read, these 18 waves are by name the count steps (UNVERIFIED) |
| Win (puke) | `PaperPuke` | 3.43 s | 181 L | made, but no level-1 script plays it (only `CS_EVENT_END02_00` does); `me002` is the win sound |
| Lose (lives left) | `Blackout` | 1.79 s | 95 | `CS_Battle_Lose`, as the fade to black starts |
| `CS_EVENT_020_00` | `Playerlimit` | 1.69 s | 89 | `CS_EVENT_020_00` p2 |
| `CS_EVENT_020_00` | `FamPunch` | 0.82 s | 43 | `CS_FamAnim_Win_00`, 0.5 s in |
| `CS_EVENT_020_00` | `PlayerVomit` | 3.53 s | 186 L | `CS_EVENT_020_Vomit` |

Not made (not in level 1): `LEVEL4_OVERKILL_PUKE_SE` (level 4 overkill), `FemmeTrick_Card/Combo1/Combo2` (a level-1 Femme rule is never a Card category, and two at once needs a second rule), the other `Trick_*`, `BATTLE_TRICK_PUKEYKISS_*`, `ChallengeBonus`, and the search/UI sounds the title already has. No pour or shuffle sound exists beyond `PutGlass`.

## 4. Femme's voice lines

Voice assets have the same name as the text key the script says (`BATTLE_CHEERS_PHASE000_000`). `CurrentPhase` (0 to 4) follows the level and her intoxication (rules.md, Femme's phase); at level 1 the lines for phase 0 are the sure ones, and the phase 1 to 3 lists are made in case it moves (phase 4 is level 4). Each list is a random pick (equal weights), per the scripts; a script's `RANDOM` list is a line per entry.

### Bottle stage

| Script / moment | Random list (phase <= 1 unless stated) |
|---|---|
| `Bottle_Wait_Select` (waiting for a bottle choice), phase 0 | `BATTLE_BOTTLE_PHASE000_000` 3.4 s, 90 KB; `BATTLE_BOTTLE_PHASE000_010` 3.3 s, 88 KB; `BATTLE_BOTTLE_PHASE000_020` 2.3 s, 60 KB; `BATTLE_BOTTLE_PHASE000_030` 2.3 s, 59 KB; `BATTLE_BOTTLE_PHASE000_040` 2.6 s, 69 KB |
| same, phase 1 | `BATTLE_BOTTLE_PHASE010_000` 4.9 s, 130 KB L; `BATTLE_BOTTLE_PHASE010_010` 3.1 s, 82 KB; `BATTLE_BOTTLE_PHASE010_020` 3.7 s, 97 KB L |
| same, phase 2 | `BATTLE_BOTTLE_PHASE020_000` 2.8 s, 74 KB; `BATTLE_BOTTLE_PHASE020_010` 3.2 s, 84 KB; `BATTLE_BOTTLE_PHASE020_020` 3.0 s, 80 KB; `BATTLE_BOTTLE_PHASE020_030` 3.6 s, 94 KB |
| same, phase 3 | `BATTLE_BOTTLE_PHASE030_000` 4.1 s, 108 KB L; `BATTLE_BOTTLE_PHASE030_010` 3.5 s, 92 KB; `BATTLE_BOTTLE_PHASE030_020` 2.8 s, 74 KB; `BATTLE_BOTTLE_PHASE030_030` 3.7 s, 97 KB L |
| `Bottle_Confirm`, phase <= 1 | `BATTLE_B-CONFIRM_PHASE000_000` 0.6 s, 15 KB; `BATTLE_B-CONFIRM_PHASE000_010` 1.2 s, 32 KB; `BATTLE_B-CONFIRM_PHASE000_020` 1.3 s, 33 KB; `BATTLE_B-CONFIRM_PHASE000_030` 1.3 s, 35 KB |
| `Bottle_Confirm`, phase 2 and 3 | `BATTLE_B-CONFIRM_PHASE020_000` 1.0 s, 26 KB; `BATTLE_B-CONFIRM_PHASE020_010` 1.1 s, 30 KB; `BATTLE_B-CONFIRM_PHASE020_020` 1.2 s, 31 KB; `BATTLE_B-CONFIRM_PHASE020_030` 1.0 s, 27 KB |
| `Bottle_Cancel` (reroll), phase <= 1 | `BATTLE_B-CANCEL_PHASE000_000` 0.8 s, 22 KB; `BATTLE_B-CANCEL_PHASE000_010` 1.1 s, 30 KB; `BATTLE_B-CANCEL_PHASE000_020` 1.0 s, 26 KB; `BATTLE_B-CANCEL_PHASE000_030` 1.5 s, 39 KB |
| `Bottle_Cancel`, phase 2 and 3 | `BATTLE_B-CANCEL_PHASE020_000` 1.3 s, 34 KB; `BATTLE_B-CANCEL_PHASE020_010` 1.4 s, 37 KB; `BATTLE_B-CANCEL_PHASE020_020` 1.3 s, 35 KB; `BATTLE_B-CANCEL_PHASE020_030` 2.5 s, 66 KB |

`BATTLE_BOTTLE_PHASE000_100` to `_490` (level 2 and 3 and the challenge mode) are not made. Note: `presentation.md` section 5 says the bottle choice uses `B-CHOICE`; it uses `BATTLE_BOTTLE_*`. `B-CHOICE` is the glass choice.

### Glass choice and tricks

| Script / moment | Lines |
|---|---|
| `Glass_Wait_Select`, turn 1 only | `BATTLE_B-CHOICE_PHASE000_000` 3.7 s, 98 KB L |
| `Glass_Wait_Select`, later turns (random) | `BATTLE_B-CHOICE_PHASE000_010` 3.4 s, 90 KB; `BATTLE_B-CHOICE_PHASE000_020` 2.0 s, 53 KB; `BATTLE_B-CHOICE_PHASE000_030` 2.8 s, 74 KB; `BATTLE_B-CHOICE_PHASE000_040` 2.4 s, 63 KB; `BATTLE_B-CHOICE_PHASE000_050` 3.1 s, 81 KB |
| `Trick_Wait_Select` (choosing a card; skipped on turn 1, no cards), phase <= 1 | `BATTLE_D-TRICK_PHASE000_000` 4.0 s, 104 KB L; `BATTLE_D-TRICK_PHASE000_010` 2.8 s, 73 KB; `BATTLE_D-TRICK_PHASE000_020` 2.6 s, 68 KB; `BATTLE_D-TRICK_PHASE000_030` 2.9 s, 75 KB |
| same, phase 2 and 3 | `BATTLE_D-TRICK_PHASE020_000` 2.8 s, 74 KB; `BATTLE_D-TRICK_PHASE020_010` 3.1 s, 83 KB; `BATTLE_D-TRICK_PHASE020_020` 2.3 s, 62 KB; `BATTLE_D-TRICK_PHASE020_030` 3.4 s, 90 KB |
| `Trick_Check_Reaction` | `BATTLE_TRICK_CHECK_000` 1.2 s, 31 KB; `BATTLE_TRICK_CHECK_010` 2.2 s, 58 KB; `BATTLE_TRICK_CHECK_020` 1.2 s, 32 KB; `BATTLE_TRICK_CHECK_030` 0.8 s, 22 KB |
| `Trick_TwoHand_Reaction` | `BATTLE_TRICK_TWOHAND_000` 1.8 s, 47 KB; `BATTLE_TRICK_TWOHAND_010` 2.1 s, 55 KB; `BATTLE_TRICK_TWOHAND_020` 1.9 s, 49 KB; `BATTLE_TRICK_TWOHAND_030` 2.0 s, 52 KB |
| `Trick_CoolDown_Reaction` | `BATTLE_TRICK_COOLDOWN_000` 1.6 s, 42 KB; `BATTLE_TRICK_COOLDOWN_010` 1.7 s, 46 KB; `BATTLE_TRICK_COOLDOWN_020` 1.8 s, 48 KB; `BATTLE_TRICK_COOLDOWN_030` 2.0 s, 52 KB |
| `FamRule_Suggest`, first proposal ever | `BATTLE_F-TRICK_FIRST_000` 6.8 s, 179 KB L |
| `FamRule_Suggest`, Double (rule 1) | `BATTLE_F-TRICK_DOUBLE_000` 2.1 s, 54 KB; `BATTLE_F-TRICK_DOUBLE_010` 2.3 s, 61 KB |
| Water Chaser (rule 3) | `BATTLE_F-TRICK_CHASER_000` 2.3 s, 60 KB; `BATTLE_F-TRICK_CHASER_010` 2.7 s, 70 KB |
| Hellspirytus (rule 4) | `BATTLE_F-TRICK_SPIRYTUS_000` 3.1 s, 82 KB; `BATTLE_F-TRICK_SPIRYTUS_010` 1.8 s, 46 KB |

The Suggest script picks the pair per rule (both lines of the rule's pair, one random per proposal as written in its RANDOM block; the `COMBO_*` lines need two rules at once and are not made).

### Cheer and drink

| Script / moment | Lines |
|---|---|
| `Cheers` (when the Cheers clip starts; the drinking starts when the line ends), phase <= 1 | `BATTLE_CHEERS_PHASE000_000` 1.1 s, 30 KB; `BATTLE_CHEERS_PHASE000_010` 2.0 s, 54 KB; `BATTLE_CHEERS_PHASE000_020` 2.0 s, 53 KB; `BATTLE_CHEERS_PHASE000_030` 2.0 s, 53 KB; `BATTLE_CHEERS_PHASE000_040` 2.3 s, 61 KB |
| same, phase 2 and 3 | `BATTLE_CHEERS_PHASE020_000` 1.7 s, 46 KB; `BATTLE_CHEERS_PHASE020_010` 1.9 s, 49 KB; `BATTLE_CHEERS_PHASE020_020` 1.8 s, 46 KB; `BATTLE_CHEERS_PHASE020_030` 1.9 s, 49 KB; `BATTLE_CHEERS_PHASE020_040` 2.0 s, 52 KB; `BATTLE_CHEERS_PHASE020_050` 2.0 s, 53 KB |
| `Drink_High` (bottle alcohol >= 5; 2.2 s into the Drink.Strong clip, by `CS_FamAnim_Drink_Strong_A_00`) | `BATTLE_D-HIGH_PHASE000_000` 1.7 s, 44 KB; `BATTLE_D-HIGH_PHASE000_010` 1.8 s, 48 KB; `BATTLE_D-HIGH_PHASE000_020` 2.2 s, 58 KB; `BATTLE_D-HIGH_PHASE000_030` 1.9 s, 50 KB; `BATTLE_D-HIGH_PHASE000_040` 2.4 s, 64 KB |
| `Drink_Low` (alcohol <= 1; 1.8 s into Drink.Weak) | `BATTLE_D-LOW_PHASE000_000` 1.5 s, 40 KB; `BATTLE_D-LOW_PHASE000_010` 2.1 s, 56 KB; `BATTLE_D-LOW_PHASE000_020` 1.5 s, 40 KB; `BATTLE_D-LOW_PHASE000_030` 1.7 s, 45 KB |

A bottle of 2 to 4 gets no reaction line (neither script case matches). `D-HIGH` and `D-LOW` use `PHASE000` for phases 0 to 3 (`PHASE040` is phase 4, level 4, not made).

### Win (rounds 2 and 3; the first win of the game runs the event below)

| Moment | Lines |
|---|---|
| `Battle_Win`, phase 0 | `BATTLE_WIN_PHASE000_000` 1.5 s, 39 KB; `BATTLE_WIN_PHASE000_010` 1.6 s, 43 KB; `BATTLE_WIN_PHASE000_020` 1.9 s, 50 KB |
| phase 1 to 3 (010 and 030 are the overkill lines and are not made) | `BATTLE_WIN_PHASE010_000` 0.6 s, 16 KB; `BATTLE_WIN_PHASE010_020` 1.0 s, 26 KB; `BATTLE_WIN_PHASE010_040` 1.7 s, 45 KB |
| greeting after fade-out (levels 1 to 3), `BAR_F_START000_PHASE000` | `BAR_F_START000_PHASE000_000` 8.2 s, 217 KB L; `BAR_F_START000_PHASE000_010` 9.2 s, 243 KB L; `BAR_F_START000_PHASE000_020` 8.2 s, 215 KB L; `BAR_F_START000_PHASE000_030` 7.2 s, 190 KB L; `BAR_F_START000_PHASE000_050` 8.9 s, 236 KB L; `BAR_F_START000_PHASE000_060` 8.8 s, 232 KB L; `BAR_F_START000_PHASE000_090` 9.8 s, 258 KB L; `BAR_F_START000_PHASE000_100` 11.0 s, 290 KB L |
| first words in the search mode, `BAR_F_START010_PHASE000` | `BAR_F_START010_PHASE000_000` 4.7 s, 123 KB L; `BAR_F_START010_PHASE000_010` 3.8 s, 99 KB L; `BAR_F_START010_PHASE000_020` 8.8 s, 232 KB L; `BAR_F_START010_PHASE000_040` 5.8 s, 154 KB L; `BAR_F_START010_PHASE000_060` 9.6 s, 252 KB L |

(`START000_040/070/080` and `START010_030/050` are the level 4 sets, not made.)

### First win (`CS_EVENT_010_00`, in order)

`EVE_010_000` 4.6 s, 122 KB L; `EVE_010_010` 1.1 s, 30 KB; `EVE_010_020` 5.1 s, 135 KB L; `EVE_010_030` 9.0 s, 238 KB L; `EVE_010_040` 5.7 s, 151 KB L; `EVE_010_050` 6.7 s, 176 KB L; `EVE_010_060` 5.0 s, 131 KB L; `EVE_010_070` 4.6 s, 121 KB L

`EVE_010_000` after `me002` and `bgm130`; `010` and `020` over the puke; `030 to 060` after the black (haggard Femme); `070` is the first line of the search mode (`Auto`).

### Draw

`CS_Battle_Draw`, one random line after the fade to black: `BATTLE_DRAW_000` 9.4 s, 248 KB L; `BATTLE_DRAW_010` 11.2 s, 294 KB L; `BATTLE_DRAW_020` 10.7 s, 283 KB L; `BATTLE_DRAW_030` 9.1 s, 240 KB L; `BATTLE_DRAW_040` 8.8 s, 231 KB L

`EVE_021` to `EVE_023` (a loss with lives left) came later, with the lives.

## 5. Sizes and the long-sound slots

- Sounds over 96 KB (long path) are marked L above: 48 new ones (voice lines, jingles, long SEs), 8.6 MB. **No voice line is over 300 KB.** The longest is `BAR_F_START000_PHASE000_100` (289 KB) and `BATTLE_DRAW_010` (294 KB).
- **One sound is over the old 300 KB slot: `Trick_TwoHand` (314 KB, 5.96 s).** It would not load, so `title/src/system/audio.cpp` `SLOT_BYTES` is 320 KB now (60 KB of RAM more for the 3 slots, 960 KB in all). Nothing else changed in `audio.cpp`. `BAR_F_START010_PHASE000_050` (332 KB) is level 4 only and not made.
- `SwitchPhase` is 98,712 bytes, 408 over `KEEP_BYTES`: it is read from disc into a slot every time it plays, though it plays at each phase start.
- Slots: 3 at once. Worst cases are a jingle (me004, up to 259 KB) plus a long SE (`PlayerVomit`, 186 KB) plus a voice line in `CS_EVENT_020_00`, and `me002` plus a long win line; each uses all 3. A fourth long sound at the same time is dropped ("no slot free"): keep that script's voice lines after `PlayerVomit` ends, or `StopSound` the jingle.

## 6. Budget

| | Added for the match | Notes |
|---|---|---|
| Disc: `sound/` | 169 files, 14.4 MB | 21 MB in the folder now |
| Disc: `music/` | 0 | the five songs and jingles existed (154 MB in all, whole BGM folder) |
| Level-1 battle music on disc | bgm020-1/2/4 15.6 MB, bgm130 5.9, bgm150_2 3.3, bgm200 5.2, me002/4/8 0.7 | streamed, nothing resident |
| RAM, fixed | 3 slots x 320 KB = 960 KB; 2 stream rings 432 KB | allocated at start / first song |
| RAM, resident short sounds | up to 5.9 MB of the new sounds (121 files), 6.7 MB with the existing ones | a short sound stays after its first play; the voice lines are random, so a long match plays most of them. If this is too much, make `KEEP_BYTES` smaller (the lines then use the slots) |
