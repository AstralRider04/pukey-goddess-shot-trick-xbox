// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "game/match.hpp"

#include <algorithm>

#include "game/souls.hpp"

namespace match {
namespace {

// DA_Drink_0010 to _0040: Alcohol and the bottle icon (T_BOTTLE_I_00_*).
// The special ones (DA_Drink_0050 to 0110): Alcohol, the bottle icon and AdditionalSpecialSkill, the card they give.
constexpr DrinkInfo DRINKS[ALL_DRINKS] = {
    {"SYS_02BOT_10_00", "bottle_hellmouth", 1, false, Trick::CHECK},
    {"SYS_02BOT_20_00", "bottle_hellquila", 5, false, Trick::CHECK},
    {"SYS_02BOT_30_00", "bottle_water", -3, false, Trick::CHECK},
    {"SYS_02BOT_40_00", "bottle_hellspirytus", 9, false, Trick::CHECK},
    {"SYS_02BOT_50_00", "bottle_lucifabsinthe", 1, true, Trick::HEAVEN_HELL},
    {"SYS_02BOT_60_00", "bottle_belphemead", 1, true, Trick::BELL},
    {"SYS_02BOT_70_00", "bottle_asmoretto", 1, true, Trick::PUKEY_KISS},
    {"SYS_02BOT_80_00", "bottle_satavodka", 5, true, Trick::BREAKTHROUGH},
    {"SYS_02BOT_90_00", "bottle_mamontreau", 5, true, Trick::DEMON_BLESSING},
    {"SYS_02BOT_100_00", "bottle_leviavit", 5, true, Trick::RESET_SHOT},
    {"SYS_02BOT_110_00", "bottle_beelzebourbon", 5, true, Trick::DOPING},
    {"SYS_02BOT_120_00", "bottle_astaquila", 1, true, Trick::CHECK, false},  // DA_Drink_0120: Alcohol 1, follows the bartender
};

// DA_SkillItemV2's RankRequiredAlcohol for ranks 0 to 3 (the Kiss's is an offset from the maximum: RankRequiredAlcoholMode
// OffsetFromAlcoholMax, 4/3/2/1 below it), the Cool Off's numbers and the other cards' by-rank values.
constexpr int REQUIRED[CARD_KINDS][4] = {{1, 13, 25, 37}, {2, 14, 26, 38}, {2, 14, 26, 38}, {10, 22, 34, 46}, {10, 22, 34, 46},
                                         {2, 14, 26, 38}, {1, 13, 25, 37}, {2, 14, 26, 38}, {-4, -3, -2, -1}, {2, 14, 26, 38}};
constexpr int COOL_ALCOHOL[4] = {8, 8, 8, 10}, COOL_MAX[4] = {3, 2, 1, 1};
constexpr int CHECK_EXTRA[4] = {0, 30, 60, 90};         // SelectGlass_CheckGlassAlcohol: another glass checked, percent
constexpr int HALVE_CHANCE[4] = {0, 10, 25, 50};        // Double-Fist: the gain halved
constexpr int BELL_CHANCE[4] = {50, 70, 90, 100};       // SelectGlassTwice_Fam's RandomPercent
constexpr int BREAK_CHECKS[4] = {0, 50, 100, 200};      // Breakthrough: Checks at the draw, in percent (200: two)
constexpr int RESET_CHECK[4] = {0, 25, 50, 100};        // Resetting Shot: a Check besides
constexpr float COIN_SPEED[4] = {60, 40, 24, 12};  // PF_COINFLIP_A_1212_0 to _3, by RotateSpeedPercent 100, 50, 25, 10
// Special drinks (0x144dee180, DA_MainGameRule's defaults): the base drink weighs 100 less SpecialDrinkRatePerKind for each unlocked
// special of the bottle's strength, at least BaseDrinkMinRate; each special weighs Weak/StrongSpecialDrinkWeight times its boost.
constexpr int SPECIAL_RATE = 10, BASE_MIN_RATE = 60, SPECIAL_WEIGHT = 50;
constexpr int START_TRICKS_MAX = 5;  // GetInitialActiveTrickCount: min(5, TrickCount + bonus)
// DA_MainGameRule.DrinkDeckPatterns: a turn's strong and weak bottles, picked by weight (0x144df7710).
struct DeckPattern { int m_iStrong, m_iWeight; };
constexpr DeckPattern DECK_PATTERNS[] = {{1, 45}, {2, 45}, {0, 5}, {3, 5}};

// DA_GameLevel_01 to _05: Rounds[i].FamAlcoholMax and RerollCostBase.
constexpr int FEMME_MAX[4][3] = {{6, 12, 18}, {36, 42, 48}, {66, 72, 78}, {108, 138, 168}};
constexpr int REROLL_COSTS[5] = {10, 20, 30, 40, 50};
// Level 5's 99 rounds in blocks (InternalLevel 1 to 12): Femme's maximum at the block's first round, one more each round. The first has
// 8 rounds, the others 9, the last only round 99.
constexpr int BLOCK_MAX[12] = {6, 23, 42, 62, 83, 105, 128, 152, 177, 203, 230, 258};
constexpr int LATE_REROLL_FROM = 11, LATE_REROLL_COST = 60;  // RerollCostBaseOverride
int g_iStoryLevel = 1;
int g_iChallengeRound = 1;
bool g_bStrong = false;
bool g_bAstaquilaDrink = false;  // DA_Drink_0120 unlocked: the Goddess Fragment is held
// DT_PlayerLevelStatus.XPToThisLevelHard of LEVEL 2 to 20.
constexpr int STRONG_TO_NEXT[PLAYER_LEVELS - 1] = {33, 38, 44, 50, 57, 64, 71, 79, 87, 96, 105, 114, 124, 134, 145, 156, 167, 179, 191};
int g_iChallengeBlock = 1;  // ChallengeMaxStartedInternalLevel
int Block(int iRound) { return iRound <= 8 ? 0 : (iRound - 9) / 9 + 1; }
// The first match of each new block (InternalLevel 2 to 12) has Femme as she is at level 4: rounds 9, 18, ... 99 without skips.
bool UsesLevel4(int iRound) { return Block(iRound) >= 1 && Block(iRound) + 1 > g_iChallengeBlock; }
// DT_PlayerLevelStatus (normal): AlcoholMax, LP, TrickCount, HandLimit, SoulCapacity, and the next row's XPToThisLevel.
constexpr PlayerStatus STATUS[PLAYER_LEVELS] = {
    {15, 0, 0, 2, 3, 30},
    {16, 0, 0, 3, 3, 33},
    {17, 1, 0, 3, 3, 37},
    {18, 1, 0, 3, 3, 41},
    {19, 1, 0, 3, 4, 45},
    {20, 2, 1, 4, 4, 50},
    {21, 2, 1, 4, 4, 54},
    {22, 2, 1, 4, 4, 59},
    {23, 2, 1, 4, 4, 64},
    {24, 3, 1, 4, 5, 69},
    {25, 3, 1, 5, 5, 75},
    {26, 3, 1, 5, 5, 80},
    {27, 3, 1, 5, 5, 86},
    {28, 3, 1, 5, 5, 92},
    {29, 3, 2, 5, 6, 98},
    {30, 3, 2, 6, 6, 105},
    {31, 3, 2, 6, 6, 111},
    {32, 3, 2, 6, 6, 118},
    {33, 3, 2, 6, 6, 125},
    {34, 3, 2, 7, 7, 125},
};
int g_iPlayerLevel = 1;
int g_iLives = 0;
constexpr int VICTORY_MULTIPLIER = 2;
constexpr int OVERKILL_MARGIN = 10;
constexpr int OVERKILL_COINS = 5;
constexpr int SPECIAL_BONUS = 5;
} // namespace
int g_iDebugLives = 0;
namespace {
// The most lives held: the level's, or what the debug menu gave.
int MostLives() { return std::max(StatusAt(g_iPlayerLevel).m_iLives, g_iDebugLives); }
} // namespace

const DrinkInfo &Info(Drink drink) { return DRINKS[static_cast<int>(drink)]; }

uint32_t Next(Match &match)
{
    // xorshift32
    uint32_t x = match.m_u32Random ? match.m_u32Random : 1;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    match.m_u32Random = x;
    return x;
}

int Below(Match &match, int iCount) { return iCount <= 1 ? 0 : static_cast<int>(Next(match) % static_cast<uint32_t>(iCount)); }

void SetLevel(int iLevel) { g_iStoryLevel = std::clamp(iLevel, 1, 5); }
int Level() { return g_iStoryLevel; }
void SetChallengeRound(int iRound) { g_iChallengeRound = std::clamp(iRound, 1, CHALLENGE_ROUNDS); }
void SetChallengeBlock(int iBlock) { g_iChallengeBlock = std::clamp(iBlock, 1, 12); }
int ChallengeBlock() { return g_iChallengeBlock; }
void ChallengeRoundWon() { g_iChallengeBlock = std::max(g_iChallengeBlock, Block(g_iChallengeRound) + 1); }

int TableLevel()
{
    if (g_iStoryLevel != CHALLENGE)
        return g_iStoryLevel;
    return UsesLevel4(g_iChallengeRound) ? 4 : std::min(Block(g_iChallengeRound) / 3 + 1, 3);
}

bool CanSkip(const RoundSkip &skip, int iRound, int iCoins) { return iCoins >= skip.m_iCoins && iRound + skip.m_iRounds <= CHALLENGE_ROUNDS; }
PlayerStatus StatusAt(int iLevel)
{
    int i = std::clamp(iLevel, 1, PLAYER_LEVELS) - 1;
    PlayerStatus status = STATUS[i];
    if (Strong())
        status.m_iToNext = STRONG_TO_NEXT[std::min(i, PLAYER_LEVELS - 2)];
    return status;
}
int MaxExperience() { return ExperienceFor(PLAYER_LEVELS); }
void SetStrong(bool bOn) { g_bStrong = bOn; }
void SetAstaquilaDrink(bool bUnlocked) { g_bAstaquilaDrink = bUnlocked; }
bool Strong() { return g_bStrong || g_iStoryLevel == CHALLENGE; }

int ExperienceFor(int iLevel)
{
    int iTotal = 0;
    for (int i = 1; i < std::min(iLevel, PLAYER_LEVELS); i++)
        iTotal += StatusAt(i).m_iToNext;
    return iTotal;
}

int LevelAt(int iExperience)
{
    int iLevel = 1;
    while (iLevel < PLAYER_LEVELS && iExperience >= ExperienceFor(iLevel + 1))
        iLevel++;
    return iLevel;
}

void SetPlayerLevel(int iLevel) { g_iPlayerLevel = std::clamp(iLevel, 1, PLAYER_LEVELS); }
int PlayerLevel() { return g_iPlayerLevel; }
int Lives() { return std::min(g_iLives, MostLives()); }
void SetLives(int iCount) { g_iLives = std::clamp(iCount, 0, MostLives()); }
void RefillLives() { g_iLives = StatusAt(g_iPlayerLevel).m_iLives; }
void GainLivesForLevel(int iOldLevel)
{
    g_iLives = std::min(g_iLives + std::max(0, StatusAt(g_iPlayerLevel).m_iLives - StatusAt(iOldLevel).m_iLives), MostLives());
}
int FemmeMax(int iRound)
{
    if (g_iStoryLevel != CHALLENGE)
        return FEMME_MAX[g_iStoryLevel - 1][std::clamp(iRound, 0, 2)] * (g_bStrong ? 3 : 2) / 2;  // FamAlcoholMaxMultiplier 1.5
    int iBlock = Block(iRound + 1), iFirst = iBlock == 0 ? 1 : 9 * iBlock;
    return (BLOCK_MAX[iBlock] + iRound + 1 - iFirst) * 3 / 2;  // (always [Strong])
}

void Start(Match &match, int iRound, uint32_t u32Seed)
{
    int iCoins = match.m_iCoins, iDrunk = match.m_iDrunk;
    match = Match{};
    match.m_iCoins = iCoins;  // the player's coins carry over, and what was drunk before a draw
    match.m_iDrunk = iDrunk;
    match.m_u32Random = u32Seed ? u32Seed : 1;
    match.m_iRound = iRound;
    const PlayerStatus &status = StatusAt(g_iPlayerLevel);
    match.m_Player.m_iMax = status.m_iAlcoholMax + souls::MaxBonus();  // the passive souls
    match.m_iHandLimit = status.m_iHandLimit + souls::HandBonus();
    match.m_iFreeChanges = souls::FreeChangeBonus();  // the free Change of DA_Soul_Unique_Ice01 to 03
    match.m_Boost.fill(1.0f);
    match.m_Femme.m_iMax = FemmeMax(iRound);
    match.m_iFollowAbv = 0;
    // ResetCurrentSkillItemsToInitial (0x144e0ffa0): Starting Hand Size cards (at most 5) while the hand has room, each drawn from the
    // initially unlocked drinks' AdditionalSkills with HandCountDrawDecay, as a glass's card.
    for (int i = 0; i < std::min(status.m_iStartTricks, START_TRICKS_MAX) && match.m_iHandCount < match.m_iHandLimit; i++)
        AddTrick(match, DrawTrick(match));
}

namespace {
// A bottle of the class (strong or weak): a special drink of it with its rate, else the plain one. Sudden Death's AllowedAlcohols
// (5 and 9) let a drink in by its ABV alone, without the strong-or-weak draw (0x144dee7b9): that is every strong special, and its
// TemporarilyDrawableDrinks make Hellspirytus a plain drink beside Hellquila, the two drawn evenly.
Drink DealOne(Match &match, bool bStrong, bool bSuddenDeath)
{
    int aKinds[SPECIALS], iCount = 0;
    float aWeights[SPECIALS], flSpecials = 0;
    for (int d = FIRST_SPECIAL; d < DRINK_KINDS; d++)
        if ((DRINKS[d].m_iAbv >= STRONG) == bStrong && souls::DrinkUnlocked(d)) {
            aKinds[iCount] = d;
            aWeights[iCount] = std::max(match.m_Boost[static_cast<size_t>(d - FIRST_SPECIAL)], 0.0f) * SPECIAL_WEIGHT;
            flSpecials += aWeights[iCount++];
        }
    const float flBase = static_cast<float>(std::clamp(100 - SPECIAL_RATE * iCount, BASE_MIN_RATE, 100));
    const float flRoll = static_cast<float>(Next(match) % 10000u) / 100.0f;  // 0 to 100, as rand() & 0x7FFF x 100 / 32767
    if (flSpecials > 0 && flRoll >= flBase * 100.0f / (flBase + flSpecials)) {
        float flPick = static_cast<float>(Next(match) % 10000u) / 10000.0f * flSpecials;
        for (int i = 0; i < iCount; i++) {
            if (flPick < aWeights[i] || i == iCount - 1)
                return static_cast<Drink>(aKinds[i]);
            flPick -= aWeights[i];
        }
    }
    if (bSuddenDeath)
        return Below(match, 2) == 0 ? Drink::HELLQUILA : Drink::HELLSPIRYTUS;
    return bStrong ? Drink::HELLQUILA : Drink::HELLMOUTH;
}

int PatternStrong(Match &match)
{
    int iTotal = 0;
    for (const DeckPattern &pattern : DECK_PATTERNS)
        iTotal += pattern.m_iWeight;
    int iRoll = 1 + Below(match, iTotal);  // RandRange(1, total)
    for (const DeckPattern &pattern : DECK_PATTERNS) {
        if (iRoll <= pattern.m_iWeight)
            return pattern.m_iStrong;
        iRoll -= pattern.m_iWeight;
    }
    return DECK_PATTERNS[0].m_iStrong;
}
} // namespace

void DealBottles(Match &match)
{
    match.m_iFollowAbv = match.m_Femme.m_iIntoxication;  // Astaquila's number, her intoxication as the bottles come
    const bool bSuddenDeath = rules::OnlyStrong(match.m_Rule);
    const int iStrong = bSuddenDeath ? BOTTLES : PatternStrong(match);  // the strong bottles first, then the weak
    for (int i = 0; i < BOTTLES; i++) {
        Drink &bottle = match.m_Bottles[static_cast<size_t>(i)];
        bottle = DealOne(match, i < iStrong, bSuddenDeath);
        // The bottle rules' transforms (Water Chaser, Hellspirytus).
        bottle = static_cast<Drink>(rules::TransformBottle(match.m_Rule, static_cast<int>(bottle), Info(bottle).m_iAbv >= STRONG, match.m_u32Random));
    }
    // GetSortedDrinks (0x144dea0f0): the highest Alcohol first, then the lower DrinkID (the order of Drink).
    std::sort(match.m_Bottles.begin(), match.m_Bottles.end(), [&match](Drink a, Drink b) {
        int iA = BottleAbv(match, a), iB = BottleAbv(match, b);
        return iA != iB ? iA > iB : static_cast<int>(a) < static_cast<int>(b);
    });
}

int ChangeCost(const Match &match)
{
    int iPaid = match.m_iChanges - match.m_iFreeChanges;  // the Intolerant Soul: one more free
    int iCost = g_iStoryLevel == CHALLENGE && match.m_iRound + 1 >= LATE_REROLL_FROM ? LATE_REROLL_COST : REROLL_COSTS[g_iStoryLevel - 1];
    return std::max(0, iPaid) * iCost * rules::CoinMultiplier(match.m_Rule);
}

bool CanChange(const Match &match) { return match.m_iCoins >= ChangeCost(match); }

void Change(Match &match)
{
    match.m_iCoins -= ChangeCost(match);
    match.m_iChanges++;
    DealBottles(match);
}

// CalcDrinkDeckBonus (0x144decde0): the ABVs, +SPECIAL_BONUS a special, x1.5 for two of one Alcohol and x2 for three.
Bonus DeckBonus(const Match &match)
{
    Bonus bonus;
    int iSame = 1;
    for (int i = 0; i < BOTTLES; i++) {
        bonus.m_iBase += BottleAbv(match, match.m_Bottles[i]);
        bonus.m_iSpecial += Info(match.m_Bottles[i]).m_bSpecial ? 1 : 0;
        int iCount = 0;
        for (int j = 0; j < BOTTLES; j++)
            iCount += BottleAbv(match, match.m_Bottles[j]) == BottleAbv(match, match.m_Bottles[i]);  // OutSameAlcoholCount: alike by Alcohol
        iSame = std::max(iSame, iCount);
    }
    int iTotal = bonus.m_iBase + SPECIAL_BONUS * bonus.m_iSpecial;
    bonus.m_flType = iSame == 3 ? 2.0f : iSame == 2 ? 1.5f : 1.0f;
    bonus.m_iCoins = std::max(0, static_cast<int>(static_cast<float>(iTotal) * bonus.m_flType));
    return bonus;
}

void LockIn(Match &match)
{
    match.m_iCoins = std::min(MAX_COINS, match.m_iCoins + Gained(match, DeckBonus(match).m_iCoins));
    match.m_iFollowAbv = match.m_Femme.m_iIntoxication;
    match.m_Glasses = match.m_Bottles;
    for (int i = BOTTLES - 1; i > 0; i--)  // GlassPlacementHandler.Shuffle
        std::swap(match.m_Glasses[i], match.m_Glasses[Below(match, i + 1)]);
    match.m_iPlayerGlass = match.m_iFemmeGlass = match.m_iFemmeGlass2 = -1;
    match.m_GlassMultiplier = {1, 1, 1};
    match.m_Smashed = {};
    match.m_Opened = {};
}

void PlayerTakes(Match &match, int iGlass)
{
    if (match.m_bDoubleFist && match.m_iPlayerGlass >= 0)
        match.m_iPlayerGlass2 = iGlass;
    else
        match.m_iPlayerGlass = iGlass;
}

namespace {
// The glasses nobody has taken or smashed.
int Left(const Match &match, int *piOut)
{
    int iCount = 0;
    for (int i = 0; i < BOTTLES; i++)
        if (i != match.m_iPlayerGlass && i != match.m_iPlayerGlass2 && i != match.m_iFemmeGlass && i != match.m_iFemmeGlass2 && !match.m_Smashed[static_cast<size_t>(i)])
            piOut[iCount++] = i;
    return iCount;
}
} // namespace

int FemmeTakes(Match &match)
{
    int aLeft[BOTTLES];
    int iCount = Left(match, aLeft);
    match.m_iFemmeGlass = iCount > 0 ? aLeft[Below(match, iCount)] : -1;
    return match.m_iFemmeGlass;
}

int FemmeTakesSecond(Match &match)
{
    int aLeft[BOTTLES];
    int iCount = Left(match, aLeft);
    match.m_iFemmeGlass2 = iCount > 0 ? aLeft[Below(match, iCount)] : -1;
    return match.m_iFemmeGlass2;
}

int LeftoverGlass(const Match &match)
{
    int aLeft[BOTTLES];
    return Left(match, aLeft) > 0 ? aLeft[0] : -1;
}

bool GlassPresent(const Match &match, int iGlass) { return !match.m_Smashed[static_cast<size_t>(iGlass)]; }

int GlassValue(const Match &match, int iGlass)
{
    return std::clamp(GlassAbv(match, match.m_Glasses[static_cast<size_t>(iGlass)]) * match.m_GlassMultiplier[static_cast<size_t>(iGlass)], -99, 99);
}

int BottleAbv(const Match &match, Drink drink) { return drink == Drink::ASTAQUILA ? match.m_iFollowAbv : Info(drink).m_iAbv; }

int GlassAbv(const Match &match, Drink drink) { return rules::GlassAbv(match.m_Rule, BottleAbv(match, drink), drink == Drink::WATER); }

namespace {
constexpr int GLASS_LIMIT = 99;  // a glass's alcohol is held to -99 .. 99 at each step of the drink
int ClampGlass(int iAlcohol) { return std::clamp(iAlcohol, -GLASS_LIMIT, GLASS_LIMIT); }

// A Demon's Liver (-N) or Bad Buzz (+N) in play: the Value its BP_DrinkResultEffect_AddAlcohol adds to each glass.
int BuffValue(Trick card)
{
    int iCard = static_cast<int>(card);
    return iCard >= static_cast<int>(Trick::BUZZ_1) ? iCard - static_cast<int>(Trick::BUZZ_1) + 1 : -(iCard - static_cast<int>(Trick::LIVER_1) + 1);
}

// A glass's result for the player (0x144da9910): each buff in turn adds its Value; water (bIgnorePerGlassAlcoholEffects) takes
// only a buff that raises it, and any other glass is then floored at 0.
int PlayerGlass(const Match &match, int iGlass)
{
    int iAlcohol = GlassValue(match, iGlass);
    if (match.m_iBuffCount == 0)
        return iAlcohol;
    const bool bIgnoresBuffs = match.m_Glasses[static_cast<size_t>(iGlass)] == Drink::WATER;
    for (int i = 0; i < match.m_iBuffCount; i++) {
        int iBuffed = ClampGlass(iAlcohol) + BuffValue(match.m_Buffs[static_cast<size_t>(i)].m_Card);
        if (!bIgnoresBuffs || iBuffed > ClampGlass(iAlcohol))
            iAlcohol = iBuffed;
    }
    return ClampGlass(bIgnoresBuffs ? iAlcohol : std::max(0, iAlcohol));
}
} // namespace

int PlayerGain(const Match &match)
{
    int iSum = 0;
    for (int iGlass : {match.m_iPlayerGlass, match.m_iPlayerGlass2})
        if (iGlass >= 0)
            iSum += PlayerGlass(match, iGlass);
    // Double-Fist's BP_DrinkResultEffect_MultiplyAlco, on the total after the glasses: x0.5, truncated, when above 0.
    if (match.m_bHalve && iSum > 0)
        iSum /= 2;
    return iSum;
}

namespace {
// What her glasses hold (before Demon's Decree turns it round).
int FemmeDrunk(const Match &match)
{
    int iSum = 0;
    for (int iGlass : {match.m_iFemmeGlass, match.m_iFemmeGlass2})
        if (iGlass >= 0)
            iSum += GlassValue(match, iGlass);
    return iSum;
}
} // namespace

int FemmeGain(const Match &match) { return rules::FemmeDrinkReduces(match.m_Rule) ? -FemmeDrunk(match) : FemmeDrunk(match); }  // Demon's Decree

namespace {
void Drinks(Drinker &drinker, int iValue)
{
    drinker.m_iIntoxication = std::max(0, drinker.m_iIntoxication + std::clamp(iValue, -99, 99));
    if (drinker.m_iIntoxication >= drinker.m_iMax)
        drinker.m_bBusted = true;
}

Outcome Judged(const Match &match)
{
    if (match.m_Femme.m_bBusted && match.m_Player.m_bBusted)
        return Outcome::DRAW;
    if (match.m_Femme.m_bBusted)
        return Outcome::PLAYER_WINS;
    if (match.m_Player.m_bBusted)
        return Outcome::FEMME_WINS;
    return Outcome::GOING_ON;
}
} // namespace

namespace {
// Femme drinks. Under Last Call her BCS_DrinkResultEffect_OverkillOnly (0x144dd6880) turns a drink that would leave her at her
// maximum or up to 10 over it into one that leaves her at maximum - 6. A bust-immune drink (0x144dab130) cannot bust her.
void FemmeDrinks(Match &match, int iValue, bool bBustImmune = false)
{
    Drinker &femme = match.m_Femme;
    int iAfter = std::max(0, femme.m_iIntoxication + std::clamp(iValue, -99, 99));
    if (rules::LastCall(match.m_Rule) && iAfter >= femme.m_iMax && iAfter - femme.m_iMax < rules::OVERKILL_MARGIN)
        iAfter = std::max(0, femme.m_iMax - rules::LAST_CALL_BACK);
    femme.m_iIntoxication = iAfter;
    if (!bBustImmune && femme.m_iIntoxication >= femme.m_iMax)
        femme.m_bBusted = true;
}
} // namespace

#ifdef _DEBUG
int g_iOverkillNext = 0;

namespace {
// The debug menu's overkill: that drinker twice the margin over the maximum, the other one not bust.
void ForceOverkill(Match &match)
{
    if (g_iOverkillNext == 0)
        return;
    Drinker &over = g_iOverkillNext == 1 ? match.m_Femme : match.m_Player, &other = g_iOverkillNext == 1 ? match.m_Player : match.m_Femme;
    over.m_iIntoxication = std::max(over.m_iIntoxication, over.m_iMax + 2 * OVERKILL_MARGIN);
    over.m_bBusted = true;
    other.m_iIntoxication = std::min(other.m_iIntoxication, other.m_iMax - 1);
    other.m_bBusted = false;
}
} // namespace
#endif

Outcome DrinkGlasses(Match &match)
{
#ifdef _DEBUG
    ForceOverkill(match);
#endif
    // Under Last Call her own glass cannot bust her while his Pukey Kiss is pending: she is judged when the kiss's drink lands.
    const bool bAwaitsKiss = match.m_bKiss && rules::LastCall(match.m_Rule);
    FemmeDrinks(match, FemmeGain(match), bAwaitsKiss);
    match.m_FemmeOwn = match.m_Femme;
    match.m_iFemmeGlasses = rules::FillGauge(match.m_Rule, match.m_iFemmeGlasses, match.m_iFemmeGlass2 >= 0 ? 2 : 1);
    int iGain = PlayerGain(match);
    // Femme's Blessing (PlayerMaxDownUnlessStronger): his drink not stronger than hers, his maximum falls before his glasses count.
    if (rules::Blessing(match.m_Rule) && iGain <= FemmeDrunk(match))
        match.m_Player.m_iMax = std::max(0, match.m_Player.m_iMax - rules::BLESSING_DROP);
    match.m_iKissGain = 0;
    if (match.m_bKiss) {
        // Pukey Kiss (BCS_DrinkResultEffect_GiveDeltaAlcohol, queued after its movie in CS_Battle_Trick_PukeyKiss_AfterCheer, so
        // after Double-Fist's halving): the player's result becomes 0 and Femme takes what was above 0.
        // Its drink reaches her through her own effects (0x144dab980): Demon's Decree's InvertAlcohol, then Last Call's OverkillOnly.
        match.m_iKissGain = std::max(0, iGain);
        iGain = 0;  // no xp for this one. what did you think you'd learn
        FemmeDrinks(match, rules::FemmeDrinkReduces(match.m_Rule) ? -match.m_iKissGain : match.m_iKissGain);
    }
    Drinks(match.m_Player, iGain);
    match.m_iDrunk += std::max(0, iGain);  // AddRunAlcoholConsumed: the result after its effects (0x144da9b50)
#ifdef _DEBUG
    ForceOverkill(match);
    g_iOverkillNext = 0;
#endif
    return Judged(match);
}

void NextTurn(Match &match)
{
    match.m_iTurn++;
    match.m_iChanges = 0;
    match.m_iPlayerGlass = match.m_iFemmeGlass = match.m_iFemmeGlass2 = -1;
    match.m_bDoubleFist = false;
    match.m_iPlayerGlass2 = -1;
    match.m_GlassMultiplier = {1, 1, 1};
    match.m_Smashed = {};
    match.m_Opened = {};
    match.m_bBell = match.m_bHalve = match.m_bBreakthrough = match.m_bKiss = false;
    match.m_Dopings = {};
    match.m_iBreakChecks = 0;
    match.m_iKissGain = 0;
    PickLimit(match);  // Limit: this turn's one type of card
}

int TrickRank(Trick trick)
{
    int iIndex = static_cast<int>(trick);
    return iIndex < CARD_KINDS ? std::clamp(souls::CardRank(iIndex), 0, 3) : 0;
}

int TrickId(Trick trick)
{
    int i = static_cast<int>(trick);
    return i < CARD_KINDS ? i + 1 : i < static_cast<int>(Trick::BUZZ_1) ? 101 + (i - static_cast<int>(Trick::LIVER_1)) : 201 + (i - static_cast<int>(Trick::BUZZ_1));
}

int TrickRequired(Trick trick)
{
    return IsBuff(trick) ? 0 : REQUIRED[static_cast<int>(trick)][TrickRank(trick)];
}

int TrickRequiredAt(Trick trick, int iRank)
{
    int iRequired = REQUIRED[static_cast<int>(trick)][std::clamp(iRank, 0, 3)];
    return trick == Trick::PUKEY_KISS ? std::max(0, iRequired + StatusAt(PlayerLevel()).m_iAlcoholMax + souls::MaxBonus()) : iRequired;
}

#ifdef _DEBUG
std::array<bool, CARD_KINDS> g_FreeTricks{};
#endif

namespace {

int RequiredNow(const Match &match, Trick trick, int iRank)
{
    int iRequired = REQUIRED[static_cast<int>(trick)][iRank];
    if (trick == Trick::PUKEY_KISS)
        iRequired += match.m_Player.m_iMax;  // OffsetFromAlcoholMax
    return std::max(0, iRequired - (iRequired > 0 ? match.m_iRequiredOffset : 0) + rules::TrickRequiredExtra(match.m_Rule));  // the Blessed Soul's -3 each
}

bool IsFree([[maybe_unused]] Trick trick)
{
#ifdef _DEBUG
    return !IsBuff(trick) && g_FreeTricks[static_cast<size_t>(trick)];
#else
    return false;
#endif
}

} // namespace

int TrickRank(const Match &match, Trick trick)
{
    int iRank = TrickRank(trick);
    while (iRank > 0 && !IsFree(trick) && match.m_Player.m_iIntoxication < RequiredNow(match, trick, iRank))
        iRank--;
    return iRank;
}

int TrickRequired(const Match &match, Trick trick)
{
    return IsBuff(trick) || IsFree(trick) ? 0 : RequiredNow(match, trick, TrickRank(match, trick));
}

bool CanUseTrick(const Match &match, Trick trick)
{
    if (IsBuff(trick) || match.m_Player.m_iIntoxication < TrickRequired(match, trick) || match.m_iCoins < TrickCost(match))
        return false;
    if (match.m_iLimitType >= 0 && static_cast<int>(trick) != match.m_iLimitType)  // Limit
        return false;
    switch (trick) {
    case Trick::CHECK:  // bRequiresUnopenedGlass
        for (int i = 0; i < BOTTLES; i++)
            if (!match.m_Opened[static_cast<size_t>(i)] && GlassPresent(match, i))
                return true;
        return false;
    case Trick::PUKEY_KISS:
        return !match.m_bKiss;
    default:
        return true;
    }
}

int Gained(const Match &match, int iCoins) { return iCoins * match.m_iCoinMultiplier * rules::CoinMultiplier(match.m_Rule); }

void ApplySouls(Match &match, const uint8_t *pu8Ids, int iCount)
{
    match.m_iSoulCount = std::min(iCount, static_cast<int>(match.m_Souls.size()));
    for (int i = 0; i < match.m_iSoulCount; i++) {
        int iId = pu8Ids[i];
        match.m_Souls[static_cast<size_t>(i)] = static_cast<uint8_t>(iId);
        const souls::Def &def = souls::Get(iId);
        if (iId == souls::DRUNKARD)
            match.m_Player.m_iMax += DRUNKARD_MAX;
        else if (iId == souls::BLESSED) {
            match.m_iRequiredOffset += BLESSED_REQUIRED;
            AddTrick(match, static_cast<Trick>(Below(match, 3)));  // DrawSkillItemCandidates: the three cards, weight 1 each
        } else if (iId == souls::MISER)
            match.m_iCoinMultiplier *= 2;
        else if (iId == souls::REJECTION)
            match.m_iFreeChanges++;
        else if (def.m_Kind == souls::Kind::NEXT_ROUND && def.m_i8Drink >= FIRST_SPECIAL)
            match.m_Boost[static_cast<size_t>(def.m_i8Drink - FIRST_SPECIAL)] *= 2.0f;  // SpecialDrinkRateBoosts x2
    }
}

bool AnyTrickUsable(const Match &match)
{
    for (int i = 0; i < match.m_iHandCount; i++)
        if (CanUseTrick(match, match.m_Hand[static_cast<size_t>(i)]))
            return true;
    return false;
}

Trick DrawTrick(Match &match)
{
    float aWeights[3] = {70, 20, 10};
    for (int i = 0; i < match.m_iHandCount; i++) {
        Trick held = match.m_Hand[static_cast<size_t>(i)];
        if (held != Trick::CHECK && static_cast<int>(held) < 3)
            aWeights[static_cast<int>(held)] *= 0.7f;  // HandCountDrawDecay
    }
    float flTotal = aWeights[0] + aWeights[1] + aWeights[2];
    float flRoll = static_cast<float>(Next(match) % 10000u) / 10000.0f * flTotal;
    for (int i = 0; i < 2; i++) {
        if (flRoll < aWeights[i])
            return static_cast<Trick>(i);
        flRoll -= aWeights[i];
    }
    return Trick::COOL_OFF;
}

Trick PoolTrick(Match &match)
{
    Trick aPool[CARD_KINDS];
    int iCount = 0;
    for (int i = 0; i < 3; i++)
        aPool[iCount++] = static_cast<Trick>(i);
    for (int d = FIRST_SPECIAL; d < DRINK_KINDS; d++)
        if (souls::DrinkUnlocked(d))
            aPool[iCount++] = DRINKS[d].m_Card;
    return aPool[Below(match, iCount)];
}

void AddTrick(Match &match, Trick trick)
{
    if (match.m_iHandCount < HAND_MAX)
        match.m_Hand[static_cast<size_t>(match.m_iHandCount++)] = trick;
}

void RemoveTrick(Match &match, int iIndex)
{
    if (iIndex < 0 || iIndex >= match.m_iHandCount)
        return;
    for (int i = iIndex; i + 1 < match.m_iHandCount; i++)
        match.m_Hand[static_cast<size_t>(i)] = match.m_Hand[static_cast<size_t>(i + 1)];
    match.m_iHandCount--;
}

void CoolOff(Match &match)
{
    int iRank = TrickRank(match, Trick::COOL_OFF);
    match.m_iCoolOffs++;
    match.m_Player.m_iIntoxication = std::max(0, match.m_Player.m_iIntoxication - COOL_ALCOHOL[iRank]);
    match.m_Player.m_iMax = std::max(1, match.m_Player.m_iMax - COOL_MAX[iRank]);
}

int CheckExtraChance(const Match &match) { return CHECK_EXTRA[TrickRank(match, Trick::CHECK)]; }

void UseDoubleFist(Match &match)
{
    match.m_bDoubleFist = true;  // bForceMoveToSelectGlass: straight to the pick
    match.m_bHalve = Below(match, 100) < HALVE_CHANCE[TrickRank(match, Trick::DOUBLE_FIST)];
}

void UseBlessing(Match &match, int iGlass)
{
    // BP_SkillEffect_SelectGlass_MultiplyAlcohol: Multiply 2 (default), 3, 4, 5 by rank; the glass then shows to the player.
    match.m_GlassMultiplier[static_cast<size_t>(iGlass)] *= 2 + TrickRank(match, Trick::DEMON_BLESSING);
    match.m_Opened[static_cast<size_t>(iGlass)] = true;
}

bool UseBell(Match &match)
{
    // BP_SkillEffect_SelectGlassTwice_Fam: RandomPercent >= a roll of 1 to 100; the tag Drink.Twice.Fam lets her pick again.
    match.m_bBell = 1 + Below(match, 100) <= BELL_CHANCE[TrickRank(match, Trick::BELL)];
    return match.m_bBell;
}

void UseBreakthrough(Match &match, int iGlass)
{
    match.m_Smashed[static_cast<size_t>(iGlass)] = true;
    match.m_bBreakthrough = true;
    int iPercent = BREAK_CHECKS[TrickRank(match, Trick::BREAKTHROUGH)];
    match.m_iBreakChecks += iPercent >= 200 ? 2 : (iPercent >= 100 || 1 + Below(match, 100) <= iPercent) ? 1 : 0;
}

void UseDoping(Match &match)
{
    Match::Dopings &dopings = match.m_Dopings;
    if (dopings.m_iCount < HAND_MAX)
        dopings.m_aRank[static_cast<size_t>(dopings.m_iCount++)] = TrickRank(match, Trick::DOPING);
}

float CoinSpeed(int iRank) { return COIN_SPEED[std::clamp(iRank, 0, 3)]; }

void HeavenHell(Match &match, int iGlass, bool bHeads)
{
    // GA_SkillEffect_SelectGlass_ChangeDrinkByCoinflip: heads (the skull) is DA_Drink_0030, the Water; tails Hellspirytus.
    match.m_Glasses[static_cast<size_t>(iGlass)] = bHeads ? Drink::WATER : Drink::HELLSPIRYTUS;
    match.m_Opened[static_cast<size_t>(iGlass)] = true;
}

// sharing is caring
void UseKiss(Match &match)
{
    match.m_bKiss = match.m_bKissUsed = true;
    match.m_iKissRank = TrickRank(match, Trick::PUKEY_KISS);
    match.m_iHandReplace = match.m_iKissRank;  // the hand after the next draw: that many Checks
}

void UseResetShot(Match &match, int)
{
    // BP_SkillEffect_ChangeOtherCardRandom: each card left in the hand becomes one of the pool; and maybe a Check besides.
    for (int i = 0; i < match.m_iHandCount; i++)
        match.m_Hand[static_cast<size_t>(i)] = PoolTrick(match);
    int iChance = RESET_CHECK[TrickRank(match, Trick::RESET_SHOT)];
    if (iChance >= 100 || 1 + Below(match, 100) <= iChance)
        AddTrick(match, Trick::CHECK);
}

int DrawCards(Match &match, Trick *pCards, Drink *pFrom)
{
    int iCount = 0;
    int aGlasses[2] = {match.m_iPlayerGlass, match.m_iPlayerGlass2};
    for (int iGlass : aGlasses) {
        if (iGlass < 0)
            continue;
        if (iCount < DRAW_MAX) {
            pFrom[iCount] = Drink::HELLMOUTH;
            pCards[iCount++] = DrawTrick(match);  // the drink's AdditionalSkills
        }
        Drink drink = match.m_Glasses[static_cast<size_t>(iGlass)];
        if (Info(drink).m_bSpecial && Info(drink).m_bHasCard && iCount < DRAW_MAX) {
            pFrom[iCount] = drink;
            pCards[iCount++] = Info(drink).m_Card;  // AdditionalSpecialSkill
        }
    }
    // GA_MainGameState_DrawCard then gives every card of each DrawCardEffects entry in order: Breakthrough's (queued as it is
    // used), then each Doping's (queued at the drink, GetLastDrink: one for each glass).
    for (int i = 0; i < match.m_iBreakChecks && iCount < DRAW_MAX; i++) {
        pFrom[iCount] = Drink::HELLMOUTH;
        pCards[iCount++] = Trick::CHECK;  // AddDrawCard
    }
    const int iDrunk = (match.m_iPlayerGlass >= 0 ? 1 : 0) + (match.m_iPlayerGlass2 >= 0 ? 1 : 0);
    for (int i = 0; i < match.m_Dopings.m_iCount; i++)
        for (int j = 0; j < iDrunk && iCount < DRAW_MAX; j++) {
            pFrom[iCount] = Drink::HELLMOUTH;
            pCards[iCount++] = static_cast<Trick>(static_cast<int>(Trick::LIVER_1) + match.m_Dopings.m_aRank[static_cast<size_t>(i)]);
        }
    return iCount;
}

// Takes out the buff row's `iSkip`-th card that is not a Bad Buzz +1.
static void RemoveBuff(Match &match, int iSkip)
{
    for (int i = 0; i < match.m_iBuffCount; i++) {
        if (match.m_Buffs[static_cast<size_t>(i)].m_Card == Trick::BUZZ_1 || iSkip-- > 0)
            continue;
        for (int j = i + 1; j < match.m_iBuffCount; j++)
            match.m_Buffs[static_cast<size_t>(j - 1)] = match.m_Buffs[static_cast<size_t>(j)];
        match.m_iBuffCount--;
        return;
    }
}

void AgeBuffs(Match &match)
{
    int iKept = 0;
    for (int i = 0; i < match.m_iBuffCount; i++) {
        Match::Buff buff = match.m_Buffs[static_cast<size_t>(i)];
        if (--buff.m_iTurns > 0)
            match.m_Buffs[static_cast<size_t>(iKept++)] = buff;
    }
    match.m_iBuffCount = iKept;
}

void AddBuff(Match &match, Trick card)
{
    if (match.m_iBuffCount < BUFF_MAX)
        match.m_Buffs[static_cast<size_t>(match.m_iBuffCount++)] = Match::Buff{card, 2};  // AutoRemoveRemainTurn
}

void ApplyHandReplace(Match &match)
{
    if (match.m_iHandReplace < 0)
        return;
    match.m_iHandCount = 0;  // ClearCards, with the replacements (QueueReplaceHandOnNextDraw)
    for (int i = 0; i < match.m_iHandReplace; i++)
        AddTrick(match, Trick::CHECK);
    match.m_iHandReplace = -1;
}

bool FemmeOverkill(const Match &match)
{
    return match.m_Femme.m_iIntoxication - match.m_Femme.m_iMax >= OVERKILL_MARGIN && !match.m_Player.m_bBusted;
}

bool PlayerOverkill(const Match &match) { return match.m_Player.m_bBusted && match.m_Player.m_iIntoxication - match.m_Player.m_iMax >= OVERKILL_MARGIN; }

int VictoryCoins(const Match &match)
{
    int iCoins = VICTORY_MULTIPLIER * (match.m_Player.m_iIntoxication + match.m_Femme.m_iIntoxication);
    if (FemmeOverkill(match))
        iCoins += OVERKILL_COINS * (match.m_Femme.m_iIntoxication - match.m_Femme.m_iMax);
    return Gained(match, std::max(0, iCoins));
}

int FemmePhase(const Match &match) { return FemmePhase(TableLevel() == 4 ? 4 : g_iStoryLevel, match.m_Femme.m_iIntoxication); }

int FemmePhase(int iLevel, int intoxication)
{
    // The intoxication each of the phases 1 to 3 starts at (0: not at this level); level 4 is phase 4 throughout.
    static constexpr int STARTS[6][3] = {{9, 0, 0}, {9, 0, 0}, {9, 27, 0}, {14, 27, 41}, {0, 0, 0}, {19, 36, 55}};
    iLevel = std::clamp(iLevel, 0, 5);
    if (iLevel == 4)
        return 4;
    int iPhase = 0;
    for (int i = 0; i < 3; i++)
        if (STARTS[iLevel][i] > 0 && intoxication >= STARTS[iLevel][i])
            iPhase = i + 1;
    return iPhase;
}

} // namespace match

