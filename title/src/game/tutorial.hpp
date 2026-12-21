// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The tutorial (ours, the PC has none): the tips of docs/tutorial_script.txt, each shown once, the first time its moment comes. New Game asks
// whether it is wanted; the in-game menu turns it on, all the tips afresh, and off.
// DONE, after the first win, turns it off; a tip whose moment had not come by then still comes once. The save keeps which were seen.
#pragma once

#include "game/event.hpp"
#include "graphics/ui.hpp"

namespace tutorial {

enum class Tip { GOAL, BOTTLES, LOCKIN, GLASS, BOARD, CARD, USECARD, BUTTONS, COINS, DISCARD, RULE, WIN, DONE, COUNT };

bool On();
void Turn(bool bOn);
// For the save: bit 0 on, then a bit for each tip seen.
constexpr int MOST_STATE = (2 << static_cast<int>(Tip::COUNT)) - 1;
int State();
void SetState(int iState);

bool Due(Tip tip);
// Whether a match has been played with it on (turned on in the bar, the tips of after a match wait for one).
bool MatchSeen();
// Opens the tip as a note of help.hpp, if it is due: main and the match hold still while that is up.
bool Show(Tip tip, const Ui &ui, const EventPack &events);
// Whether this tip is on the screen.
bool Showing(Tip tip);

} // namespace tutorial
