// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The in-game menu (the PC's WB_GameMenu) on START: the coins, the LEVEL and what it gives, the souls swallowed last, and Drunken
// Deception (the cards, WB_TrickList), Settings, Title Screen, Quit Game. While it is up main holds everything else still.
// Its pictures are read when it opens (event.pkl, soul.pkl, battle.pkl) and given back when it closes.
#pragma once

#include <string>

#include "game/event.hpp"
#include "menus/settings.hpp"
#include "graphics/ui.hpp"

namespace menu {

// Remembers where the packs are; nothing is read yet.
void Init(const EventPack &events, const std::string &soulPack, const std::string &battlePack);

// What it tells of the game. m_iTurn 0: no match going on.
struct Facts {
    int m_iCoins = 0, m_iExperience = 0, m_iLevel = 1, m_iRound = 1, m_iTurn = 0;
};
void Open(const Facts &facts);
bool IsOpen();
bool Covers();  // open and faded in: what is behind it stands still

enum class Asked { NOTHING, CLOSED, TITLE, QUIT };
// One frame with its presses. TITLE: back to the title screen (it stays up, so the game does not show again: Reset it then). QUIT: her goodbye is over and the screen black: leave.
Asked Update(const Ui &ui, const settings::Input &input, float flSeconds);
void Reset();
// Inside Begin2D / End2D, over everything.
void Draw(const Ui &ui);

} // namespace menu
