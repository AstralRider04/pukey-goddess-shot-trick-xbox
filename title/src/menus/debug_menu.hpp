// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// make DEBUG=yes: the debug menu (BACK opens and closes it): cards, what they need, both drinkers' intoxication, Femme's gauge,
// the coins, the levels, and the free camera, statistics and areas. Using any of its cheats stops the saving until the title,
// so a save is never made of them, unless Saving was turned on by hand. Not in the release build.

#pragma once
#ifdef _DEBUG

#include <xodk.hpp>

#include "game/battle.hpp"
#include "game/search.hpp"
#include "graphics/ui.hpp"

namespace debug_menu {

struct Context {
    Search &m_Search;
    Battle *m_pBattle;  // null: no match going on
    int &m_iCoins;      // the player's outside the match
    int &m_iExperience;
    bool m_bWalking;     // on the player's feet in the bar: the camera and the areas can change
    bool m_bStatistics = false;  // the frame times are shown (while this menu is closed)
};

// What the menu asks of the main loop this frame.
struct Asked {
    bool m_bFly = false, m_bBackToStart = false, m_bStatistics = false, m_bAntialiasing = false, m_bSlantSamples = false;
    int m_iArea = 0;
};

bool IsOpen();
void Toggle();
// The title again: every cheat off and saving back on.
void Reset();
Asked Update(const Context &context, const Presses &presses);
#ifdef DEBUG_MENU_TEST
// The test build: the menu worked by itself (a card given, the needs lifted, both intoxications raised, then the bar's rows).
void Script(const Context &context, Presses &presses, float flSeconds);
#endif
void Draw(xodk::graphics::gl::TextFont *pFont, const Ui &ui, const Context &context);

} // namespace debug_menu

#endif
