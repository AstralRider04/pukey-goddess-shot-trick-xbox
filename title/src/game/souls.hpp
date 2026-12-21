// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The souls: what the bar's spots can hold, what each costs and does once swallowed (the DA_Soul_* assets), and what the
// player has swallowed so far (BCS_PlayerProgress: AcquiredSoulCounts and PendingNextRoundSoulIDs).
//
// A soul is one of
//   next round    Common souls: their effect is for the one match that follows (Drunkard, Blessed, Miser, Intolerant and
//                 the "more likely to show up" souls of each special drink),
//   unlock        a special drink and, with it, its card (Pride01 .. Envy01),
//   rank up       a card's rank (Dareka01 to 03 for the first three cards, the 02 to 04 of each sin for its own),
//   passive       a standing bonus (Virtues: max intoxication, DA_Soul_Special_Silver01: hand size),
//   key           a special soul's key item (the bar owns them).
// What is kept (the save): how many of each were swallowed. Everything else here is worked out from that.

#pragma once

#include <array>
#include <cstdint>

namespace souls {

constexpr int MAX_SOULS = 64;
constexpr int PENDING_MAX = 8;  // the most SoulCapacity gets to (level 20: 7)
constexpr int RECENT_MAX = 5;   // RecentAcquiredSoulIDs: the souls swallowed last, as AcquireSoul keeps them
constexpr int CARD_COUNT = 10;  // match::CARD_KINDS

enum Id : uint8_t {
    NONE,
    DRUNKARD,  // the first four keep the ids the saves of the first release hold
    BLESSED,
    MISER,
    REJECTION,
    SILVER,
    GOLD,
    FIRST_NEW,  // the souls from here on are in the table (souls.cpp) in the order of their text keys
};

enum class Kind : uint8_t { NEXT_ROUND, UNLOCK, RANK_UP, PASSIVE, KEY };

struct Def {
    const char *m_pszKey;     // the stem of its text keys: SOULS_COMMON_DRUNKARD01 (+ _NAME, _TEXT, _010, _020)
    Kind m_Kind;
    uint8_t m_u8Cost;      // RequiredCoin
    uint8_t m_u8Weight;    // DrawWeight of the unique souls (the common ones: 0)
    uint8_t m_u8Series;    // DrawSeriesID: one soul of a series (the next of its chain) at a time
    uint8_t m_u8MinLevel;  // AppearCondition.MinGameLevel
    uint8_t m_u8Requires;  // RequiredSoulIDs: the soul that must be owned (0: none)
    uint8_t m_u8NeedsTip;  // RequiredTipID LustSoul
    uint8_t m_u8NeedsSpecials;  // RequiredUnlockedSpecialDrinkCount
    int8_t m_i8Drink;        // the special drink (match::Drink) it unlocks or, as a next-round soul, makes twice as likely; -1 none
    int8_t m_i8Card;         // the card (match::Trick) it ranks up; -1 none
    uint8_t m_u8RankTo;      // RankUpTo (0 to 3)
    uint8_t m_u8MaxBonus;    // PassiveEffect.AlcoholMaxBonus
    uint8_t m_u8HandBonus;   // PassiveEffect.HandLimitBonus
    uint8_t m_u8FreeChange;  // PassiveEffect.FreeChangeCountBonus
    uint8_t m_u8OnLose;      // AppearOn Lose (DA_Soul_Unique_Ice01 to 03: at the mirror after a loss, not at the bar's spots)
};

const Def &Get(int iId);
int Count();  // ids 1 .. Count() - 1 are souls

// ---- What the player has ----

struct State {
    std::array<uint8_t, MAX_SOULS> m_Acquired{};   // times swallowed
    std::array<uint8_t, PENDING_MAX> m_Pending{};  // next-round souls swallowed, for the next match
    int m_iPendingCount = 0;
    std::array<uint8_t, RECENT_MAX> m_Recent{};   // the last ones swallowed, the newest last: the in-game menu's row
    int m_iRecentCount = 0;
    // SeenSkillRanks: for each card how many of its ranks the player has looked at in the menu (1: its first). Less than it has: "NEW".
    std::array<uint8_t, CARD_COUNT> m_SeenRank{1, 1, 1};
    bool m_bLustTip = false;  // the tip LustSoul: the Lust series needs it
};
State &Owned();
void Reset();
// Swallowing: a next-round soul goes to the pending list (false when it is full: SoulCapacity), the others take effect at once.
bool CanSwallow(int iId);
void Swallow(int iId);
// The player's SoulCapacity: how many next-round souls can wait for the match (DT_PlayerLevelStatus, by LEVEL). [INF: what the
// capacity counts; the data has the number and the PendingNextRoundSoulIDs array it fits]
int Capacity(int iPlayerLevel);

// What the souls swallowed so far give.
int MaxBonus();                  // the passive souls' maximum intoxication
int HandBonus();                 // hand size
int FreeChangeBonus();           // Changes a turn at no cost (DA_Soul_Unique_Ice01 to 03)
bool DrinkUnlocked(int iDrink);  // a special drink (match::Drink) is in the deck's pool
int UnlockedSpecials();
int CardRank(int iCard);        // 0 to 3 (match::Trick 0 to 9)
bool CardUnlocked(int iCard);   // in the deck's pool: the first three from the start, the others with their soul
bool CardIsNew(int iCard);      // it, or a rank of it, was not looked at yet
void SeeCard(int iCard);
// A save from before the recent souls and the seen ranks: the last five by their ids, every card seen.
void FillRecent();

// DA_Soul_Unique_Ice01 to 03 (HasEscapeSpecialSoul wants all three): the next one the
// mirror offers after a loss (0 when all are swallowed), and whether the player holds all three.
int NextCursed();
bool AllCursed();

// Which soul a spot gets at a visit: the pool of the story level (ids from the table that can show up now), drawn by weight.
// Returns 0 when none can. `pu8Taken` are the souls already placed in this visit. u32Seed advances.
int Draw(uint32_t &u32Seed, int iStoryLevel, const uint8_t *pu8Taken, int iTakenCount);

// Test builds: every special drink unlocked and the cards ranked up to iRank (0 to 3).
void UnlockAll(int iRank);

} // namespace souls
