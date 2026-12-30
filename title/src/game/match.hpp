// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The drinking match's rules, without drawing: docs/battle/rules.md, read from the PC game's data, Blueprints and
// native code. The four base drinks, the seven special ones the souls unlock (each with its own card) and the ten trick cards
// (rules.md 8); no Femme rules yet.

#pragma once

#include <array>
#include <cstdint>

#include "game/rules.hpp"

namespace match {

// The trick cards (Drunken Deception, rules.md 8): DA_SkillItemV2 1 to 10 (id - 1), then the buffs the cards give: Demon's
// Liver Lv. 1 to MAX (101 to 104) and Bad Buzz (201 to 204), which wait in the player's buff row, not in the hand.
enum class Trick : uint8_t {
    CHECK, DOUBLE_FIST, COOL_OFF, DEMON_BLESSING, BELL, BREAKTHROUGH, DOPING, HEAVEN_HELL, PUKEY_KISS, RESET_SHOT,
    LIVER_1, LIVER_2, LIVER_3, LIVER_4, BUZZ_1, BUZZ_2, BUZZ_3, BUZZ_4,
};
constexpr int CARD_KINDS = 10;  // the cards that can be used
inline bool IsBuff(Trick trick) { return static_cast<int>(trick) >= CARD_KINDS; }

// DA_Drink_0010 to 0110 (the base four, then the special ones: DA_Drink_0050 to 0110) and, after them, Astaquila (0120): it is only
// made of a Hellquila by Femme's rule 6 (bDrawOnlyByTransform), gives no card, and its ABV is Femme's intoxication.
enum class Drink : uint8_t {
    HELLMOUTH, HELLQUILA, WATER, HELLSPIRYTUS,
    LUCIFABSINTHE, BELPHEMEAD, ASMORETTO, SATAVODKA, MAMMOTREAU, LEVIAVIT, BEELZEBOURBON,
    ASTAQUILA,
};
constexpr int DRINK_KINDS = 11;  // the drinks souls and the draw know (Astaquila is not among them)
constexpr int ALL_DRINKS = 12;
constexpr int FIRST_SPECIAL = 4;

struct DrinkInfo {
    const char *m_pszNameKey;  // its name's text (DA_LocalizeTextData_UI)
    const char *m_pszPicture;  // its bottle in battle.pkl
    int m_iAbv;                // what a glass adds to a drinker's intoxication
    bool m_bSpecial;           // a special drink: unlocked by a soul, worth Special Bonus in the combination, gives its own card
    Trick m_Card;              // AdditionalSpecialSkill: the card a special drink gives the player who drinks it
    bool m_bHasCard = true;    // false: it has none (Astaquila)
};
const DrinkInfo &Info(Drink drink);

constexpr int BOTTLES = 3;  // three bottles, three glasses (HELP_000 "Choose your fate from 3 glasses")
constexpr int STRONG = 5;   // a drink of 5 or more is strong: her strong drink and its voice (rules.md 2)

constexpr int HAND_MAX = 12;       // the most the hand holds while over its limit (the drawing's slots)
constexpr int BUFF_MAX = 8;        // Demon's Liver / Bad Buzz cards waiting
constexpr int DRAW_MAX = 8;        // the cards one draw can give (a card or two, a Demon's Liver and Checks for each glass)
constexpr int DISCARD_COINS = 20;  // HandDiscardCoinPerCard: coins for each card given up over the limit, paid out as a gain (0x144e09780)

// A soul swallowed in the bar, for the next round only (the DA_Soul_Common_*): see souls.hpp. The first four keep their numbers.
enum class Soul : uint8_t { NONE, DRUNKARD, BLESSED, MISER, REJECTION };
// The player's LEVEL ("Your liver evolves!!!"): what it gives (DT_PlayerLevelStatus). Experience is the alcohol drunk.
struct PlayerStatus {
    int m_iAlcoholMax, m_iLives, m_iStartTricks, m_iHandLimit, m_iSouls;
    int m_iToNext;  // the experience from this level to the next (the last level's: the one before's, as its gauge shows)
};
constexpr int PLAYER_LEVELS = 20;
constexpr int MAX_COINS = 999;
constexpr int MOST_EXPERIENCE = 1934;  // where the last level begins on [Strong], the most a save can hold
int MaxExperience();                      // where the last level begins
PlayerStatus StatusAt(int iLevel);  // level from 1
int ExperienceFor(int iLevel);             // the total at which the level begins
int LevelAt(int iExperience);
// The player's level in the matches from now on.
void SetPlayerLevel(int iLevel);
int PlayerLevel();
// The player's lives (LP, the candles): StatusAt(iLevel).m_iLives at most. A loss with one left costs it
// (CS_Battle_Lose; DecreaseLP in GA_SearchMode_Player_StartFromLose); with none, it is CS_EVENT_020_00. They are full at a New
// Game (0x144e106f0, applying the level row 0x144e05e50), a loaded save keeps its own clamped to the most (0x144e11a60), and a
// level gained adds what the new most rose by (0x144e054d0).
int Lives();
void SetLives(int iLives);
void RefillLives();
extern int g_iDebugLives;  // the debug menu: lives held though the level gives fewer
void GainLivesForLevel(int iOldLevel);  // after SetPlayerLevel: the new level's extra lives

constexpr int DRUNKARD_MAX = 6, BLESSED_REQUIRED = 3;
constexpr int SPECIALS = DRINK_KINDS - FIRST_SPECIAL;

struct Drinker {
    int m_iIntoxication = 0;
    int m_iMax = 0;
    bool m_bBusted = false;
};

enum class Outcome : uint8_t { GOING_ON, PLAYER_WINS, FEMME_WINS, DRAW };

struct Match {
    int m_iRound = 0;  // 0 to 2 in LEVEL 1
    int m_iTurn = 1;   // CurrentTurn, from 1
    int m_iCoins = 100;
    int m_iChanges = 0;  // bottle changes this turn
    Drinker m_Player;
    Drinker m_Femme;
    std::array<Drink, BOTTLES> m_Bottles{};
    std::array<Drink, BOTTLES> m_Glasses{};  // after the shuffle, left to right
    int m_iPlayerGlass = -1;
    int m_iFemmeGlass = -1;
    int m_iFollowAbv = 0;     // Astaquila's ABV: her intoxication as the turn's bottles were dealt (bAlcoholFollowsBartender)
    int m_iLimitType = -1;    // Limit: the one type of card usable this turn (match::Trick), -1 none
    int m_iFemmeGlasses = 0;  // her rule gauge, 0 to rules::GAUGE_MAX: filled by the glasses she drinks (rules.hpp)
    rules::State m_Rule;      // the rule in force (and the gauge's carry); gone when a match starts again
    uint32_t m_u32Random = 1;
    std::array<Trick, HAND_MAX> m_Hand{};  // the player's trick cards, oldest first
    int m_iHandCount = 0;
    int m_iHandLimit = 2;  // the cards kept after a draw (the player's level)
    int m_iDrunk = 0;      // the alcohol the player has drunk since the match began, through its draws (GetRunAlcoholConsumed)
    bool m_bDoubleFist = false;  // Double-Fist played this turn: the player takes two glasses
    int m_iPlayerGlass2 = -1;    // the second of them
    // The souls swallowed before this round (next-round effects, stacking) and what they and the player's souls come to.
    std::array<uint8_t, 8> m_Souls{};
    int m_iSoulCount = 0;
    int m_iRequiredOffset = 0;  // the cards' required intoxication (Blessed Soul: -3 each)
    int m_iCoinMultiplier = 1;  // CoinGainedMultiplier (Miser's Soul: x2 each)
    int m_iFreeChanges = 0;     // Changes a turn at no cost (the Intolerant Soul, +1 each)
    std::array<float, SPECIALS> m_Boost{};  // SpecialDrinkRateBoosts of the next-round souls (x2 each; 0: none, counts as 1)

