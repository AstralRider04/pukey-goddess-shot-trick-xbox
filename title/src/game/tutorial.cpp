// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "game/tutorial.hpp"

#include <iterator>
#include <string>

#include "menus/help.hpp"

namespace tutorial {
namespace {
// How each tip stands on the screen: the black behind it, and where its middle is (in units), so that what it is about can be seen.
// (The draw and the discard are dark already.)
constexpr float HIGH = 330;
struct Look {
    const char *m_pszKey;
    float m_flDim, m_flCentre;
};
constexpr Look LOOKS[] = {
    {"GOAL", 0.8f, 540},     {"BOTTLES", 0.2f, 840},  {"LOCKIN", 0.5f, HIGH}, {"GLASS", 0.4f, HIGH},   {"BOARD", 0.2f, 840}, {"CARD", 0, HIGH},
    {"USECARD", 0.4f, HIGH}, {"BUTTONS", 0.5f, HIGH}, {"COINS", 0.5f, HIGH},  {"DISCARD", 0, HIGH}, {"RULE", 0.5f, HIGH}, {"WIN", 0.5f, 540},
    {"DONE", 0.5f, 540},
};
static_assert(std::size(LOOKS) == static_cast<size_t>(Tip::COUNT));

int g_iState = 0;
Tip g_Last = Tip::COUNT;
int Bit(Tip tip) { return 2 << static_cast<int>(tip); }
} // namespace

bool On() { return (g_iState & 1) != 0; }
void Turn(bool bOn) { g_iState = bOn ? 1 : 0; }
int State() { return g_iState; }
void SetState(int iKept) { g_iState = iKept; }
bool Due(Tip tip) { return (On() || (g_iState & Bit(Tip::DONE)) != 0) && (g_iState & Bit(tip)) == 0; }
bool MatchSeen()
{
#ifdef WIN_TEST
    return true;  // (won before a glass is chosen)
#else
    return !Due(Tip::GLASS);
#endif
}
bool Showing(Tip tip) { return g_Last == tip && help::Showing(); }

bool Show(Tip tip, const Ui &ui, const EventPack &events)
{
    if (!Due(tip))
        return false;
    g_iState |= Bit(tip);
    if (tip == Tip::DONE)
        g_iState &= ~1;
    const Look &look = LOOKS[static_cast<size_t>(tip)];
    const std::string key = std::string("TUT_") + look.m_pszKey;
    if (ui.m_Strings.count(key + "_TEXT") == 0)
        return false;  // its block was taken out of the script
    help::Page page = {Text(ui, (key + "_TITLE").c_str()), Text(ui, (key + "_TEXT").c_str()), Text(ui, (key + "_PRESS").c_str()), look.m_flDim, look.m_flCentre};
    if (tip == Tip::GOAL)
        help::SetSeen(help::Kind::ROUND, true);  // the PC's own first note says the same
    g_Last = tip;
    help::Open({page}, events);
    return true;
}

} // namespace tutorial
