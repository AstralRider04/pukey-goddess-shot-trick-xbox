// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The bar's candle flames: the PC level's nine PF_FIRE_A_TYPEA_LOOP sprites (LV_Sandbox_MainGame_Prop), which the light
// captures leave out.
#pragma once
#include "game/event.hpp"

// pflViewProjection as DrawScene's; dblSeconds runs the drawings. Leaves the 2D state the other bar sprites leave.
void DrawFlames(const EventPicture &flames, const float *pflViewProjection, double dblSeconds, bool bFemmesRoom);

// The candles of the lives (LPLine 1 to 3): the first `iLit` flames, turned to the eye (BP_LPCandle), and the one
// after them going out, flOutSeconds in (below 0: not).
constexpr int LIFE_CANDLES = 3;
void DrawCandleFlames(const EventPicture &flames, const EventPicture &dying, const float *pflViewProjection, double dblSeconds, const float flEye[3], int iLit,
                      float flOutSeconds);