    // This turn's card effects (cleared by NextTurn).
    std::array<int, BOTTLES> m_GlassMultiplier{1, 1, 1};  // Demon's Blessing: the ABV x this (the glass's, in the shuffled places)
    std::array<bool, BOTTLES> m_Smashed{};  // Breakthrough: gone
    std::array<bool, BOTTLES> m_Opened{};   // shown to the player (Check, Blessing, Heaven or Hell): Check needs a glass not shown
    int m_iFemmeGlass2 = -1;  // Bell of Confusion, when it worked: her second glass
    bool m_bBell = false;     // ... decided (taken at her pick)
    bool m_bHalve = false;    // Double-Fist at rank 2 or more: the player's gain from both glasses halved
    bool m_bBreakthrough = false;  // a glass smashed: the player no longer picks
    // Doping (BP_SkillEffect_AddDrawCardByAlcoh), each use: on the player's next drink a Demon's Liver of its rank for each glass
    // drunk, queued after Breakthrough's Checks. The card has no limit on uses in a turn.
    struct Dopings {
        std::array<int, HAND_MAX> m_aRank{};
        int m_iCount = 0;
    } m_Dopings;
    int m_iBreakChecks = 0;   // Checks to draw this turn (Breakthrough, Resetting Shot's are given at once)
    bool m_bKiss = false;     // Pukey Kiss: this turn's gain goes to Femme after the cheer
    int m_iKissRank = 0;
    int m_iKissGain = 0;       // what moved
    int m_iCoolOffs = 0;       // Cool Off cards used in this match (TrickOveruse, at 3)
    bool m_bKissUsed = false;  // a Pukey Kiss was used in this match: won, KeyItemSpitOnWin applies, whatever made Femme puke (CS_Battle_Win's note)
    Drinker m_FemmeOwn;        // Femme after her own drink, before the kiss's: the board counts hers first, the player's at his turn
    int m_iHandReplace = -1;   // Pukey Kiss: after the next draw the hand is this many Checks (-1: not so)
    struct Buff { Trick m_Card = Trick::LIVER_1; int m_iTurns = 0; };
    std::array<Buff, BUFF_MAX> m_Buffs{};  // Demon's Liver and Bad Buzz in play (they last two turns)
    int m_iBuffCount = 0;
};

// A new match in the round, both at 0; u32Seed for its random numbers.
void Start(Match &match, int iRound, uint32_t u32Seed);
// Her maximum by round (DA_GameLevel_01 and _02).
int FemmeMax(int iRound);
// The story level the matches are in (1 or 2): DA_GameLevel_01's or _02's Femme maximums and reroll cost.
void SetLevel(int iLevel);
// Level 5 is 99 Showdowns in Hell: 99 rounds (DA_GameLevel_05), each with Femme's maximum and the level whose drawings, lines and phases she has
// (FamTableLevel). The round (1 to 99) is set before its match.
constexpr int CHALLENGE = 5, CHALLENGE_ROUNDS = 99;
void SetChallengeRound(int iRound);
// The [Strong] difficulty (DA_MainGameRule.HardModifiers): Femme's maximum 1.5 times as high, more experience for each LEVEL, Astaquila at any time. The
// challenge is always so (0x144e0ab30).
void SetStrong(bool bOn);
// The Goddess Fragment held: its UnlockDrinksOnFirstGrant unlocked DA_Drink_0120, which the Astaquila rule requires.
void SetAstaquilaDrink(bool bUnlocked);
bool Strong();
// The highest block of rounds (InternalLevel, 1 to 12) with a match won in it: the next block's first match is against level 4's Femme. The PC raises it as
// the match starts and keeps that match's answer until it is won; a loss starts the challenge afresh, so raising it at the win is the same.
void SetChallengeBlock(int iBlock);
int ChallengeBlock();
void ChallengeRoundWon();
int TableLevel();  // FamTableLevel: the level itself outside the challenge
struct RoundSkip {
    int m_iRounds, m_iCoins;
};
constexpr RoundSkip ROUND_SKIPS[2] = {{5, 400}, {10, 800}};  // ChallengeSkipOptions
bool CanSkip(const RoundSkip &skip, int iRound, int iCoins);
int Level();

// The bottle stage: three bottles, each strong or weak with even odds (SetupDrinkDeck's fallback), in the order the
// shelf shows them.
void DealBottles(Match &match);
// What the next Change costs: free, then 10, 20, ... within a turn.
int ChangeCost(const Match &match);
bool CanChange(const Match &match);
void Change(Match &match);  // pays and deals again
// Challenge Bonus: the bottles' ABVs and Special Bonus (5 each special bottle), x1.5 for a pair, x2 for three alike
// (CalcDrinkDeckBonus).
struct Bonus {
    int m_iBase = 0;
    int m_iSpecial = 0;
    float m_flType = 1;  // 1, 1.5 or 2
    int m_iCoins = 0;
};
Bonus DeckBonus(const Match &match);
// Lock In: the coins, then the glasses poured from the bottles and shuffled face down.
void LockIn(Match &match);

void PlayerTakes(Match &match, int iGlass);
int FemmeTakes(Match &match);  // one of the glasses left, at random (GA_Fam_SelectGlass)
int FemmeTakesSecond(Match &match);  // Bell of Confusion: another of them, or -1 when none is left
int LeftoverGlass(const Match &match);
// What a glass adds to a drinker: its ABV x the Demon's Blessing's multiplier (clamped to +-99).
int GlassValue(const Match &match, int iGlass);
// What each drinker's glasses come to this turn (the halving, the Demon's Liver and Bad Buzz cards in play).
int PlayerGain(const Match &match);
int FemmeGain(const Match &match);

// Both drink, Femme first; a drinker busts at intoxication >= max (BCS_DrinkerStatusComponent::Drink).
Outcome DrinkGlasses(Match &match);
// What a glass of the drink adds under the rule in force (Double and Triple multiply it, but not Water's).
int GlassAbv(const Match &match, Drink drink);
// The number on a bottle: its ABV, Astaquila's being her intoxication.
int BottleAbv(const Match &match, Drink drink);
// The next turn after one without a bust.
void NextTurn(Match &match);
// Whether iGlass can be picked at all (not smashed).
bool GlassPresent(const Match &match, int iGlass);

// Femme's rules (rules.hpp, rules.cpp): the hooks the match needs.
// A new suggestion for the level; `refused` is the one just turned down (or an empty one). Her intoxication in percent of her
// maximum picks the rules that need it (Astaquila) and the weights that scale with it (Last Call).
rules::Suggestion SuggestRule(Match &match, const rules::Suggestion &refused);
// Accept: the rule is in force (replacing the one before) and what it does at once (Chaos Trick: every card in hand changes,
// Hangover: one becomes a Bad Buzz, Astaquila: her intoxication is halved, Limit: this turn's one card type is chosen).
// A Hangover takes a card from the hand or the buff row (not a Bad Buzz +1) and puts a Bad Buzz +1 in the buff row.
void ApplyRule(Match &match, const rules::Suggestion &suggestion);
// Limit: chooses the turn's one card type from the hand as the rule starts (ApplyRule, and NextTurn while one is in force);
// EndRule clears it.
void PickLimit(Match &match);
// DrawCard's bEndsFamSkillOnBegin: the rule in force ends (the gauge's carry stays).
void EndRule(Match &match);
// The gauge is full: she suggests (IsFamRuleGaugeFull).
bool GaugeFull(const Match &match);
// ResetFamRuleGauge, after Accept (the carry stays).
void ResetGauge(Match &match);
// Coins a card costs to use (Trick Tax) and are paid.
int TrickCost(const Match &match);
void PayTrick(Match &match);
// The same rule's change cost, paid for Change: coins -= cost.
bool CanPayRule(const Match &match, const rules::Suggestion &suggestion);
void PayRuleChange(Match &match, const rules::Suggestion &suggestion);

// Coins for a win or a draw: 2 x both intoxications, plus 5 a point of her overflow on an overkill (>= 10 over).
int VictoryCoins(const Match &match);
bool FemmeOverkill(const Match &match);
// The player's own overkill (TripDeath): busted and over the maximum by OVERKILL_MARGIN or more (0x144df4960).
bool PlayerOverkill(const Match &match);

// Femme's phase, 0 (her normal face) to 4 (all of level 4), which picks her idle drawing and her voice lists: the output column
// CurrentPhase of CT_MovieSource_Fam_V3's Idle rows (by the level and her intoxication).
int FemmePhase(const Match &match);
int FemmePhase(int iLevel, int intoxication);

// The trick cards. Each needs the player's intoxication at least TrickRequired of its rank (rules.md 8: 1/13/25/37 for Check
// and Doping, 2/14/26/38 for most, 10/22/34/46 for the Blessing and the Bell; the Kiss: the maximum less 4/3/2/1).
int TrickRank(Trick trick);                         // 0 to 3, from the souls: the highest it can have
// The rank a card has now (GetEffectiveTrickRank): the highest the player's intoxication is enough for, down to 0, which may still ask for more.
int TrickRank(const Match &match, Trick trick);
int TrickRequiredAt(Trick trick, int iRank);         // a card's at a rank, the Kiss's from the player's maximum: what the menu's card list says
int TrickRequired(Trick trick);                      // at its rank (the Kiss: its offset from the maximum, as a negative number)
int TrickRequired(const Match &match, Trick trick);  // at its rank now, with the Blessed Soul's -3 and the Kiss's maximum
#ifdef _DEBUG
extern std::array<bool, CARD_KINDS> g_FreeTricks;  // the debug menu: cards that need no intoxication
extern int g_iOverkillNext;                        // ... and who goes far over the maximum with the next glasses: 1 Femme, 2 the player
#endif
int TrickId(Trick trick);                           // DA_SkillItemV2's SkillItemID: 1 to 10, 101 to 104, 201 to 204
// Coins the player gains, doubled under the Miser's Soul.
int Gained(const Match &match, int iCoins);
// The souls' effects at the round's start (after Start): the ones swallowed since the last match, in souls.hpp's ids.
void ApplySouls(Match &match, const uint8_t *pu8Ids, int iCount);
bool CanUseTrick(const Match &match, Trick trick);
bool AnyTrickUsable(const Match &match);
// A card from a drink's AdditionalSkills (Check 70, Double-Fist 20, Cool Off 10; the last two x0.7 for each copy held).
Trick DrawTrick(Match &match);
// A random card of the pool (the base three and the special drinks' unlocked ones, alike): Resetting Shot's.
Trick PoolTrick(Match &match);
void AddTrick(Match &match, Trick trick);   // up to HAND_MAX (over the limit until the player discards)
void RemoveTrick(Match &match, int iIndex);
// Cool Off: intoxication -8 (-10 at MAX) (not below 0), maximum -3, -2, -1, -1 by rank.
void CoolOff(Match &match);

// The cards' effects (each at the rank it has now).
int CheckExtraChance(const Match &match);           // Check: percent to check another glass too
void UseDoubleFist(Match &match);                   // takes two glasses; may halve the gain
void UseBlessing(Match &match, int iGlass);         // the glass's ABV x 2 to 5
bool UseBell(Match &match);                         // Femme drinks two glasses (true: it worked. false: you rang a bell at a demon for nothing)
void UseBreakthrough(Match &match, int iGlass);     // the glass smashed; the player no longer picks
void UseDoping(Match &match);
void HeavenHell(Match &match, int iGlass, bool bHeads);  // the glass turned into Water (the coin's heads) or Hellspirytus
void UseKiss(Match &match);
void UseResetShot(Match &match, int iUsedIndex);     // the other cards become random ones; maybe a Check
// The coin of Heaven or Hell: how many turns of it per second, from its rank (RotateSpeedPercent 100, 50, 25, 10).
float CoinSpeed(int iRank);  // the coin's drawings a second

// After Femme's and the player's drinks: the Pukey Kiss moves what the player gained to Femme. Judges both again.
// The cards a draw gives (one a glass the player drank, and a special glass's own, a Demon's Liver each under Doping, the
// Checks of Breakthrough); pFrom[i] is the special drink a card came from (Hellmouth: none).
int DrawCards(Match &match, Trick *pCards, Drink *pFrom);
// The turn's draw, after the cards were added: the buffs age, Doping's cards join them, the Kiss empties the hand.
void AgeBuffs(Match &match);
void AddBuff(Match &match, Trick card);
void ApplyHandReplace(Match &match);

uint32_t Next(Match &match);  // the match's random numbers
int Below(Match &match, int iCount);

} // namespace match
