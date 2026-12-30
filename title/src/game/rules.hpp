// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// Femme's rules (Femme's Deception, docs/battle/rules.md section 9): the gauge, the rules each story level suggests with their
// weights and costs (DA_GameLevel_01 to _05, DA_FamSkillItem_*) and what a rule in force changes in the match's numbers.
// No drawing and no match.hpp: drinks are the numbers of match::Drink (HELLMOUTH 0, HELLQUILA 1, WATER 2, HELLSPIRYTUS 3, ASTAQUILA 11).
// What the PC's native code does and was not read is marked INFERRED.

#pragma once

#include <cstdint>

namespace rules {

constexpr int GAUGE_MAX = 3;  // FamRuleGaugeMax: "Femme changes the rules every 3 glasses she drinks"

// DA_FamSkillItem_<id>'s SkillItemID. 10 has no text and is disabled (nothing to build); 16 (Blind Shuffle) is disabled in the
// data and 18 (Prohibition) is in no level's pool, so those two are only listed (Item::enabled false).
enum Id : int {
    NONE = 0,
    DOUBLE = 1,
    TRIPLE = 2,
    CHASER = 3,         // Water Chaser
    HELLSPIRYTUS = 4,
    SEVEN = 5,          // Inferno Seven (bIsEnabled false)
    ASTAQUILA = 6,      // Femme's intoxication halved, Hellquila bottles become Astaquila
    CHAOS = 7,          // Chaos Trick
    SUDDEN_DEATH = 8,
    FOG = 9,            // Brain Fog
    ARMAGEDDON = 11,    // the bottles are Water and Hellspirytus only
    LIMIT = 12,         // one random type of card usable a turn
    DECREE = 13,        // Demon's Decree: what she drinks lowers her
    LAST_CALL = 14,     // she is beaten only by an Overkill
    HANGOVER = 15,      // a card in hand becomes a Bad Buzz
    BLIND = 16,         // Blind Shuffle (bIsEnabled false)
    BLESSING = 17,      // Femme's Blessing: the player's maximum falls unless his drink is stronger
    PROHIBITION = 18,   // in no pool
    TAX = 19,           // Trick Tax
};
enum class Category : uint8_t { BOTTLE, RULE, CARD, NONE };  // CutInCategory: which cut-in plays

struct Item {
    int m_iId;
    Category m_Category;
    const char *m_pszName;         // DA_LocalizeTextData_FamRule: SYS_01RUL_NN_00
    const char *m_pszDescription;  // ... _01
    const char *m_pszVoice;        // CS_Battle_FamRule_Suggest's lines: BATTLE_F-TRICK_<voice>_000 and _010
    const char *m_pszIcon;         // RuleIcon_NN on the board's card (nullptr: the game's placeholder bowl)
    bool m_bEnabled;               // bIsEnabled
    int m_iSpecialsNeeded;         // RequiredUnlockedSpecialDrinkCount
    int m_iFamPercent;             // RequiredFamAlcoholPercent: her intoxication at least this percent of her maximum (Astaquila: 50)
};
const Item *Find(int iId);

// What the player has unlocked that the rules' requirements read (0x144dce0f0).
struct Unlocks {
    int m_iSpecials = 0;             // RequiredUnlockedSpecialDrinkCount: special drinks unlocked that the deck can deal
    bool m_bAstaquilaDrink = false;  // Astaquila's RequiredUnlockedDrinks, DA_Drink_0120: the Goddess Fragment's UnlockDrinksOnFirstGrant
};

// Femme's intoxication as the suggestion is made.
struct FamLevel {
    int m_iIntoxication = 0;
    int m_iMax = 0;
    int Percent() const { return m_iMax > 0 ? m_iIntoxication * 100 / m_iMax : 0; }
    float Ratio() const;  // intoxication / maximum, held to 0..1 (0 without a maximum)
};

// One rule or a pair of them (level 2's FamSkillCombos), with what changing it costs.
struct Suggestion {
    int m_iRule = NONE;
    int m_iPartner = NONE;
    int m_iCost = 0;
};
bool operator==(const Suggestion &a, const Suggestion &b);

// What is in force and the gauge. A rule lasts one turn: GA_MainGameState_DrawCard has bEndsFamSkillOnBegin, so it ends as the
// turn's card draw begins, just before SuggestChangeRules can offer the next one.
struct State {
    int m_iRule = NONE;
    int m_iPartner = NONE;
    int m_iCarry = 0;  // glasses over the gauge's maximum, added into the next fill (OnBartenderDrinkedForFamRuleGauge's +0x634)
    bool Has(int iId) const { return m_iRule == iId || m_iPartner == iId; }
    bool Any() const { return m_iRule != NONE; }
};

// ---- Choosing -------------------------------------------------------------------------------------------------------

// SelectRandomFamSkillItem (0x144df6270) for the story level (1 to 5): a weighted pick from the level's items that are enabled
// and whose unlocked specials and RequiredFamAlcoholPercent are met. First, with the chance FamSkillComboBaseChance (0.4, 0.7,
// 1.0) x her intoxication / her maximum, a weighted combo (0x144df35a0); a random pair's two rules are drawn by weight from the
// singles until they differ and share no conflict key (0x144ded3f0, 32 tries), else the singles are used. A weight scaled
// FamAlcoholHalfDouble counts double once her intoxication x 2 reaches her maximum (0x144ded240).
// The rule in force (and `Not`, the one just refused) are left out while another is left.
// `bStrong` (match::Strong): HardModifiers lets Astaquila come whatever her intoxication, and doubles the weight of the combos
// with it.
Suggestion Pick(int iLevel, bool bStrong, const Unlocks &unlocks, const FamLevel &fam, const State &inForce, const Suggestion &Not, uint32_t &u32Random);
// The rules a level can suggest, for the host check: weight of each, 0 for one not available (the Astaquila drink taken as
// unlocked).
float Weight(int iLevel, int iId, int iUnlockedSpecials, int iFamPercent = 0);
// A pair's change cost: the listed one, else the random pair's: the sum of its rules' x RandomFamSkillPairCostPercent (70, the
// level class's default, 0x144de69bc) / 100.
int PairCost(int iLevel, int iRule, int iPartner);
// Whether two rules may make a random pair: different, and no conflict key in common (0x144dcdc30: the keys of each rule's
// ability classes).
bool CanPair(int iRule, int iPartner);
// A rule's own change cost at a level (the pool's ChangeCost, 0 if it is not in the pool).
int ChangeCost(int iLevel, int iId);

// MarkFamRuleSuggestSeen: true the first time she ever suggests (her extra line, BATTLE_F-TRICK_FIRST_000). The PC keeps it in
// PlayerProgress; here it is in the save (save.cpp: FamSuggested, a New Game clears it).
bool MarkSuggestSeen();
bool SuggestSeen();
void SetSuggestSeen(bool bSeen);

// ---- The gauge --------------------------------------------------------------------------------------------------------

// OnBartenderDrinkedForFamRuleGauge: gauge + carry + glasses x GaugeMultiplier, the gauge capped at GAUGE_MAX and the rest
// kept as carry. Returns the new gauge.
int FillGauge(State &state, int iGauge, int iGlasses);
// ResetFamRuleGauge (0x144df5cd0): a full gauge with carry refills from it at once, up to GAUGE_MAX, and the rest stays carry;
// otherwise gauge and carry both go to 0. Returns the new gauge.
int ResetGauge(State &state, int iGauge);
bool GaugeFull(int iGauge);

// ---- What a rule in force changes -------------------------------------------------------------------------------------

int GaugeMultiplier(const State &state);  // Double 2, Triple 3 (a Triple fills the gauge with one glass: "will trigger next turn")
int CoinMultiplier(const State &state);   // Double / Triple (MultiplyCostCoin): coins earned and spent x2 / x3
// A glass's ABV: Double and Triple multiply every drink's, except Water's (bIgnorePerGlassAlcoholEffects). `bIgnores` is that flag.
int GlassAbv(const State &state, int iAbv, bool bIgnores);
// What a bottle drawn as `iDrink` becomes under the rules in force (BottleTransform, Rate in percent): rolls from `u32Random`.
int TransformBottle(const State &state, int iDrink, bool bStrong, uint32_t &u32Random);
// The bottle options Sudden Death leaves: drinks of ABV 5 and up. Returns true if the rule limits the draw to the strong.
bool OnlyStrong(const State &state);
// Demon's Decree: what she drinks is taken off her instead of added (her glass's value x -1).
bool FemmeDrinkReduces(const State &state);
// Last Call (OverkillOnlyFinish): she busts only at this much over her maximum (OverkillAlcoholMargin); short of that, reaching her
// maximum sets her back to maximum - LAST_CALL_BACK. Returns false without the rule.
bool LastCall(const State &state);
constexpr int OVERKILL_MARGIN = 10, LAST_CALL_BACK = 6;
// Femme's Blessing (BCS_FamSkillAbility_PlayerMaxDownUnlessStronger, 0x144dd55f0): once a cheer, when both drinks are in and his
// gain is not more than hers, the match's penalty grows by this and his maximum is the level's less the penalty, at least 0
// (0x144deb260). The penalty outlasts the rule: only a new match or round clears it.
constexpr int BLESSING_DROP = 10;
bool Blessing(const State &state);
// Limit (LockRandomTrickType): a turn's cards are all of one random type. Hangover: one card of the hand becomes a Bad Buzz.
// Astaquila: her intoxication is halved when it is accepted.
bool LimitsTricks(const State &state);
bool Hangs(const State &state);
bool HalvesFemme(const State &state);
// Brain Fog: the intoxication every trick card asks for rises by this.
int TrickRequiredExtra(const State &state);
// Trick Tax: the coins each use of a card costs.
int TrickCoinCost(const State &state);
// Chaos Trick: turns every card of the hand into a random one at once when accepted.
bool ChangesAllTricks(const State &state);

} // namespace rules
