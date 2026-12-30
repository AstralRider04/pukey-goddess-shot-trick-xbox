// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "game/souls.hpp"

#include <algorithm>
#include <cstdio>
#include <vector>

#include "game/match.hpp"

namespace souls {
namespace {

// match::Drink and match::Trick numbers of what the souls give (DA_Drink_0050 to 0110; DA_SkillItemV2_0001 to 0010 minus 1).
enum : int8_t { LUCIFABSINTHE = 4, BELPHEMEAD, ASMORETTO, SATAVODKA, MAMMOTREAU, LEVIAVIT, BEELZEBOURBON };
enum : int8_t { CARD_BLESSING = 3, CARD_BELL, CARD_BREAKTHROUGH, CARD_DOPING, CARD_HEAVEN_HELL, CARD_KISS, CARD_RESET };

struct Table {
    std::array<Def, MAX_SOULS> m_Defs{};
    int m_iCount = FIRST_NEW;
};

// DA_Soul_*: RequiredCoin 50 for all but the special ones (free) and DA_Soul_Unique_Ice01 to 03 (10); the series' weights
// are DrawWeight; the common ones have none (their share is the draw's own rule, below).
Table Build()
{
    Table t;
    auto def = [&](int iId, const char *pszKey, Kind kind, int iWeight = 0, int iSeries = 0) -> Def & {
        Def &d = t.m_Defs[static_cast<size_t>(iId)];
        d = Def{pszKey, kind, 50, static_cast<uint8_t>(iWeight), static_cast<uint8_t>(iSeries), 1, 0, 0, 0, -1, -1, 0, 0, 0, 0, 0};
        t.m_iCount = std::max(t.m_iCount, iId + 1);
        return d;
    };
    def(DRUNKARD, "SOULS_COMMON_DRUNKARD01", Kind::NEXT_ROUND);
    def(BLESSED, "SOULS_COMMON_BLESSED01", Kind::NEXT_ROUND);
    def(MISER, "SOULS_COMMON_MISER01", Kind::NEXT_ROUND);
    def(REJECTION, "SOULS_COMMON_REJECTION01", Kind::NEXT_ROUND);
    {
        Def &d = def(SILVER, "SOULS_SPECIAL_SILVER01", Kind::KEY);  // free; its PassiveEffect: HandLimitBonus 1
        d.m_u8Cost = 0;
        d.m_u8HandBonus = 1;
    }
    {
        Def &d = def(GOLD, "SOULS_SPECIAL_GOLD01", Kind::KEY);  // the same (DA_Soul_Special_Gold01)
        d.m_u8Cost = 0;
        d.m_u8HandBonus = 1;
    }
    int iId = FIRST_NEW;
    // The Virtues (series Virtue, weight 10): +5 maximum intoxication; Hope from level 2, Faith 3, Justice and Prudence 4,
    // Courage and Order 5.
    const struct { const char *m_pszKey; int m_iMinLevel; } aVirtues[] = {{"SOULS_UNIQUE_CHARITY01", 1}, {"SOULS_UNIQUE_HOPE01", 2},
                                                                 {"SOULS_UNIQUE_FAITH01", 3}, {"SOULS_UNIQUE_JUSTICE01", 4},
                                                                 {"SOULS_UNIQUE_PRUDENCE01", 4}, {"SOULS_UNIQUE_COURAGE01", 5},
                                                                 {"SOULS_UNIQUE_ORDER01", 5}};
    for (const auto &v : aVirtues) {
        Def &d = def(iId++, v.m_pszKey, Kind::PASSIVE, 10, 1);
        d.m_u8MinLevel = static_cast<uint8_t>(v.m_iMinLevel);
        d.m_u8MaxBonus = 5;
    }
    // Dareka (Lost Soul): the first three cards to rank 1, 2, 3 (Check, Double-Fist, Cool Off).
    static const char *const s_ppszDareka[3] = {"SOULS_UNIQUE_DAREKA01", "SOULS_UNIQUE_DAREKA02", "SOULS_UNIQUE_DAREKA03"};
    for (int i = 0; i < 3; i++) {
        Def &d = def(iId, s_ppszDareka[i], Kind::RANK_UP, 10, 2);
        d.m_i8Card = -2;  // the three base cards: souls.cpp CardRank
        d.m_u8RankTo = static_cast<uint8_t>(i + 1);
        d.m_u8Requires = i == 0 ? 0 : static_cast<uint8_t>(iId - 1);
        iId++;
    }
    // The sins: 01 unlocks the drink (and so its card), 02 to 04 rank the card up to 1, 2, 3.
    const struct { const char *m_pszName; int m_iWeight, m_iDrink, m_iCard; uint8_t m_u8MinSpecials, m_u8Tip; } aSins[] = {
        {"PRIDE", 15, LUCIFABSINTHE, CARD_HEAVEN_HELL, 0, 0}, {"SLOTH", 10, BELPHEMEAD, CARD_BELL, 0, 0},
        {"LUST", 5, ASMORETTO, CARD_KISS, 0, 1},              {"WRATH", 20, SATAVODKA, CARD_BREAKTHROUGH, 0, 0},
        {"GREED", 15, MAMMOTREAU, CARD_BLESSING, 0, 0},       {"GLUTTONY", 10, BEELZEBOURBON, CARD_DOPING, 0, 0},
        {"ENVY", 5, LEVIAVIT, CARD_RESET, 4, 0}};
    static char s_szKeys[7][5][40];
    int iSin = 0, iFirstSin = iId;
    for (const auto &s : aSins) {
        for (int n = 1; n <= 4; n++) {
            std::snprintf(s_szKeys[iSin][n - 1], sizeof(s_szKeys[iSin][n - 1]), "SOULS_UNIQUE_%s0%d", s.m_pszName, n);
            Def &d = def(iId, s_szKeys[iSin][n - 1], n == 1 ? Kind::UNLOCK : Kind::RANK_UP, s.m_iWeight, 10 + iSin);
            d.m_i8Drink = static_cast<int8_t>(s.m_iDrink);
            d.m_i8Card = static_cast<int8_t>(s.m_iCard);
            d.m_u8RankTo = static_cast<uint8_t>(n - 1);
            d.m_u8NeedsTip = s.m_u8Tip;
            d.m_u8Requires = n == 1 ? 0 : static_cast<uint8_t>(iId - 1);
            if (n == 1)
                d.m_u8NeedsSpecials = s.m_u8MinSpecials;
            iId++;
        }
        iSin++;
    }
    (void)iFirstSin;
    // The 05 of each sin (Common): the next round that drink is twice as likely (SpecialDrinkRateBoosts x2); needs the 04.
    iSin = 0;
    for (const auto &s : aSins) {
        std::snprintf(s_szKeys[iSin][4], sizeof(s_szKeys[iSin][4]), "SOULS_COMMON_%s05", s.m_pszName);
        Def &d = def(iId, s_szKeys[iSin][4], Kind::NEXT_ROUND);
        d.m_i8Drink = static_cast<int8_t>(s.m_iDrink);
        d.m_u8Requires = static_cast<uint8_t>(iFirstSin + iSin * 4 + 3);
        d.m_u8NeedsTip = s.m_u8Tip;
        iId++;
        iSin++;
    }
    // DA_Soul_Unique_Ice01 to 03: 10 coins, AppearOn Lose, guaranteed at the mirror after a loss, each needing the one
    // before; the max intoxication +5 / +8 / +12 and a free Change each. They come last: the ids before them are the saves' already.
    static const char *const s_ppszCursed[3] = {"SOULS_UNIQUE_ICE01", "SOULS_UNIQUE_ICE02", "SOULS_UNIQUE_ICE03"};
    static const uint8_t s_aCursedMax[3] = {5, 8, 12};
    for (int i = 0; i < 3; i++) {
        Def &d = def(iId, s_ppszCursed[i], Kind::PASSIVE);
        d.m_u8Cost = 10;
        d.m_u8MaxBonus = s_aCursedMax[i];
        d.m_u8FreeChange = 1;
        d.m_u8OnLose = 1;
        d.m_u8Requires = i == 0 ? 0 : static_cast<uint8_t>(iId - 1);
        iId++;
    }
    return t;
}

const Table &Tab()
{
    static const Table s_T = Build();
    return s_T;
}

State g_State;

uint32_t Roll(uint32_t &u32Seed)
{
    u32Seed = u32Seed * 1664525u + 1013904223u;
    return u32Seed >> 8;
}

} // namespace

const Def &Get(int iId) { return Tab().m_Defs[static_cast<size_t>(std::clamp(iId, 0, MAX_SOULS - 1))]; }
int Count() { return Tab().m_iCount; }
State &Owned() { return g_State; }
void Reset() { g_State = State{}; }

int Capacity(int iPlayerLevel) { return std::min(match::StatusAt(iPlayerLevel).m_iSouls, PENDING_MAX); }

// souls are filling, check for room first
bool CanSwallow(int iId)
{
    if (iId <= NONE || iId >= Count())
        return false;
    return Get(iId).m_Kind != Kind::NEXT_ROUND || g_State.m_iPendingCount < Capacity(match::PlayerLevel());
}

void Swallow(int iId)
{
    if (!CanSwallow(iId))
        return;
    uint8_t &n = g_State.m_Acquired[static_cast<size_t>(iId)];
    n = static_cast<uint8_t>(std::min(255, n + 1));
    if (g_State.m_iRecentCount == RECENT_MAX) {  // the oldest goes
        std::copy(g_State.m_Recent.begin() + 1, g_State.m_Recent.end(), g_State.m_Recent.begin());
        g_State.m_iRecentCount--;
    }
    g_State.m_Recent[static_cast<size_t>(g_State.m_iRecentCount++)] = static_cast<uint8_t>(iId);
    if (Get(iId).m_Kind == Kind::NEXT_ROUND)
        g_State.m_Pending[static_cast<size_t>(g_State.m_iPendingCount++)] = static_cast<uint8_t>(iId);
}

int MaxBonus()
{
    int iSum = 0;
    for (int i = 1; i < Count(); i++)
        iSum += Get(i).m_u8MaxBonus * g_State.m_Acquired[static_cast<size_t>(i)];
    return iSum;
}

int HandBonus()
{
    int iSum = 0;
    for (int i = 1; i < Count(); i++)
        iSum += Get(i).m_u8HandBonus * g_State.m_Acquired[static_cast<size_t>(i)];
    return iSum;
}

int FreeChangeBonus()
{
    int iSum = 0;
    for (int i = 1; i < Count(); i++)
        iSum += Get(i).m_u8FreeChange * g_State.m_Acquired[static_cast<size_t>(i)];
    return iSum;
}

int NextCursed()
{
    for (int i = 1; i < Count(); i++)
        if (Get(i).m_u8OnLose && g_State.m_Acquired[static_cast<size_t>(i)] == 0 && (Get(i).m_u8Requires == 0 || g_State.m_Acquired[Get(i).m_u8Requires] > 0))
            return i;
    return 0;
}

bool AllCursed()
{
    int iHeld = 0, iAll = 0;
    for (int i = 1; i < Count(); i++)
        if (Get(i).m_u8OnLose) {
            iAll++;
            iHeld += g_State.m_Acquired[static_cast<size_t>(i)] > 0 ? 1 : 0;
        }
    return iAll > 0 && iHeld == iAll;
}

bool DrinkUnlocked(int iDrink)
{
    for (int i = 1; i < Count(); i++)
        if (Get(i).m_Kind == Kind::UNLOCK && Get(i).m_i8Drink == iDrink && g_State.m_Acquired[static_cast<size_t>(i)] > 0)
            return true;
    return false;
}

int UnlockedSpecials()
{
    int n = 0;
    for (int d = LUCIFABSINTHE; d <= BEELZEBOURBON; d++)
        n += DrinkUnlocked(d) ? 1 : 0;
    return n;
}

int CardRank(int iCard)
{
    int iRank = 0;
    for (int i = 1; i < Count(); i++) {
        const Def &d = Get(i);
        if (d.m_Kind != Kind::RANK_UP || g_State.m_Acquired[static_cast<size_t>(i)] == 0)
            continue;
        if (d.m_i8Card == iCard || (d.m_i8Card == -2 && iCard >= 0 && iCard <= 2))
            iRank = std::max(iRank, static_cast<int>(d.m_u8RankTo));
    }
    return iRank;
}

bool CardUnlocked(int iCard)
{
    if (iCard < 3)
        return true;  // Check, Double-Fist and Cool Off are in the deck from the start
    for (int i = 1; i < Count(); i++)
        if (Get(i).m_Kind == Kind::UNLOCK && Get(i).m_i8Card == iCard && g_State.m_Acquired[static_cast<size_t>(i)] > 0)
            return true;
    return false;
}

bool CardIsNew(int iCard) { return CardUnlocked(iCard) && g_State.m_SeenRank[static_cast<size_t>(iCard)] < CardRank(iCard) + 1; }

void SeeCard(int iCard)
{
    if (CardUnlocked(iCard))
        g_State.m_SeenRank[static_cast<size_t>(iCard)] = static_cast<uint8_t>(CardRank(iCard) + 1);
}

void FillRecent()
{
    g_State.m_iRecentCount = 0;
    for (int i = Count() - 1; i > 0 && g_State.m_iRecentCount < RECENT_MAX; i--)
        if (g_State.m_Acquired[static_cast<size_t>(i)] > 0)
            g_State.m_Recent[static_cast<size_t>(g_State.m_iRecentCount++)] = static_cast<uint8_t>(i);
    std::reverse(g_State.m_Recent.begin(), g_State.m_Recent.begin() + g_State.m_iRecentCount);
    for (int iCard = 0; iCard < CARD_COUNT; iCard++)
        SeeCard(iCard);
}

namespace {
constexpr uint32_t UNIQUE_RATE = 80;

// Whether a visit's draw can give it (0x144e2f600): the challenge asks only for the soul before it.
bool Eligible(int iId, int iStoryLevel, const uint8_t *pu8Taken, int iTakenCount)
{
    const Def &d = Get(iId);
    if (d.m_Kind == Kind::KEY || d.m_u8OnLose)
        return false;
    if (iStoryLevel != match::CHALLENGE && (d.m_u8MinLevel > iStoryLevel || (d.m_u8NeedsTip && !g_State.m_bLustTip) || (d.m_u8NeedsSpecials && UnlockedSpecials() < d.m_u8NeedsSpecials)))
        return false;
    if (d.m_u8Requires != 0 && g_State.m_Acquired[d.m_u8Requires] == 0)
        return false;
    if (d.m_Kind != Kind::NEXT_ROUND && g_State.m_Acquired[static_cast<size_t>(iId)] > 0)  // its effect is kept: once
        return false;
    return std::find(pu8Taken, pu8Taken + iTakenCount, iId) == pu8Taken + iTakenCount;
}
} // namespace

// The PC's draw (its program at 0x144e2c5a6, the unique ones' at 0x144e2f820): UniqueSoulDrawRate is 80, from
// BCS_GameLevelDataAsset's constructor. A unique soul's series is drawn first, each series by its heaviest soul's weight, then one of
// its souls, all alike. The common ones all have the same weight.
int Draw(uint32_t &u32Seed, int iStoryLevel, const uint8_t *pu8Taken, int iTakenCount)
{
    struct Series {
        int m_iNumber = 0, m_iWeight = 0;
        std::vector<int> m_Ids;
    };
    std::vector<Series> unique;
    std::vector<int> common;
    for (int iId = 1; iId < Count(); iId++) {
        if (!Eligible(iId, iStoryLevel, pu8Taken, iTakenCount))
            continue;
        const Def &d = Get(iId);
        if (d.m_Kind == Kind::NEXT_ROUND) {
            common.push_back(iId);
            continue;
        }
        auto series = std::find_if(unique.begin(), unique.end(), [&](const Series &s) { return s.m_iNumber == d.m_u8Series; });
        if (series == unique.end()) {
            unique.push_back({d.m_u8Series, 0, {}});
            series = unique.end() - 1;
        }
        series->m_iWeight = std::max(series->m_iWeight, static_cast<int>(d.m_u8Weight));
        series->m_Ids.push_back(iId);
    }
    auto one = [&u32Seed](const std::vector<int> &ids) { return ids[Roll(u32Seed) % ids.size()]; };
    bool bWantUnique = Roll(u32Seed) % 100 < UNIQUE_RATE;
    if (unique.empty() || (!bWantUnique && !common.empty()))
        return common.empty() ? 0 : one(common);
    int iTotal = 0;
    for (const Series &s : unique)
        iTotal += s.m_iWeight;
    int iRoll = static_cast<int>(Roll(u32Seed) % static_cast<uint32_t>(iTotal));
    for (const Series &s : unique) {
        if (iRoll < s.m_iWeight)
            return one(s.m_Ids);
        iRoll -= s.m_iWeight;
    }
    return 0;
}

void UnlockAll(int iRank)
{
    for (int i = 1; i < Count(); i++)
        if (Get(i).m_Kind == Kind::UNLOCK || (Get(i).m_Kind == Kind::RANK_UP && Get(i).m_u8RankTo <= iRank))
            g_State.m_Acquired[static_cast<size_t>(i)] = 1;
}

} // namespace souls
