// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#ifdef _DEBUG

#include "menus/debug_menu.hpp"

#include <algorithm>
#include <cstdio>
#include <string>

#include "graphics/look.hpp"
#include "graphics/res.hpp"
#include "graphics/scene.hpp"
#include "game/match.hpp"
#include "game/rules.hpp"
#include "system/save.hpp"
#include "game/souls.hpp"

namespace debug_menu {

namespace {

enum Item {
    GIVE_CARD, CLEAR_HAND, FREE_CARD, FREE_ALL, UNLOCK, FEMME_DRUNK, PLAYER_DRUNK, GAUGE, WIN_TURN, LOSE_TURN, OVERKILL,
    COINS, LIVES, PLAYER_LEVEL, STORY_LEVEL, ROUND, SAVING, FLY, START_PLACE, STATISTICS, LARGE_TABLES, SLANT_SAMPLES, ANTIALIASING, AREA, RELOAD_LAYOUTS, ITEMS
};
// Where it works: anywhere, in a match at the player's choice, out of a match, or on the player's feet.
enum class Where { ANY, MATCH, BAR, WALKING };
struct Row {
    const char *m_pszLabel;
    Where m_Where;
};
constexpr Row ROWS[ITEMS] = {
    {"Give card", Where::MATCH},
    {"Empty the hand", Where::MATCH},
    {"Card needs no drink", Where::ANY},
    {"No card needs a drink", Where::ANY},
    {"Unlock all cards, drinks", Where::ANY},
    {"Femme's intoxication", Where::MATCH},
    {"Your intoxication", Where::MATCH},
    {"Glasses to a new rule", Where::MATCH},
    {"Femme busts this turn", Where::MATCH},
    {"You bust this turn", Where::MATCH},
    {"Overkill this turn", Where::MATCH},
    {"Coins", Where::ANY},
    {"Lives", Where::ANY},
    {"Your LEVEL", Where::BAR},
    {"Story level (next match)", Where::BAR},
    {"Round (next match)", Where::BAR},
    {"Saving", Where::ANY},
    {"Free camera", Where::WALKING},
    {"Back to the start", Where::WALKING},
    {"Frame times", Where::ANY},
    {"Colour tables", Where::ANY},
    {"Sharpness of slanted floors", Where::ANY},
    {"Antialiasing", Where::WALKING},
    {"Area", Where::WALKING},
    {"Read the .res files again", Where::ANY},
};

bool g_bOpen = false;
int g_iRow = 0, g_iGive = 0, g_iFreeCard = 0, g_iUnlockRank = 0;
std::string g_Reloaded;  // what came of RELOAD_LAYOUTS: over its whole row, a mistake being long

match::Match *Playable(const Context &context) { return context.m_pBattle != nullptr ? BattleMatch(*context.m_pBattle) : nullptr; }

bool Works(const Context &context, int iItem)
{
    switch (ROWS[iItem].m_Where) {
    case Where::ANY: return iItem != COINS || context.m_pBattle == nullptr || Playable(context) != nullptr;
    case Where::MATCH: return Playable(context) != nullptr;
    case Where::BAR: return context.m_pBattle == nullptr;
    case Where::WALKING: return context.m_bWalking;
    }
    return false;
}

std::string CardName(const Ui &ui, int iCard)
{
    char szKey[24];
    std::snprintf(szKey, sizeof(szKey), "SYS_00TRK_%02d_00", match::TrickId(static_cast<match::Trick>(iCard)));
    return Text(ui, szKey);
}

int Turn(int iValue, int iBy, int iCount) { return (iValue + iBy + iCount) % iCount; }

} // namespace

bool IsOpen() { return g_bOpen; }
void Toggle() { g_bOpen = !g_bOpen; }

// Saving turned on by hand: the cheats leave it on from then, also after the title, until it is turned off by hand.
static bool g_bKeepSaving = false;

// The round, and what the story has by then: the wins before it (the level's last scene counts them), and the key items (KeyItemsLostOnLevelStart,
// KeyItemsReturnedOnWin). Level 3 stays at round 3 until its third item is held.
static void SetWins(Search &search, int iWins)
{
    search.m_iWins = std::clamp(iWins, 0, search.m_iLevel == 3 ? 3 : 2);
    search.m_iRound = std::min(search.m_iWins + 1, 3);
    if (search.m_iLevel >= 2)
        search.m_bHasKey = search.m_iLevel != 3 || search.m_iWins >= 3;
    if (search.m_iLevel >= 3)
        search.m_bHasGold = search.m_bHasKey;
}

void Reset()
{
    g_bOpen = false;
    save::g_bHeld = false;
    match::g_FreeTricks = {};
    match::g_iOverkillNext = 0;
    match::g_iDebugLives = 0;
}

Asked Update(const Context &context, const Presses &presses)
{
    Asked asked;
    if (!g_bOpen)
        return asked;
    if (presses.m_bB) {
        g_bOpen = false;
        return asked;
    }
    g_iRow = Turn(g_iRow, (presses.m_bDown ? 1 : 0) - (presses.m_bUp ? 1 : 0), ITEMS);
    const int iBy = (presses.m_bRight ? 1 : 0) - (presses.m_bLeft ? 1 : 0);
    if ((iBy == 0 && !presses.m_bA) || !Works(context, g_iRow))
        return asked;
    match::Match *m = Playable(context);
    const int iStep = iBy != 0 ? iBy : 1;  // A on a number: one more
    bool bCheat = true, bGauges = false;
    switch (g_iRow) {
    case GIVE_CARD:
        g_iGive = Turn(g_iGive, iBy, match::CARD_KINDS);
        bCheat = presses.m_bA;
        if (presses.m_bA)
            match::AddTrick(*m, static_cast<match::Trick>(g_iGive));
        break;
    case CLEAR_HAND:
        if ((bCheat = presses.m_bA))
            while (m->m_iHandCount > 0)
                match::RemoveTrick(*m, m->m_iHandCount - 1);
        BattleHandChanged(*context.m_pBattle);
        break;
    case FREE_CARD:
        g_iFreeCard = Turn(g_iFreeCard, iBy, match::CARD_KINDS);
        if ((bCheat = presses.m_bA))
            match::g_FreeTricks[static_cast<size_t>(g_iFreeCard)] = !match::g_FreeTricks[static_cast<size_t>(g_iFreeCard)];
        break;
    case FREE_ALL: {
        bool bAll = std::all_of(match::g_FreeTricks.begin(), match::g_FreeTricks.end(), [](bool bFree) { return bFree; });
        match::g_FreeTricks.fill(!bAll);
        break;
    }
    case UNLOCK:
        g_iUnlockRank = Turn(g_iUnlockRank, iBy, 4);
        if ((bCheat = presses.m_bA))
            souls::UnlockAll(g_iUnlockRank);
        break;
    case FEMME_DRUNK:
        m->m_Femme.m_iIntoxication = std::clamp(m->m_Femme.m_iIntoxication + iStep, 0, m->m_Femme.m_iMax);
        bGauges = true;
        break;
    case PLAYER_DRUNK:
        m->m_Player.m_iIntoxication = std::clamp(m->m_Player.m_iIntoxication + iStep, 0, m->m_Player.m_iMax);
        bGauges = true;
        break;
    case GAUGE:
        m->m_iFemmeGlasses = Turn(m->m_iFemmeGlasses, iStep, rules::GAUGE_MAX + 1);
        break;
    case WIN_TURN:
    case LOSE_TURN:
        // Judged as any turn is, once both have drunk.
        m->m_Femme.m_iIntoxication = g_iRow == WIN_TURN ? m->m_Femme.m_iMax : 0;
        m->m_Player.m_iIntoxication = g_iRow == WIN_TURN ? 0 : m->m_Player.m_iMax;
        bGauges = true;
        break;
    case OVERKILL:
        // (A keeps what is chosen: going on to the next one, it turned "Femme" into "you")
        match::g_iOverkillNext = iBy == 0 && match::g_iOverkillNext != 0 ? match::g_iOverkillNext : Turn(match::g_iOverkillNext, iStep, 3);
        break;
    case COINS: {
        int &iCoins = m != nullptr ? m->m_iCoins : context.m_iCoins;
        iCoins = std::clamp(iCoins + iStep * 100, 0, match::MAX_COINS);
        if (m == nullptr)
            context.m_Search.m_iCoins = iCoins;
        break;
    }
    case LIVES:
        match::g_iDebugLives = std::clamp(match::Lives() + iStep, 0, 3);
        match::SetLives(match::g_iDebugLives);
        break;
    case PLAYER_LEVEL: {
        // The level's lives, or the ones held if those are more. (Its maximum, hand and souls come with the next match.)
        const int iHeld = match::Lives();
        context.m_iExperience = match::ExperienceFor(std::clamp(match::PlayerLevel() + iStep, 1, match::PLAYER_LEVELS));
        match::SetPlayerLevel(match::LevelAt(context.m_iExperience));
        match::g_iDebugLives = std::max(iHeld, match::StatusAt(match::PlayerLevel()).m_iLives);
        match::SetLives(match::g_iDebugLives);
        break;
    }
    case STORY_LEVEL:
        context.m_Search.m_iLevel = std::clamp(context.m_Search.m_iLevel + iStep, 1, 4);
        match::SetLevel(context.m_Search.m_iLevel);
        SetWins(context.m_Search, context.m_Search.m_iRound - 1);
        break;
    case ROUND:
        SetWins(context.m_Search, std::min(context.m_Search.m_iWins, 3) + iStep);
        break;
    case SAVING:
        save::g_bHeld = !save::g_bHeld;
        g_bKeepSaving = !save::g_bHeld;
        bCheat = false;
        break;
    case FLY: asked.m_bFly = true; bCheat = false; break;
    case START_PLACE: asked.m_bBackToStart = true; bCheat = false; break;
    case STATISTICS: asked.m_bStatistics = true; bCheat = false; break;
    case LARGE_TABLES: look::g_bLargeTables = !look::g_bLargeTables; bCheat = false; break;
    case SLANT_SAMPLES: asked.m_bSlantSamples = true; bCheat = false; break;
    case ANTIALIASING: asked.m_bAntialiasing = true; bCheat = false; break;
    case AREA: asked.m_iArea = iStep; bCheat = false; break;
    case RELOAD_LAYOUTS: g_Reloaded = res::ReloadAll(); bCheat = false; break;
    default: break;
    }
    if (bCheat && !g_bKeepSaving)
        save::g_bHeld = true;
    if (bGauges)
        BattleGaugesChanged(*context.m_pBattle);
    return asked;
}

#ifdef DEBUG_MENU_TEST
void Script(const Context &context, Presses &presses, float flSeconds)
{
    // One press each 0.3 s from the first choice of a match: u d l r, a, and m for BACK. Down to "Overkill this turn", Femme.
#ifdef SKIP_TITLE
    // In the bar: the coins to their most, two lives, LEVEL 1 to 3 (gives one: two stay), to 10 (three) and back to 1 (three stay).
    static const char *const KEYS = "mdddddddddddrrrrrrrrrrrdrrdrr-rrrrrrr-lllllllll";
    const bool bReady = context.m_bWalking;
#else
    static const char *const KEYS = "mddddddddddrb";
    const bool bReady = Playable(context) != nullptr;
#endif
    static size_t s_nAt = 0;
    static float s_flNext = 0;
    if ((s_nAt == 0 && !bReady) || flSeconds < s_flNext || s_nAt >= std::char_traits<char>::length(KEYS))
        return;
    s_flNext = flSeconds + (KEYS[s_nAt] == '-' ? 2.0f : 0.3f);
    switch (KEYS[s_nAt++]) {
    case 'u': presses.m_bUp = true; break;
    case 'd': presses.m_bDown = true; break;
    case 'l': presses.m_bLeft = true; break;
    case 'r': presses.m_bRight = true; break;
    case 'a': presses.m_bA = true; break;
    case 'b': presses.m_bB = true; break;
    case 'm': Toggle(); break;
    default: break;
    }
    std::printf("menu: row %d, hand %d, held %d\n", g_iRow, Playable(context) != nullptr ? Playable(context)->m_iHandCount : -1, save::g_bHeld);
}
#endif

void Draw(xodk::graphics::gl::TextFont *pFont, const Ui &ui, const Context &context)
{
    if (!g_bOpen || pFont == nullptr)
        return;
    constexpr float TOP = 60, STEP = 16;
    Begin2D();
    DrawRectangle(50, TOP - 26, 550, STEP * static_cast<float>(ITEMS) + 52, {0, 0, 0, 0.8f});
    DrawRectangle(50, TOP - 1 + STEP * static_cast<float>(g_iRow), 550, STEP, {0.5f, 0.05f, 0.3f, 0.9f});
    End2D();
    const match::Match *m = Playable(context);
    const float k = 640 / (640 + 2 * g_flSideRoom), flLeft = (60 + g_flSideRoom) * k, flRight = (330 + g_flSideRoom) * k;
    auto print = [&](float x, float y, uint32_t u32Colour, const std::string &text) {
        xodk::graphics::gl::PrintString(pFont, x, y, {.scale = 1.0f, .color = u32Colour, .outlineColor = 0xFF000000}, "%s", text.c_str());
    };
    print(flLeft, TOP - 20, 0xFFFFFFFF, "DEBUG   D-pad: choose, change   A: do it   B: close");
    for (int i = 0; i < ITEMS; i++) {
        std::string value;
        char szText[48] = "";
        auto level = [&](const match::Drinker &drinker) { std::snprintf(szText, sizeof(szText), "< %d / %d >", drinker.m_iIntoxication, drinker.m_iMax); };
        switch (i) {
        case GIVE_CARD: value = "< " + CardName(ui, g_iGive) + " >"; break;
        case CLEAR_HAND: if (m != nullptr) std::snprintf(szText, sizeof(szText), "%d in hand", m->m_iHandCount); break;
        case FREE_CARD: value = "< " + CardName(ui, g_iFreeCard) + " > " + (match::g_FreeTricks[static_cast<size_t>(g_iFreeCard)] ? "ON" : "off"); break;
        case FREE_ALL: value = std::all_of(match::g_FreeTricks.begin(), match::g_FreeTricks.end(), [](bool bFree) { return bFree; }) ? "ON" : "off"; break;
        case UNLOCK: std::snprintf(szText, sizeof(szText), "< card rank %d >", g_iUnlockRank + 1); break;
        case FEMME_DRUNK: if (m != nullptr) level(m->m_Femme); break;
        case PLAYER_DRUNK: if (m != nullptr) level(m->m_Player); break;
        case GAUGE: if (m != nullptr) std::snprintf(szText, sizeof(szText), "< %d / %d >", m->m_iFemmeGlasses, rules::GAUGE_MAX); break;
        case OVERKILL: value = match::g_iOverkillNext == 0 ? "< off >" : match::g_iOverkillNext == 1 ? "< Femme >" : "< you >"; break;
        case COINS: std::snprintf(szText, sizeof(szText), "< %d >", m != nullptr ? m->m_iCoins : context.m_iCoins); break;
        case LIVES: std::snprintf(szText, sizeof(szText), "< %d >", match::Lives()); break;
        case PLAYER_LEVEL: std::snprintf(szText, sizeof(szText), "< %d >", match::PlayerLevel()); break;
        case STORY_LEVEL: std::snprintf(szText, sizeof(szText), "< %d >", context.m_Search.m_iLevel); break;
        case ROUND: std::snprintf(szText, sizeof(szText), context.m_Search.m_iWins >= 3 ? "< %d, won >" : "< %d >", context.m_Search.m_iRound); break;
        case SAVING: value = save::g_bHeld ? "off" : g_bKeepSaving ? "on (cheats too)" : "on (until a cheat)"; break;
        case STATISTICS: value = context.m_bStatistics ? "on (close this menu)" : "off"; break;
        case SLANT_SAMPLES: value = g_flSlantSamples > 2 ? "4x" : g_flSlantSamples > 1 ? "2x" : "off"; break;
        case LARGE_TABLES: value = look::g_bLargeTables ? "large" : "small"; break;
        default: break;
        }
        if (value.empty())
            value = szText;
        bool bWorks = Works(context, i);
        if (!bWorks && ROWS[i].m_Where == Where::MATCH)
            value = context.m_pBattle != nullptr ? "wait for your choice" : "in a match";
        float y = TOP + 3 + STEP * static_cast<float>(i);
        uint32_t u32Colour = bWorks ? 0xFFFFFFFF : 0xFF808080;
        print(flLeft, y, u32Colour, i == RELOAD_LAYOUTS && !g_Reloaded.empty() ? g_Reloaded : ROWS[i].m_pszLabel);
        print(flRight, y, u32Colour, value);
    }
}

} // namespace debug_menu

#endif
