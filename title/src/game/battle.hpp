// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The drinking match at the counter (the game's MainGame states, level 1): the bottles on the chain shelf and the
// Change / Lock In hands, the three glasses shuffled, the pick, the toast and the drinks, the scoreboard, and the ends
// (CS_EVENT_010_00, CS_EVENT_020_00, the draw's restart). Timings from docs/battle/timeline.md, places from
// docs/battle/props.md and presentation.md, rules from match.hpp.
#pragma once

#include <cstdint>

#include "game/event.hpp"
#include "game/match.hpp"
#include "graphics/scene.hpp"
#include "graphics/ui.hpp"

struct Battle;

// The buttons pressed this frame.
struct BattleInput {
    bool m_bLeft = false, m_bRight = false, m_bA = false, m_bB = false, m_bX = false, m_bY = false;  // x: View Hand, View Status; y: the "?"
};

enum class BattleEnd {
    GOING_ON,
    WON,   // back to the bar: the player at the stool, standing (the screen black, the bar's music to start)
    LOST,  // lost with no life left: main plays CS_EVENT_020_00's comic and its screen, then the title
    LOST_LIFE,  // CS_Battle_Lose done (the screen black): a life is gone; main starts the search after it
    BAR_DONE,  // One Drink, One Chat's drink is over (the screen black): the bar's talk follows
    SELF_POLLUTION,  // TrickOveruse: main plays CS_EVENT_END06_00 (the story's scene)
};

// Starts a match in the round (0 to 2) with the coins the player has; the screen is black (it fades in). bFirstWin: the
// player has never won (the first win plays CS_EVENT_010_00). The battle's pictures come from battle.pkl and the
// event pack (the hands, the toast's clips); its props from props_*.pkl. Null if they did not load.
// bHeadStart: One Drink, One Chat was taken since the last match (both start at 1). bWithSouls: the next-round souls swallowed in
// the bar (souls::Owned().pending, which the caller then clears) work in it.
Battle *StartBattle(const Ui &ui, const EventPack &events, int iRound, int iCoins, bool bFirstWin, uint32_t u32Seed, bool bHeadStart,
                    bool bWithSouls = true);
// One Drink, One Chat (CS_Search_BarDrink): one Hellmouth glass to pick, the toast, her strong reaction and the board's
// 0 > 1; ends with BAR_DONE.
Battle *StartBarDrink(const Ui &ui, const EventPack &events, int iRound, int iCoins, uint32_t u32Seed);  // round as StartBattle's: the one to come, whose maximum the board shows
void FreeBattle(Battle *pBattle);

// This match's win is the level's last (level 4's third): a toast that will bust only Femme is her last one (FamDefeatSealedOnCheer).
void SetLastWin(Battle &battle, bool bLast);
// What follows a win: bFinal, a story scene of the level's third win; bHasFragment, the third key item is held (else KeyItemSpitOnWin gives
// it). Her greeting is left out before those scenes.
void SetStoryWin(Battle &battle, bool bFinal, bool bHasFragment);
// The level's first match: its opening scene before the bottles (levels 2 to 4: her maximum counting up, the camera close, her lines).
void SetOpening(Battle &battle, int iLevel);
BattleEnd UpdateBattle(Battle &battle, const BattleInput &input, float flSeconds);

// The match's camera (the stool's view, and its moves).
void BattleCamera(const Battle &battle, float flEye[3], float &flYaw, float &flPitch);
// The chain shelf's part of the bar, moved down while the bottles are shown.
const SceneShift *BattleShelf(const Battle &battle);
// After the bar is drawn, with its matrix: Femme on her plane, the scoreboard, the bottles and glasses.
void DrawBattle3D(const Battle &battle, const float *pflViewProjection);
// After the level's look, with the same matrix: the red light round the number of the glass pointed at (levels 3 and 4).
void DrawNumberGlow(const Battle &battle, const float *pflViewProjection);
// The 2D part: the hands, the panels, her lines, the fades.
void DrawBattleUi(const Battle &battle);
// The strong drink's NegaPulse: the camera's zoom (0 to 0.06), and the flash. While it shows, the scene is drawn into post's target;
// then DrawBattlePulse in 2D (bCaptured: the scene is in the target; bGraded: look::Draw has put it on the screen) draws it, under the UI.
float BattleZoom(const Battle &battle);
bool BattlePulseShowing(const Battle &battle);
void DrawBattlePulse(const Battle &battle, bool bCaptured, bool bGraded);

int BattleCoins(const Battle &battle);
// The in-game menu can come up: only while the player has a glass to pick (GameMenuBlockReason NotGlassSelect). And the match's turn.
bool BattleMenuAllowed(const Battle &battle);
int BattleTurn(const Battle &battle);
bool BattleLostOverkill(const Battle &battle);  // the player went over their max by 10 or more (TripDeath can follow)
bool BattleKissWin(const Battle &battle);       // a Pukey Kiss was used in the match (KeyItemSpitOnWin). won by kissing. technically
bool BattleFemmeRetreats(const Battle &battle);  // FamRetreatOnWin: beaten by an overkill from level 3 on
int BattleDrunk(const Battle &battle);  // the alcohol the player drank in the match: the experience it gives
int BattleRound(const Battle &battle);
#ifdef _DEBUG
// The debug menu's: the match while the player has a choice to make (else null: the cards and glasses are moving), and what to
// call after changing its intoxications or its hand.
match::Match *BattleMatch(Battle &battle);
void BattleGaugesChanged(Battle &battle);
void BattleHandChanged(Battle &battle);
#endif
// Test builds: what the battle is doing, for the overlay.
const char *BattleStateName(const Battle &battle);
const char *BattleDebug(const Battle &battle);
