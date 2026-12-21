// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The difficulty of a new game (WB_DifficultySelect, over the title): [Straight] or [Strong], each a card with its text, beside
// what the player carries over (the coins, the LEVEL with that difficulty's experience, and what the LEVEL gives).
#pragma once

#include "graphics/ui.hpp"

namespace difficulty {

struct Input {
    bool m_bA, m_bB, m_bUp, m_bDown, m_bLeft, m_bRight;
};
enum class Result { OPEN, BACK, CONFIRMED };

// coins and experience: what the new game starts with.
void Open(int iCoins, int iExperience);
// Strong() is the choice once CONFIRMED. The pictures are given back at BACK and CONFIRMED.
Result Update(const Input &input, float flSeconds);
bool Strong();
void Draw(const Ui &ui);

} // namespace difficulty
