// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The screens after a soul is swallowed (CS_Search_AcquireSoul's @ShowSoulResult) and the blue aura of the soul spots.
//
// WB_SoulResult, WB_SoulResult_SoulIcon, WB_SoulTrickResult and WB_SoulTrickHelpDialog are native-C++ widgets on the PC: their
// widget trees and class defaults are exported, their logic is not. Which screen a soul gets and what it lists are therefore
// guesses (soul_result.cpp marks each). The pictures (data\soul.pkl, tools/make_soul.py; the cards from battle.pkl, the
// board and frame from event.pkl) are read when a screen opens and given back when it closes.
#pragma once

#include "game/event.hpp"
#include "graphics/ui.hpp"

namespace soulresult {

// Remembers where the packs are (nothing is read yet) and reads the aura's small sheet (32 KB, kept). events is main's pack.
void Init(const EventPack &events, const std::string &soulPack, const std::string &battlePack);

// Opens the screen for the soul just swallowed (souls.hpp's id). False when it has none (a key soul: its own flow follows).
bool Begin(int iSoul);
bool Active();
// A soul's icon (soul.pkl's icon0 ..), for the in-game menu's row too.
constexpr int ICON_KINDS = 13;
int IconOf(int iSoul);
// One frame; the buttons are this frame's presses. True once the screen is closed and its pictures are given back.
bool Update(float flSeconds, bool a, bool b, bool bLeft, bool bRight, bool bUp, bool bDown);
// Inside Begin2D / End2D, over the bar.
void Draw(const Ui &ui);

// The aura of NS_AnimeAura_Noise_Hard_Blue on a spot holding a soul: a few blue flame tongues rising about the box
// (flLow, flHigh), drawn after the scene (alpha blended, depth tested). flEye turns them to the camera.
void DrawAura(const float *pflViewProjection, const float flEye[3], const float flLow[3], const float flHigh[3], int iSeed, double dblSeconds);
void FreeAura();  // before the graphics go: the next DrawAura reads its picture again

}  // namespace soulresult
