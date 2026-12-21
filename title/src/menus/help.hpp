// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The notes the game shows by itself the first time something comes up (WB_TutorialDialog with the Help texts): what the match is, at the first
// choice of bottles, what the LEVEL is, on the first growth screen, and 99 Showdowns in Hell, as it begins. The save remembers the ones seen; a New Game keeps them.
// And the notes behind the PC's "?" buttons (WB_Guide_Button): Y opens them here, all of a screen's at once: A goes on to the next page and closes the last, left and right turn
// them, B closes.
#pragma once

#include <string>
#include <vector>

#include "game/event.hpp"
#include "graphics/ui.hpp"

namespace help {

enum class Kind { ROUND, LEVEL, CHALLENGE, DECK, CARD, COIN, RULE, BAR_DRINK };
struct Page {
    std::string m_Title, m_Text;
    std::string m_Press = {};                // what to press, under the text: "{A} confirm", with the buttons as {A} {B} {X} {Y} {LEFT} {RIGHT} {LSTICK} {RSTICK}
    float m_flDim = 0.8f, m_flCentre = 540;  // the black behind it; where its middle is, in units
};
Page PageOf(const Ui &ui, Kind kind);
bool Seen(Kind kind);
void SetSeen(Kind kind, bool bSeen);

// Shows the note (and counts it as seen); then each frame Update, with the buttons pressed, while Showing, and Draw over the rest in 2D.
void Open(Kind kind, const Ui &ui, const EventPack &events);
void Open(std::vector<Page> pages, const EventPack &events);
bool Showing();
void Update(bool bNext, bool bClose, float flSeconds, int iTurn = 0);  // bNext: the next page, or closed at the last; iTurn: -1 the page before, 1 the next
float Age();  // the seconds it has been up
void Draw(const Ui &ui);

// The "?" (its disc 0.42 of flSize across) about (flCx, flCy), in units; bKeyed: with the Y that opens its note.
void DrawMark(const Ui &ui, float flCx, float flCy, float flSize, bool bKeyed, float flOpacity);

// The panel itself: the dim, the board (event.pkl's "notesbg"), the title on its strip, the text and the button. flShown 0 to 1.
void DrawNote(const Ui &ui, const EventPicture &board, const Page &page, float flShown, const char *pszButton = "SYS_05BTN_MNU_060");

} // namespace help
