// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "game/rules.hpp"

#include <algorithm>
#include <vector>

namespace rules {
namespace {

// DA_FamSkillItem_<id>: the category, texts and icon; the voice is CS_Battle_FamRule_Suggest's switch on FamSkillID. A rule with no
// icon of its own shows the placeholder bowl the data gives it (T_Bowl01_C). 10 has no text or voice ("10 has no lines") and is off.
constexpr Item ITEMS[] = {
    {DOUBLE, Category::RULE, "SYS_01RUL_01_00", "SYS_01RUL_01_01", "DOUBLE", "RuleIcon_01", true, 0, 0},
    {TRIPLE, Category::RULE, "SYS_01RUL_02_00", "SYS_01RUL_02_01", "TRIPLE", "RuleIcon_02", true, 0, 0},
    {CHASER, Category::BOTTLE, "SYS_01RUL_03_00", "SYS_01RUL_03_01", "CHASER", "RuleIcon_03", true, 0, 0},
    {HELLSPIRYTUS, Category::BOTTLE, "SYS_01RUL_04_00", "SYS_01RUL_04_01", "SPIRYTUS", nullptr, true, 0, 0},
    {SEVEN, Category::NONE, "SYS_01RUL_05_00", "SYS_01RUL_05_01", "SEVEN", "RuleIcon_05", false, 1, 0},
    {ASTAQUILA, Category::BOTTLE, "SYS_01RUL_06_00", "SYS_01RUL_06_01", "ASTARQUIL", "RuleIcon_06", true, 0, 50},
    {CHAOS, Category::CARD, "SYS_01RUL_07_00", "SYS_01RUL_07_01", "CHAOS", nullptr, true, 2, 0},
    {SUDDEN_DEATH, Category::BOTTLE, "SYS_01RUL_08_00", "SYS_01RUL_08_01", "SUDDENDEATH", "RuleIcon_08", true, 0, 0},
    {FOG, Category::CARD, "SYS_01RUL_09_00", "SYS_01RUL_09_01", "FOG", "RuleIcon_09", true, 0, 0},
    {ARMAGEDDON, Category::BOTTLE, "SYS_01RUL_11_00", "SYS_01RUL_11_01", "ARMAGEDDON", nullptr, true, 0, 0},
    {LIMIT, Category::CARD, "SYS_01RUL_12_00", "SYS_01RUL_12_01", "LIMIT", nullptr, true, 0, 0},
    {DECREE, Category::RULE, "SYS_01RUL_13_00", "SYS_01RUL_13_01", "DECREE", nullptr, true, 0, 0},
    {LAST_CALL, Category::RULE, "SYS_01RUL_14_00", "SYS_01RUL_14_01", "LAST", nullptr, true, 0, 0},
    {HANGOVER, Category::CARD, "SYS_01RUL_15_00", "SYS_01RUL_15_01", "HANGOVER", nullptr, true, 0, 0},
    {BLIND, Category::CARD, "SYS_01RUL_16_00", "SYS_01RUL_16_01", "BLIND", nullptr, false, 0, 0},
    {BLESSING, Category::RULE, "SYS_01RUL_17_00", "SYS_01RUL_17_01", "BLESS", nullptr, true, 0, 0},
    {PROHIBITION, Category::NONE, "SYS_01RUL_18_00", "SYS_01RUL_18_01", "NG", nullptr, false, 0, 0},
    {TAX, Category::RULE, "SYS_01RUL_19_00", "SYS_01RUL_19_01", "TAX", nullptr, true, 0, 0},
};

// DA_GameLevel_01 to _05 .FamSkillItems: id, Weight, ChangeCost, and WeightScaling FamAlcoholHalfDouble.
struct Entry {
    int m_iId;
    float m_flWeight;
    int m_iCost;
    bool m_bScaled = false;
};
constexpr Entry LEVEL1[] = {{DOUBLE, 2.0f, 100}, {CHASER, 0.5f, 50}, {HELLSPIRYTUS, 2.0f, 100}, {SEVEN, 1.0f, 50}, {CHAOS, 1.0f, 100}};
constexpr Entry LEVEL2[] = {{DOUBLE, 1.0f, 100}, {CHASER, 0.5f, 50}, {SUDDEN_DEATH, 1.5f, 100}, {TAX, 1.5f, 200},
                            {FOG, 1.5f, 200}, {SEVEN, 1.0f, 50}, {CHAOS, 1.0f, 100}};
constexpr Entry LEVEL3[] = {{TRIPLE, 1.0f, 100}, {SUDDEN_DEATH, 1.0f, 100}, {FOG, 1.0f, 200}, {ARMAGEDDON, 1.5f, 200}, {LIMIT, 1.5f, 200},
                            {TAX, 1.5f, 200}, {DECREE, 1.5f, 200}, {ASTAQUILA, 2.0f, 200}, {LAST_CALL, 1.0f, 300, true}, {SEVEN, 1.0f, 50},
                            {CHAOS, 1.0f, 100}};
constexpr Entry LEVEL4[] = {{TRIPLE, 1.0f, 100}, {SUDDEN_DEATH, 1.0f, 100}, {FOG, 1.0f, 200}, {ARMAGEDDON, 1.0f, 200}, {LIMIT, 1.0f, 200},
                            {TAX, 1.5f, 200}, {DECREE, 1.5f, 200}, {LAST_CALL, 1.0f, 300, true}, {HANGOVER, 1.5f, 200}, {BLIND, 1.5f, 200},
                            {ASTAQUILA, 2.0f, 200}, {BLESSING, 1.5f, 300}, {SEVEN, 1.0f, 50}, {CHAOS, 1.0f, 100}};
constexpr Entry LEVEL5[] = {{TRIPLE, 1.0f, 100}, {SUDDEN_DEATH, 1.0f, 100}, {FOG, 1.0f, 200}, {ARMAGEDDON, 1.0f, 200}, {LIMIT, 1.0f, 200},
                            {TAX, 1.5f, 200}, {DECREE, 1.5f, 200}, {LAST_CALL, 1.0f, 300, true}, {HANGOVER, 1.5f, 200}, {BLIND, 1.5f, 200},
                            {ASTAQUILA, 2.0f, 200}, {BLESSING, 1.5f, 300}, {SEVEN, 1.0f, 50}, {CHAOS, 1.0f, 100}};
// DA_GameLevel_02 to _04 .FamSkillCombos (weight 1 each; a pair of 0s is bRandomPair: any two of the level's rules). Level 5 has none.
struct Combo {
    int m_iRule, m_iPartner, m_iCost;
    bool m_bScaled = false;
};
constexpr Combo COMBOS2[] = {{SUDDEN_DEATH, FOG, 210}, {DOUBLE, TAX, 210}, {SUDDEN_DEATH, CHAOS, 210}, {SUDDEN_DEATH, DOUBLE, 140},
                             {CHASER, TAX, 175}, {NONE, NONE, 0}};
constexpr Combo COMBOS3[] = {{TRIPLE, LIMIT, 210}, {TAX, ARMAGEDDON, 280}, {LAST_CALL, TAX, 350, true}, {LAST_CALL, LIMIT, 350, true},
                             {LAST_CALL, FOG, 350, true}, {DECREE, ARMAGEDDON, 280}, {DECREE, ASTAQUILA, 280}, {DECREE, TRIPLE, 210},
                             {NONE, NONE, 0}};
constexpr Combo COMBOS4[] = {{BLESSING, ARMAGEDDON, 350}, {BLESSING, ASTAQUILA, 350}, {BLESSING, TRIPLE, 280}, {HANGOVER, TAX, 280},
                             {HANGOVER, FOG, 280}, {HANGOVER, TRIPLE, 210}, {TRIPLE, LIMIT, 210}, {TAX, ARMAGEDDON, 280},
                             {LAST_CALL, TAX, 350, true}, {LAST_CALL, LIMIT, 350, true}, {LAST_CALL, FOG, 350, true},
                             {DECREE, ARMAGEDDON, 280}, {DECREE, ASTAQUILA, 280}, {DECREE, TRIPLE, 210}, {NONE, NONE, 0}};
// DA_GameLevel_02 to _04 .FamSkillComboBaseChance.
constexpr float COMBO_CHANCE[6] = {0, 0, 0.4f, 0.7f, 1.0f, 0};
constexpr int RANDOM_PAIR_PERCENT = 70;  // RandomFamSkillPairCostPercent, the level class's default (no level sets it)
constexpr int HALF_PERCENT = 50;          // FamAlcoholHalfDouble: x2 once intoxication x 2 >= maximum, the same as percent >= 50
constexpr int PAIR_TRIES = 32;            // a random pair's draws before the combo gives way to a single

// The conflict keys of 0x144dcdc30, by the rules' ability classes (the GA_FamSkillEffect blueprints' native parents).
enum PairKey : uint8_t {
    DRINK_DRAW = 1 << 0,     // ModifyDrinkDraw: Chaser, Hellspirytus, Seven, Astaquila (HalveFamAlcoholAstequila), Sudden Death, Armageddon
    TRICK_USE = 1 << 1,      // RestrictTrickUse: Brain Fog, Trick Tax
    COIN_TIMES = 1 << 2,     // MultiplyCostCoin
    GLASS_TIMES = 1 << 3,    // MultiplyGlassAlcohol
    TRICK_SEAL = 1 << 4,     // LockRandomTrickType, SealRandomTricks
    FACE_DOWN = 1 << 5,      // BlindShuffleTricks
    HAND_REWRITE = 1 << 6,   // ReplaceRandomTrick, ChangeAllTricksRandom
};
uint8_t PairKeys(int iId)
{
    switch (iId) {
    case DOUBLE:
    case TRIPLE: return COIN_TIMES | GLASS_TIMES;
    case CHASER:
    case HELLSPIRYTUS:
    case SEVEN:
    case ASTAQUILA:
    case SUDDEN_DEATH:
    case ARMAGEDDON: return DRINK_DRAW;
    case FOG:
    case TAX: return TRICK_USE;
    case LIMIT:
    case PROHIBITION: return TRICK_SEAL;
    case BLIND: return FACE_DOWN;
    case CHAOS:
    case HANGOVER: return HAND_REWRITE;
    default: return 0;  // Decree, Last Call, Blessing
    }
}
// Astaquila's RequiredUnlockedDrinks (DA_Drink_0120): no soul or script of the data unlocks it, so the gate would never open; it is
// taken as met [INFERRED].
constexpr bool ASTAQUILA_UNLOCKED = true;

// The rates of the bottle rules (percent), from GA_FamSkillEffect_Chaser / _HellSpiritus's AdditionalTransformRules.
constexpr int CHASER_WATER_RATE = 30;
constexpr int SPIRYTUS_STRONG_RATE = 20, SPIRYTUS_HELLMOUTH_RATE = 100;
constexpr int FOG_EXTRA = 20, TAX_COINS = 100;

enum { HELLMOUTH = 0, HELLQUILA = 1, WATER = 2, HELLSPIRYTUS_DRINK = 3, ASTAQUILA_DRINK = 11 };

uint32_t Roll(uint32_t &u32Random)
{
    uint32_t x = u32Random ? u32Random : 1;  // the match's xorshift32
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    u32Random = x;
    return x;
}

const Entry *Pool(int iLevel, int &iCount)
{
    switch (std::clamp(iLevel, 1, 5)) {
    case 1: iCount = static_cast<int>(sizeof(LEVEL1) / sizeof(LEVEL1[0])); return LEVEL1;
    case 2: iCount = static_cast<int>(sizeof(LEVEL2) / sizeof(LEVEL2[0])); return LEVEL2;
    case 3: iCount = static_cast<int>(sizeof(LEVEL3) / sizeof(LEVEL3[0])); return LEVEL3;
    case 4: iCount = static_cast<int>(sizeof(LEVEL4) / sizeof(LEVEL4[0])); return LEVEL4;
    default: iCount = static_cast<int>(sizeof(LEVEL5) / sizeof(LEVEL5[0])); return LEVEL5;
    }
}

const Combo *Combos(int iLevel, int &iCount)
{
    switch (std::clamp(iLevel, 1, 5)) {
    case 2: iCount = static_cast<int>(sizeof(COMBOS2) / sizeof(COMBOS2[0])); return COMBOS2;
    case 3: iCount = static_cast<int>(sizeof(COMBOS3) / sizeof(COMBOS3[0])); return COMBOS3;
    case 4: iCount = static_cast<int>(sizeof(COMBOS4) / sizeof(COMBOS4[0])); return COMBOS4;
    default: iCount = 0; return nullptr;  // level 1 and level 5 list none
    }
}

bool Available(int iId, int iSpecials, int iFamPercent)
{
    const Item *pItem = Find(iId);
    return pItem != nullptr && pItem->m_bEnabled && iSpecials >= pItem->m_iSpecialsNeeded && iFamPercent >= pItem->m_iFamPercent &&
           (iId != ASTAQUILA || ASTAQUILA_UNLOCKED);
}

float Scaled(float flWeight, bool bScaled, int iFamPercent) { return bScaled && iFamPercent >= HALF_PERCENT ? flWeight * 2 : flWeight; }

} // namespace

const Item *Find(int iId)
{
    for (const Item &item : ITEMS)
        if (item.m_iId == iId)
            return &item;
    return nullptr;
}

bool operator==(const Suggestion &a, const Suggestion &b) { return a.m_iRule == b.m_iRule && a.m_iPartner == b.m_iPartner; }

float FamLevel::Ratio() const { return m_iMax > 0 ? std::clamp(static_cast<float>(m_iIntoxication) / static_cast<float>(m_iMax), 0.0f, 1.0f) : 0.0f; }

bool CanPair(int iRule, int iPartner) { return iRule != iPartner && (PairKeys(iRule) & PairKeys(iPartner)) == 0; }

float Weight(int iLevel, int iId, int iSpecials, int iFamPercent)
{
    int iCount;
    const Entry *pPool = Pool(iLevel, iCount);
    for (int i = 0; i < iCount; i++)
        if (pPool[i].m_iId == iId)
            return Available(iId, iSpecials, iFamPercent) ? Scaled(pPool[i].m_flWeight, pPool[i].m_bScaled, iFamPercent) : 0.0f;
    return 0.0f;
}

int ChangeCost(int iLevel, int iId)
{
    int iCount;
    const Entry *pPool = Pool(iLevel, iCount);
    for (int i = 0; i < iCount; i++)
        if (pPool[i].m_iId == iId)
            return pPool[i].m_iCost;
    return 0;
}

int PairCost(int iLevel, int iRule, int iPartner)
{
    int iCount;
    const Combo *pCombos = Combos(iLevel, iCount);
    for (int i = 0; i < iCount; i++)
        if ((pCombos[i].m_iRule == iRule && pCombos[i].m_iPartner == iPartner) || (pCombos[i].m_iRule == iPartner && pCombos[i].m_iPartner == iRule))
            return pCombos[i].m_iCost;
    return (ChangeCost(iLevel, iRule) + ChangeCost(iLevel, iPartner)) * RANDOM_PAIR_PERCENT / 100;
}

Suggestion Pick(int iLevel, bool bStrong, int iSpecials, const FamLevel &fam, const State &inForce, const Suggestion &Not, uint32_t &u32Random)
{
    struct Option {
        Suggestion m_Suggestion;
        float m_flWeight;
        bool m_bRandomPair = false;
    };
    const int iFamPercent = fam.Percent();
    int iCount;
    const Entry *pPool = Pool(iLevel, iCount);
    std::vector<Option> singles, combos;
    auto available = [&](int iId) { return Available(iId, iSpecials, bStrong && iId == ASTAQUILA ? 100 : iFamPercent); };
    for (int i = 0; i < iCount; i++)
        if (available(pPool[i].m_iId))
            singles.push_back({{pPool[i].m_iId, NONE, pPool[i].m_iCost}, Scaled(pPool[i].m_flWeight, pPool[i].m_bScaled, iFamPercent)});
    // Leave out what is already in force and what was just refused, unless nothing else is left.
    auto same = [&](const Suggestion &s) { return s == Not || (inForce.Any() && s.m_iRule == inForce.m_iRule && s.m_iPartner == inForce.m_iPartner); };
    auto trim = [&](std::vector<Option> &options) {
        std::vector<Option> kept;
        for (const Option &option : options)
            if (option.m_bRandomPair || !same(option.m_Suggestion))
                kept.push_back(option);
        if (!kept.empty())
            options = kept;
    };
    trim(singles);
    int iListed;
    const Combo *pList = Combos(iLevel, iListed);
    for (int i = 0; i < iListed; i++) {
        const Combo &combo = pList[i];
        if (combo.m_iRule == NONE) {
            if (singles.size() >= 2)  // bRandomPair: its two rules are drawn when it is picked
                combos.push_back({{}, 1.0f, true});
        } else if (available(combo.m_iRule) && available(combo.m_iPartner)) {
            float flWeight = bStrong && (combo.m_iRule == ASTAQUILA || combo.m_iPartner == ASTAQUILA) ? 2.0f : 1.0f;
            combos.push_back({{combo.m_iRule, combo.m_iPartner, combo.m_iCost}, Scaled(flWeight, combo.m_bScaled, iFamPercent)});
        }
    }
    trim(combos);
    auto weighted = [&](const std::vector<Option> &options) -> const Option & {
        float flTotal = 0;
        for (const Option &option : options)
            flTotal += option.m_flWeight;
        float flRoll = static_cast<float>(Roll(u32Random) % 100000u) / 100000.0f * flTotal;
        for (const Option &option : options) {
            if (flRoll < option.m_flWeight)
                return option;
            flRoll -= option.m_flWeight;
        }
        return options.back();
    };
    float flChance = COMBO_CHANCE[std::clamp(iLevel, 1, 5)] * fam.Ratio();
    if (!combos.empty() && (singles.empty() || static_cast<float>(Roll(u32Random) % 10000u) / 10000.0f < flChance)) {
        const Option &combo = weighted(combos);
        if (!combo.m_bRandomPair)
            return combo.m_Suggestion;
        for (int iTry = 0; iTry < PAIR_TRIES; iTry++) {
            const Suggestion &a = weighted(singles).m_Suggestion, &b = weighted(singles).m_Suggestion;
            if (CanPair(a.m_iRule, b.m_iRule))
                return {a.m_iRule, b.m_iRule, (a.m_iCost + b.m_iCost) * RANDOM_PAIR_PERCENT / 100};
        }
    }
    if (singles.empty())
        return {};
    return weighted(singles).m_Suggestion;
}

namespace {
bool g_bSuggestSeen = false;
}

bool MarkSuggestSeen()
{
    bool bFirst = !g_bSuggestSeen;
    g_bSuggestSeen = true;
    return bFirst;
}
bool SuggestSeen() { return g_bSuggestSeen; }
void SetSuggestSeen(bool bSeen) { g_bSuggestSeen = bSeen; }

bool GaugeFull(int iGauge) { return iGauge >= GAUGE_MAX; }

int ResetGauge(State &state, int iGauge)
{
    if (!GaugeFull(iGauge) || state.m_iCarry <= 0) {
        state.m_iCarry = 0;
        return 0;
    }
    int iRefill = std::min(state.m_iCarry, GAUGE_MAX);
    state.m_iCarry -= iRefill;
    return iRefill;
}

int FillGauge(State &state, int iGauge, int iGlasses)
{
    int iAdd = std::max(iGlasses, 0) * GaugeMultiplier(state);
    if (iAdd <= 0)
        return iGauge;
    int iTotal = iGauge + state.m_iCarry + iAdd;
    state.m_iCarry = std::max(0, iTotal - GAUGE_MAX);
    return std::min(iTotal, GAUGE_MAX);
}

// Double and Triple (MultiplyGlassAlcohol, MultiplyCostCoin and the gauge: EventMagnitude 2 and 3).
static int Times(const State &state) { return state.Has(TRIPLE) ? 3 : state.Has(DOUBLE) ? 2 : 1; }
int GaugeMultiplier(const State &state) { return Times(state); }
int CoinMultiplier(const State &state) { return Times(state); }

int GlassAbv(const State &state, int iAbv, bool bIgnores) { return bIgnores ? iAbv : iAbv * Times(state); }

bool OnlyStrong(const State &state) { return state.Has(SUDDEN_DEATH); }
bool FemmeDrinkReduces(const State &state) { return state.Has(DECREE); }
bool LastCall(const State &state) { return state.Has(LAST_CALL); }
bool Blessing(const State &state) { return state.Has(BLESSING); }
bool LimitsTricks(const State &state) { return state.Has(LIMIT); }
bool Hangs(const State &state) { return state.Has(HANGOVER); }
bool HalvesFemme(const State &state) { return state.Has(ASTAQUILA); }

int TransformBottle(const State &state, int iDrink, bool bStrong, uint32_t &u32Random)
{
    auto chance = [&](int iPercent) { return static_cast<int>(Roll(u32Random) % 100u) < iPercent; };
    if (state.Has(ARMAGEDDON))  // GA_FamSkillEffect_Armageddon: every strong bottle Hellspirytus, every weak one Water, 100 percent
        return bStrong ? HELLSPIRYTUS_DRINK : WATER;
    if (state.Has(ASTAQUILA) && iDrink == HELLQUILA)  // GA_FamSkillEffect_Astakila: Hellquila -> Astaquila, 100 percent
        iDrink = ASTAQUILA_DRINK;
    if (state.Has(HELLSPIRYTUS)) {
        // Strong drinks 20% to Hellspirytus; the Hellmouth always [the data's second rule, taken as written].
        if (iDrink == HELLMOUTH && chance(SPIRYTUS_HELLMOUTH_RATE))
            iDrink = HELLSPIRYTUS_DRINK;
        else if (bStrong && iDrink != HELLSPIRYTUS_DRINK && chance(SPIRYTUS_STRONG_RATE))
            iDrink = HELLSPIRYTUS_DRINK;
    }
    if (state.Has(CHASER) && iDrink != WATER && chance(CHASER_WATER_RATE))
        iDrink = WATER;
    return iDrink;
}

int TrickRequiredExtra(const State &state) { return state.Has(FOG) ? FOG_EXTRA : 0; }
int TrickCoinCost(const State &state) { return state.Has(TAX) ? TAX_COINS : 0; }
bool ChangesAllTricks(const State &state) { return state.Has(CHAOS); }

} // namespace rules
