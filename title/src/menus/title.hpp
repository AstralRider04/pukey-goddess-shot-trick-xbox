// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The title screen (WB_Title): the door with its candles looping behind, the logo, the frame round the screen, and the
// menu: New Game, Continue, Settings, Quit Game.
#pragma once

#include <SDL3/SDL.h>

#include "graphics/ui.hpp"

enum class TitleResult { NEW_GAME, CONTINUE, CHALLENGE, CHALLENGE_CONTINUE, QUIT };
// What there is on the disk: the two saves, and whether 99 Showdowns in Hell is open and was pressed before (RunTitle sets that).
struct TitleSaves {
    bool m_bStory = false, m_bChallenge = false, m_bUnlocked = false, m_bPressed = false;
    int m_iCoins = 0, m_iExperience = 0;  // what a new game carries over
    bool m_bStrong = false;               // the difficulty picked for it
    bool m_bTutorial = false;             // and whether its tips are wanted
};

// Runs the title screen on the window until a choice is made (the UI loaded, the audio started). pPad as RunIntro's.
// Continue can be pressed when there is a save; New Game then asks before it is overwritten, and asks about the tutorial and the difficulty.
// 99 Showdowns in Hell with a save of its own asks for Continue or New Game first.
// Quit Game asks first, then leaves for the dashboard from here (it does not return then).
// To the dashboard: the installed one, else the console's own. Does not return.
[[noreturn]] void LeaveForDashboard();

TitleResult RunTitle(SDL_Window *pWindow, Ui &ui, SDL_Gamepad *&pPad, TitleSaves &saves);
