// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The growth screen (WB_GameOver with its gauge, WB_GameOver_Gauge, and rows, WB_GameOver_StatusUp): after a match the
// alcohol drunk in it becomes experience and the player's LEVEL rises (@ShowLevelUp; after an ending too).
#pragma once

#include <SDL3/SDL.h>

#include "game/event.hpp"
#include "graphics/ui.hpp"

// WB_GameOver_Gauge (760 x 200 units, at x, y): the glass, the bar filled to the LEVEL's part reached, "LEVEL 3 /20" (flFlash: the number's opacity).
struct GaugePictures {
    EventPicture m_Base, m_Fill, m_Glass;
};
void LoadGauge(const EventPack &pack, GaugePictures &pictures);
void DrawLevelGauge(const Ui &ui, const GaugePictures &pictures, int iExperience, int iLevel, float x, float y, float a, float flFlash);

// Plays it over black until the player goes on. iExperience is the total before the match, iGained what it adds. bFadeIn
// false right after T_ENDING_000's screen, whose frame stays (bPlayFadeIn). False when the title should quit.
// After an ending (ShowGrowthScreen), pass `pbRetry`: the OK is two buttons, "Title Screen" and the retry's text (pszRetryKey: a UI
// text key; null for ShowGrowthScreenLeftOnly: the title button alone), and *pbRetry says which was taken. The retry button is the
// PC's WB_Choise hands' right hand (its text is RetryText, SYS_05BTN_END_020 "Continue"); here two buttons in the OK's place.
bool RunGrowth(SDL_Window *pWindow, const Ui &ui, SDL_Gamepad *&pPad, const EventPack &pack, int iExperience, int iGained, bool bFadeIn,
               bool *pbRetry = nullptr, const char *pszRetryKey = nullptr);