// ---- Femme's rules ---------------------------------------------------------------------------------------------------
namespace match {

rules::Suggestion SuggestRule(Match &match, const rules::Suggestion &refused)
{
    rules::FamLevel fam{match.m_Femme.m_iIntoxication, match.m_Femme.m_iMax};
    // (the list is the table level's, GetGameLevelData(GetFamTableGameLevel))
    rules::Unlocks unlocks{souls::UnlockedSpecials(), g_bAstaquilaDrink};
    return rules::Pick(TableLevel(), Strong(), unlocks, fam, match.m_Rule, refused, match.m_u32Random);
}

void ApplyRule(Match &match, const rules::Suggestion &suggestion)
{
    match.m_Rule.m_iRule = suggestion.m_iRule;
    match.m_Rule.m_iPartner = suggestion.m_iPartner;
    if (rules::ChangesAllTricks(match.m_Rule))  // Chaos Trick: ChangeAllTricksRandom
        for (int i = 0; i < match.m_iHandCount; i++)
            match.m_Hand[static_cast<size_t>(i)] = PoolTrick(match);
    if (rules::Hangs(match.m_Rule)) {
        // Hangover (ReplaceRandomTrick, 0x144dd5850): one of the player's cards at random, in hand or in the buff row, but not a Bad
        // Buzz +1 (bExcludeReplacementFromTargets), gives way to the ReplacementCandidates' Bad Buzz +1, which joins the same
        // list (0x144e0f570) and so shows in the buff row.
        int iBuffTargets = 0;
        for (int i = 0; i < match.m_iBuffCount; i++)
            iBuffTargets += match.m_Buffs[static_cast<size_t>(i)].m_Card != Trick::BUZZ_1;
        if (match.m_iHandCount + iBuffTargets > 0) {
            int iTarget = Below(match, match.m_iHandCount + iBuffTargets);
            if (iTarget < match.m_iHandCount)
                RemoveTrick(match, iTarget);
            else
                RemoveBuff(match, iTarget - match.m_iHandCount);
            AddBuff(match, Trick::BUZZ_1);
        }
    }
    if (rules::HalvesFemme(match.m_Rule)) {  // Astaquila (HalveFamAlcoholAstequila)
        match.m_Femme.m_iIntoxication /= 2;
        match.m_iFollowAbv = match.m_Femme.m_iIntoxication;
    }
    PickLimit(match);
}

constexpr int CHECK_REROLL_IN = 3;  // CheckRerollChance 1/3 (the ability's constructor, 0x144dd2990)

void PickLimit(Match &match)
{
    match.m_iLimitType = -1;
    if (!rules::LimitsTricks(match.m_Rule) || match.m_iHandCount == 0)
        return;
    // Limit (LockRandomTrickType, 0x144dd2e50): one of the distinct types in the hand, at random; only the types that can be used
    // now count, unless none can. Landing on Check, it draws once more with CheckRerollChance.
    std::array<int, HAND_MAX> aUsable{}, aAll{};
    int iUsable = 0, iAll = 0;
    auto addType = [](std::array<int, HAND_MAX> &aTypes, int &iCount, int iType) {
        for (int i = 0; i < iCount; i++)
            if (aTypes[static_cast<size_t>(i)] == iType)
                return;
        aTypes[static_cast<size_t>(iCount++)] = iType;
    };
    for (int i = 0; i < match.m_iHandCount; i++) {
        Trick card = match.m_Hand[static_cast<size_t>(i)];
        addType(aAll, iAll, static_cast<int>(card));
        if (CanUseTrick(match, card))
            addType(aUsable, iUsable, static_cast<int>(card));
    }
    const std::array<int, HAND_MAX> &aTypes = iUsable > 0 ? aUsable : aAll;
    int iTypes = iUsable > 0 ? iUsable : iAll;
    int iType = aTypes[static_cast<size_t>(Below(match, iTypes))];
    if (iType == static_cast<int>(Trick::CHECK) && Below(match, CHECK_REROLL_IN) == 0)
        iType = aTypes[static_cast<size_t>(Below(match, iTypes))];
    match.m_iLimitType = iType;
}

void EndRule(Match &match)
{
    match.m_Rule.m_iRule = rules::NONE;
    match.m_Rule.m_iPartner = rules::NONE;
    PickLimit(match);
}

bool GaugeFull(const Match &match) { return rules::GaugeFull(match.m_iFemmeGlasses); }
void ResetGauge(Match &match) { match.m_iFemmeGlasses = rules::ResetGauge(match.m_Rule, match.m_iFemmeGlasses); }

int TrickCost(const Match &match) { return rules::TrickCoinCost(match.m_Rule); }
void PayTrick(Match &match) { match.m_iCoins = std::max(0, match.m_iCoins - TrickCost(match)); }

bool CanPayRule(const Match &match, const rules::Suggestion &suggestion) { return match.m_iCoins >= suggestion.m_iCost; }
void PayRuleChange(Match &match, const rules::Suggestion &suggestion) { match.m_iCoins = std::max(0, match.m_iCoins - suggestion.m_iCost); }

} // namespace match
