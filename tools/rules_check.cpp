// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// Host-side check of Femme's rule arithmetic (title/src/game/rules.cpp and the match.cpp hooks), no console needed:
//   g++ -std=c++17 -O1 -Wall -Wextra -I title/src tools/rules_check.cpp title/src/game/rules.cpp title/src/game/match.cpp title/src/game/souls.cpp -o rules_check && ./rules_check
#include <cstdio>
#include <cstdlib>
#include <map>

#include "game/match.hpp"
#include "game/rules.hpp"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); failures++; } } while (0)

int main()
{
    using namespace rules;
    // The gauge: Femme drinks one glass a turn, three fill it; Double fills two at a time and keeps the rest as carry.
    {
        State s;
        int g = 0;
        g = FillGauge(s, g, 1); CHECK(g == 1);
        g = FillGauge(s, g, 1); CHECK(g == 2);
        g = FillGauge(s, g, 1); CHECK(g == 3 && GaugeFull(g) && s.m_iCarry == 0);
        State d;
        d.m_iRule = DOUBLE;
        g = 0;
        g = FillGauge(d, g, 1); CHECK(g == 2 && d.m_iCarry == 0);
        g = FillGauge(d, g, 1); CHECK(g == 3 && d.m_iCarry == 1);  // 2 + 2 = 4: one over
        g = 0;                                                     // ResetFamRuleGauge: the carry is added to the next fill
        g = FillGauge(d, g, 1); CHECK(g == 3 && d.m_iCarry == 0);  // 0 + 1 carried + 2 = 3
    }
    // The pools: level 1 offers 1, 3 and 4 (5 is disabled, 7 needs 2 specials); level 2 offers 1, 3, 8, 19, 9.
    {
        CHECK(Weight(1, DOUBLE, 0) == 2.0f && Weight(1, CHASER, 0) == 0.5f && Weight(1, HELLSPIRYTUS, 0) == 2.0f);
        CHECK(Weight(1, SEVEN, 5) == 0.0f && Weight(1, CHAOS, 1) == 0.0f && Weight(1, CHAOS, 2) == 1.0f);
        CHECK(Weight(1, SUDDEN_DEATH, 0) == 0.0f && Weight(2, SUDDEN_DEATH, 0) == 1.5f);
        CHECK(ChangeCost(1, DOUBLE) == 100 && ChangeCost(1, CHASER) == 50 && ChangeCost(2, TAX) == 200);
        std::map<int, int> seen;
        uint32_t u32Random = 12345;
        for (int i = 0; i < 20000; i++) {
            Suggestion s = Pick(1, false, Unlocks{0, true}, FamLevel{0, 100}, State{}, Suggestion{}, u32Random);
            CHECK(s.m_iPartner == NONE && s.m_iCost == ChangeCost(1, s.m_iRule));
            seen[s.m_iRule]++;
        }
        CHECK(seen.size() == 3);
        // Weights 2 : 0.5 : 2 -> 44.4% / 11.1% / 44.4%.
        CHECK(std::abs(seen[DOUBLE] - 8889) < 400 && std::abs(seen[CHASER] - 2222) < 300 && std::abs(seen[HELLSPIRYTUS] - 8889) < 400);
        // The rule in force is not suggested again, nor the one just refused.
        State force;
        force.m_iRule = DOUBLE;
        Suggestion refused{HELLSPIRYTUS, NONE, 100};
        for (int i = 0; i < 2000; i++)
            CHECK(Pick(1, false, Unlocks{0, true}, FamLevel{0, 100}, force, refused, u32Random).m_iRule == CHASER);
        // Level 2 at her maximum: combos about 40% of the time (the first five listed, the random pair), always two rules with
        // no conflict key in common. At half her maximum, half as often; sober, never.
        int iPairs = 0, iTotal = 20000;
        for (int i = 0; i < iTotal; i++) {
            Suggestion s = Pick(2, false, Unlocks{0, true}, FamLevel{40, 40}, State{}, Suggestion{}, u32Random);
            CHECK(s.m_iRule != NONE);
            if (s.m_iPartner != NONE) {
                iPairs++;
                CHECK(CanPair(s.m_iRule, s.m_iPartner));  // (level 2's listed pairs share no key either)
            }
        }
        CHECK(std::abs(iPairs - 8000) < 500);
        iPairs = 0;
        for (int i = 0; i < iTotal; i++)
            iPairs += Pick(2, false, Unlocks{0, true}, FamLevel{20, 40}, State{}, Suggestion{}, u32Random).m_iPartner != NONE;
        CHECK(std::abs(iPairs - 4000) < 400);
        iPairs = 0;
        for (int i = 0; i < 4000; i++)
            iPairs += Pick(4, false, Unlocks{0, true}, FamLevel{0, 40}, State{}, Suggestion{}, u32Random).m_iPartner != NONE;
        CHECK(iPairs == 0);
        CHECK(!CanPair(DOUBLE, TRIPLE) && !CanPair(CHASER, SUDDEN_DEATH) && !CanPair(ASTAQUILA, ARMAGEDDON) && !CanPair(FOG, TAX) &&
              !CanPair(CHAOS, HANGOVER) && !CanPair(LIMIT, LIMIT) && CanPair(TRIPLE, LIMIT) && CanPair(LAST_CALL, BLESSING) && CanPair(DECREE, ASTAQUILA));
    }
    {
        State none, dbl, chaser, hs, sudden, fog, tax;
        dbl.m_iRule = DOUBLE; chaser.m_iRule = CHASER; hs.m_iRule = HELLSPIRYTUS; sudden.m_iRule = SUDDEN_DEATH; fog.m_iRule = FOG; tax.m_iRule = TAX;
        CHECK(GlassAbv(none, 5, false) == 5 && GlassAbv(dbl, 5, false) == 10 && GlassAbv(dbl, -3, true) == -3);
        CHECK(CoinMultiplier(dbl) == 2 && CoinMultiplier(none) == 1 && GaugeMultiplier(dbl) == 2);
        CHECK(TrickRequiredExtra(fog) == 20 && TrickRequiredExtra(none) == 0 && TrickCoinCost(tax) == 100 && OnlyStrong(sudden));
        uint32_t u32Random = 99;
        int iWater = 0, iSpirytus = 0, iHellmouthKept = 0;
        const int N = 50000;
        for (int i = 0; i < N; i++) {
            iWater += TransformBottle(chaser, 0, false, u32Random) == 2;      // 30% of any bottle
            iHellmouthKept += TransformBottle(hs, 0, false, u32Random) == 0;  // a Hellmouth always changes
            iSpirytus += TransformBottle(hs, 1, true, u32Random) == 3;        // a Hellquila 20%
        }
        CHECK(std::abs(iWater - N * 30 / 100) < 600 && iHellmouthKept == 0 && std::abs(iSpirytus - N * 20 / 100) < 600);
    }
    // In the match: the hooks.
    {
        match::Match m;
        match::SetLevel(1);
        match::Start(m, 0, 7);
        m.m_Rule.m_iRule = HELLSPIRYTUS;
        for (int i = 0; i < 200; i++) {
            match::DealBottles(m);
            for (match::Drink d : m.m_Bottles)
                CHECK(d == match::Drink::HELLQUILA || d == match::Drink::HELLSPIRYTUS);
        }
        m.m_Rule.m_iRule = SUDDEN_DEATH;  // no special unlocked: Hellquila and Hellspirytus, evenly
        int iSpirytus = 0;
        for (int i = 0; i < 2000; i++) {
            match::DealBottles(m);
            for (match::Drink d : m.m_Bottles) {
                CHECK(d == match::Drink::HELLQUILA || d == match::Drink::HELLSPIRYTUS);
                iSpirytus += d == match::Drink::HELLSPIRYTUS;
            }
        }
        CHECK(std::abs(iSpirytus - 3000) < 200);
        // DrinkDeckPatterns: one or two strong bottles 45% each, none or three 5% each; no special unlocked.
        m.m_Rule = {};
        int aStrong[match::BOTTLES + 1] = {};
        for (int i = 0; i < 4000; i++) {
            match::DealBottles(m);
            int iStrong = 0;
            for (match::Drink d : m.m_Bottles) {
                CHECK(d == match::Drink::HELLQUILA || d == match::Drink::HELLMOUTH);
                iStrong += d == match::Drink::HELLQUILA;
            }
            aStrong[iStrong]++;
        }
        CHECK(std::abs(aStrong[1] - 1800) < 150 && std::abs(aStrong[2] - 1800) < 150);
        CHECK(std::abs(aStrong[0] - 200) < 70 && std::abs(aStrong[3] - 200) < 70);
        m.m_Rule.m_iRule = DOUBLE;
        m.m_iCoins = 100;
        m.m_iChanges = 1;
        CHECK(match::ChangeCost(m) == 20);  // 10 doubled
        CHECK(match::Gained(m, 7) == 14);
        m.m_Glasses = {match::Drink::HELLQUILA, match::Drink::WATER, match::Drink::HELLMOUTH};
        m.m_iFemmeGlass = 0;
        m.m_iPlayerGlass = 1;
        m.m_Femme.m_iMax = 99;
        m.m_Player.m_iMax = 99;
        m.m_Player.m_iIntoxication = 10;
        match::DrinkGlasses(m);
        CHECK(m.m_Femme.m_iIntoxication == 10);  // Hellquila 5, doubled
        CHECK(m.m_Player.m_iIntoxication == 7);  // Water -3 is not doubled
        CHECK(m.m_iFemmeGlasses == 2);           // the gauge doubled too
        m.m_Rule.m_iRule = TAX;
        m.m_iCoins = 99;
        m.m_Player.m_iIntoxication = 50;
        CHECK(!match::CanUseTrick(m, match::Trick::CHECK));
        m.m_iCoins = 100;
        CHECK(match::CanUseTrick(m, match::Trick::CHECK));
        match::PayTrick(m);
        CHECK(m.m_iCoins == 0);
        m.m_Rule.m_iRule = FOG;
        CHECK(match::TrickRequired(m, match::Trick::CHECK) == 21);
        // Start again: the rule is gone and the gauge is empty (a draw's restart, a new round).
        match::Start(m, 1, 8);
        CHECK(!m.m_Rule.Any() && m.m_iFemmeGlasses == 0 && m.m_Rule.m_iCarry == 0);
    }
    // ---- The drink as the PC's native code works it (CalcDrinkDeckBonus, the drink function, the draw) ----
    {
        using match::Drink;
        using match::Trick;
        match::Match m;
        match::SetLevel(1);
        match::Start(m, 0, 11);
        // The bonus counts alike bottles by Alcohol: Hellquila and Satavodka are both 5.
        m.m_Bottles = {Drink::HELLQUILA, Drink::SATAVODKA, Drink::HELLMOUTH};
        match::Bonus bonus = match::DeckBonus(m);
        CHECK(bonus.m_iBase == 11 && bonus.m_iSpecial == 1 && bonus.m_iCoins == 24);  // (11 + 5) x 1.5
        // The deal shows the highest Alcohol first, then the lower DrinkID.
        for (int i = 0; i < 200; i++) {
            match::DealBottles(m);
            for (int j = 0; j + 1 < match::BOTTLES; j++) {
                int iA = match::BottleAbv(m, m.m_Bottles[j]), iB = match::BottleAbv(m, m.m_Bottles[j + 1]);
                CHECK(iA > iB || (iA == iB && m.m_Bottles[j] <= m.m_Bottles[j + 1]));
            }
        }
        // The buffs go on each glass, then Double-Fist's halving on the total.
        m.m_Glasses = {Drink::HELLQUILA, Drink::HELLQUILA, Drink::WATER};
        m.m_GlassMultiplier = {1, 1, 1};
        m.m_iPlayerGlass = 0;
        m.m_iPlayerGlass2 = 1;
        m.m_bHalve = true;
        match::AddBuff(m, Trick::BUZZ_2);
        CHECK(match::PlayerGain(m) == 7);  // (5 + 2) + (5 + 2), halved
        // Water takes only what raises it.
        m.m_iPlayerGlass = 2;
        m.m_iPlayerGlass2 = -1;
        m.m_bHalve = false;
        match::AddBuff(m, Trick::LIVER_3);
        CHECK(match::PlayerGain(m) == -1);  // -3 + 2, the Liver passed over
        // Any other glass is floored at 0.
        m.m_Glasses[2] = Drink::HELLMOUTH;
        CHECK(match::PlayerGain(m) == 0);  // 1 + 2 - 3
        // Pukey Kiss: the result goes to Femme, and the player's drunk total gains nothing.
        m.m_iBuffCount = 0;
        m.m_Glasses = {Drink::HELLMOUTH, Drink::HELLQUILA, Drink::HELLMOUTH};
        m.m_iFemmeGlass = 0;
        m.m_iPlayerGlass = 1;
        m.m_Femme.m_iMax = m.m_Player.m_iMax = 99;
        m.m_Femme.m_iIntoxication = m.m_Player.m_iIntoxication = 10;
        m.m_bKiss = true;
        int iDrunk = m.m_iDrunk;
        match::DrinkGlasses(m);
        CHECK(m.m_iKissGain == 5 && m.m_Player.m_iIntoxication == 10 && m.m_iDrunk == iDrunk);
        CHECK(m.m_Femme.m_iIntoxication == 16);  // her Hellmouth 1 and his Hellquila 5
        // The kiss's drink reaches her through Last Call: 15 + 5 is her maximum, so she is set back to maximum - 6.
        auto kiss = [&m](int iRule, int iPartner, int iFemme, Drink femmeGlass) {
            m.m_Rule = {};
            m.m_Rule.m_iRule = iRule;
            m.m_Rule.m_iPartner = iPartner;
            m.m_Glasses = {femmeGlass, Drink::HELLQUILA, Drink::HELLMOUTH};
            m.m_Femme.m_iMax = 20;
            m.m_Femme.m_iIntoxication = iFemme;
            m.m_Femme.m_bBusted = m.m_Player.m_bBusted = false;
            m.m_bKiss = true;
            return match::DrinkGlasses(m);
        };
        kiss(LAST_CALL, NONE, 14, Drink::HELLMOUTH);
        CHECK(m.m_Femme.m_iIntoxication == 14 && !m.m_Femme.m_bBusted);
        // Demon's Decree turns the kiss's drink round too: 10 - 1 - 5.
        kiss(DECREE, NONE, 10, Drink::HELLMOUTH);
        CHECK(m.m_Femme.m_iIntoxication == 4);
        // Under Last Call her own glass cannot bust her while the kiss is pending: Water under Decree takes her to 31, 11 over, and
        // the kiss's -5 brings her to 26, where Last Call sets her back to 14.
        CHECK(kiss(LAST_CALL, DECREE, 28, Drink::WATER) == match::Outcome::GOING_ON);
        CHECK(m.m_Femme.m_iIntoxication == 14 && !m.m_Femme.m_bBusted);
        // Her own glass taking her 11 over waits for the kiss, which judges her at 26 + 5 + 5: an Overkill.
        kiss(LAST_CALL, NONE, 26, Drink::HELLQUILA);
        CHECK(m.m_Femme.m_iIntoxication == 36 && m.m_Femme.m_bBusted);
        m.m_Rule = {};
        // Doping stacks: each use gives a Liver of its rank for each glass, after the glasses' own cards.
        match::Start(m, 0, 12);
        m.m_Glasses = {Drink::HELLMOUTH, Drink::HELLQUILA, Drink::HELLMOUTH};
        m.m_iPlayerGlass = 0;
        m.m_iPlayerGlass2 = 1;
        m.m_Player.m_iIntoxication = 50;
        m.m_iCoins = 999;
        match::UseDoping(m);
        CHECK(match::CanUseTrick(m, Trick::DOPING));
        match::UseDoping(m);
        Trick aCards[match::DRAW_MAX];
        Drink aFrom[match::DRAW_MAX];
        CHECK(match::DrawCards(m, aCards, aFrom) == 6);
        for (int i = 2; i < 6; i++)
            CHECK(aCards[i] >= Trick::LIVER_1 && aCards[i] <= Trick::LIVER_4);
    }
    // ---- Levels 3 to 5 and the rules they bring (DA_GameLevel_03 to _05, DA_FamSkillItem_0002 to 0019) ----
    {
        // The pools: weights and costs as the data has them. Astaquila needs her at half her maximum, Last Call's weight doubles there.
        CHECK(Weight(3, TRIPLE, 0) == 1.0f && Weight(3, ARMAGEDDON, 0) == 1.5f && Weight(3, LIMIT, 0) == 1.5f && Weight(3, DECREE, 0) == 1.5f);
        CHECK(Weight(3, ASTAQUILA, 0, 49) == 0.0f && Weight(3, ASTAQUILA, 0, 50) == 2.0f && Weight(3, HANGOVER, 0) == 0.0f);
        CHECK(Weight(3, LAST_CALL, 0, 10) == 1.0f && Weight(3, LAST_CALL, 0, 50) == 2.0f && Weight(4, LAST_CALL, 0, 99) == 2.0f);
        CHECK(Weight(4, HANGOVER, 0) == 1.5f && Weight(4, BLESSING, 0) == 1.5f && Weight(4, ARMAGEDDON, 0) == 1.0f && Weight(5, BLESSING, 0) == 1.5f);
        CHECK(Weight(4, BLIND, 0) == 0.0f && Weight(5, BLIND, 0) == 0.0f && Weight(5, PROHIBITION, 0) == 0.0f);  // disabled
        CHECK(Weight(4, SEVEN, 9) == 0.0f && Weight(5, CHAOS, 2) == 1.0f && Weight(3, CHAOS, 1) == 0.0f);
        CHECK(ChangeCost(3, LAST_CALL) == 300 && ChangeCost(4, BLESSING) == 300 && ChangeCost(5, ASTAQUILA) == 200 && ChangeCost(3, TRIPLE) == 100);
        // Every listed pair costs 0.7 x its two rules' costs, in every level.
        for (int iLevel = 2; iLevel <= 4; iLevel++) {
            uint32_t u32Random = 77u + static_cast<uint32_t>(iLevel);
            for (int i = 0; i < 4000; i++) {
                Suggestion s = Pick(iLevel, false, Unlocks{2, true}, FamLevel{60, 100}, State{}, Suggestion{}, u32Random);
                if (s.m_iPartner != NONE && !(iLevel == 2 && ((s.m_iRule == SUDDEN_DEATH && s.m_iPartner == CHAOS) || (s.m_iRule == CHAOS && s.m_iPartner == SUDDEN_DEATH))))  // level 2's Sudden Death + Chaos is listed at 210, not 140
                    CHECK(s.m_iCost == PairCost(iLevel, s.m_iRule, s.m_iPartner) && s.m_iCost == (ChangeCost(iLevel, s.m_iRule) + ChangeCost(iLevel, s.m_iPartner)) * 7 / 10);
            }
        }
        CHECK(PairCost(3, TRIPLE, LIMIT) == 210 && PairCost(3, LAST_CALL, TAX) == 350 && PairCost(4, BLESSING, ARMAGEDDON) == 350 && PairCost(2, SUDDEN_DEATH, DOUBLE) == 140);
        // What each level suggests: only its own enabled rules; at 60 percent the combo chance 0.7 x 0.6 / 1.0 x 0.6 / none.
        for (int iLevel = 3; iLevel <= 5; iLevel++) {
            std::map<int, int> seen;
            uint32_t u32Random = 4242u + static_cast<uint32_t>(iLevel);
            int iPairs = 0, iTotal = 20000;
            for (int i = 0; i < iTotal; i++) {
                Suggestion s = Pick(iLevel, false, Unlocks{0, true}, FamLevel{60, 100}, State{}, Suggestion{}, u32Random);
                CHECK(s.m_iRule != NONE);
                CHECK(s.m_iRule != SEVEN && s.m_iRule != CHAOS && s.m_iRule != BLIND && s.m_iRule != PROHIBITION && s.m_iPartner != BLIND && s.m_iPartner != CHAOS);
                CHECK(Weight(iLevel, s.m_iRule, 0, 60) > 0 && (s.m_iPartner == NONE || Weight(iLevel, s.m_iPartner, 0, 60) > 0) && s.m_iRule != s.m_iPartner);
                iPairs += s.m_iPartner != NONE;
                seen[s.m_iRule]++;
            }
            if (iLevel == 3)
                CHECK(std::abs(iPairs - iTotal * 42 / 100) < 600);
            if (iLevel == 4)
                CHECK(std::abs(iPairs - iTotal * 60 / 100) < 600);
            if (iLevel == 5)
                CHECK(iPairs == 0);
        }
        // Level 5 singles: Triple 1.0, Armageddon 1.0, Limit 1.0, Astaquila 2.0 at 60 percent (sum of the enabled ones).
        {
            std::map<int, int> seen;
            uint32_t u32Random = 99;
            const int N = 40000;
            for (int i = 0; i < N; i++)
                seen[Pick(5, false, Unlocks{0, true}, FamLevel{60, 100}, State{}, Suggestion{}, u32Random).m_iRule]++;
            float flSum = 1 + 1 + 1 + 1 + 1.5f + 1.5f + 2 * 1.0f + 1.5f + 2.0f + 1.5f;  // 2 8 9 11 12 | 19 13 | 14 (doubled) | 15 | 6 | 17
            flSum = 1 + 1 + 1 + 1 + 1 + 1.5f + 1.5f + 2.0f + 1.5f + 2.0f + 1.5f;
            CHECK(std::abs(seen[ASTAQUILA] - static_cast<int>(N * 2.0f / flSum)) < 700);
            CHECK(std::abs(seen[LAST_CALL] - static_cast<int>(N * 2.0f / flSum)) < 700);
            CHECK(std::abs(seen[TRIPLE] - static_cast<int>(N * 1.0f / flSum)) < 700);
            // Below half her maximum there is no Astaquila.
            int iAstaquila = 0;
            for (int i = 0; i < 4000; i++)
                iAstaquila += Pick(5, false, Unlocks{0, true}, FamLevel{30, 100}, State{}, Suggestion{}, u32Random).m_iRule == ASTAQUILA;
            CHECK(iAstaquila == 0);
            // Without the Goddess Fragment's drink there is no Astaquila, [Strong] or not.
            for (int i = 0; i < 4000; i++) {
                iAstaquila += Pick(5, false, Unlocks{0, false}, FamLevel{60, 100}, State{}, Suggestion{}, u32Random).m_iRule == ASTAQUILA;
                Suggestion s = Pick(4, true, Unlocks{0, false}, FamLevel{90, 100}, State{}, Suggestion{}, u32Random);
                iAstaquila += s.m_iRule == ASTAQUILA || s.m_iPartner == ASTAQUILA;
            }
            CHECK(iAstaquila == 0);
        }
    }
    {
        // Triple: x3 on the glasses (not Water), the coins and the gauge (one glass fills it).
        State triple;
        triple.m_iRule = TRIPLE;
        CHECK(GlassAbv(triple, 5, false) == 15 && GlassAbv(triple, -3, true) == -3 && CoinMultiplier(triple) == 3);
        int g = FillGauge(triple, 0, 1);
        CHECK(g == 3 && GaugeFull(g) && triple.m_iCarry == 0);
        State both;
        both.m_iRule = TRIPLE;
        both.m_iPartner = LIMIT;
        CHECK(GaugeMultiplier(both) == 3 && both.Has(LIMIT));
    }
    {
        match::Match m;
        match::SetLevel(3);
        match::Start(m, 0, 11);
        // Armageddon: every bottle Water or Hellspirytus.
        m.m_Rule.m_iRule = ARMAGEDDON;
        int iWater = 0, iSpirytus = 0;
        for (int i = 0; i < 300; i++) {
            match::DealBottles(m);
            for (match::Drink d : m.m_Bottles) {
                CHECK(d == match::Drink::WATER || d == match::Drink::HELLSPIRYTUS);
                iWater += d == match::Drink::WATER;
                iSpirytus += d == match::Drink::HELLSPIRYTUS;
            }
        }
        CHECK(iWater > 300 && iSpirytus > 300);
        // Astaquila: each strong bottle Astaquila, its number her intoxication; accepted, her intoxication is halved.
        m.m_Rule = rules::State{};
        m.m_Femme.m_iIntoxication = 40;
        match::ApplyRule(m, Suggestion{ASTAQUILA, NONE, 200});
        CHECK(m.m_Femme.m_iIntoxication == 20 && m.m_Rule.m_iRule == ASTAQUILA && m.m_iFollowAbv == 20);
        int iAstaquila = 0, iHellmouth = 0;
        for (int i = 0; i < 300; i++) {
            match::DealBottles(m);
            for (match::Drink d : m.m_Bottles) {
                CHECK(d == match::Drink::HELLMOUTH || d == match::Drink::ASTAQUILA);
                iAstaquila += d == match::Drink::ASTAQUILA;
                iHellmouth += d == match::Drink::HELLMOUTH;
                if (d == match::Drink::ASTAQUILA)
                    CHECK(match::BottleAbv(m, d) == 20 && match::Info(d).m_bSpecial && !match::Info(d).m_bHasCard);
            }
        }
        CHECK(iAstaquila > 300 && iHellmouth > 300);
        // Its glass adds her intoxication (doubled under Double), to her and to the player.
        m.m_Glasses = {match::Drink::ASTAQUILA, match::Drink::HELLMOUTH, match::Drink::HELLMOUTH};
        m.m_iFemmeGlass = 0;
        m.m_iPlayerGlass = 1;
        m.m_Femme.m_iMax = 99;
        m.m_Player.m_iMax = 99;
        m.m_Player.m_iIntoxication = 0;
        match::DrinkGlasses(m);
        CHECK(m.m_Femme.m_iIntoxication == 40 && m.m_Player.m_iIntoxication == 1);
        m.m_Rule.m_iRule = ASTAQUILA;
        m.m_Rule.m_iPartner = DOUBLE;
        m.m_iFollowAbv = 10;
        CHECK(match::GlassAbv(m, match::Drink::ASTAQUILA) == 20);
    }
    {
        match::Match m;
        match::SetLevel(3);
        match::Start(m, 0, 5);
        m.m_Femme.m_iMax = 99;
        m.m_Player.m_iMax = 99;
        m.m_Glasses = {match::Drink::HELLQUILA, match::Drink::HELLMOUTH, match::Drink::WATER};
        // Demon's Decree: what she drinks is taken off her, so Water raises her.
        m.m_Rule.m_iRule = DECREE;
        m.m_Femme.m_iIntoxication = 20;
        m.m_iFemmeGlass = 0;
        m.m_iPlayerGlass = 1;
        match::DrinkGlasses(m);
        CHECK(m.m_Femme.m_iIntoxication == 15 && m.m_Player.m_iIntoxication == 1);
        m.m_iFemmeGlass = 2;
        m.m_iPlayerGlass = 1;
        m.m_Femme.m_iIntoxication = 20;
        match::DrinkGlasses(m);
        CHECK(m.m_Femme.m_iIntoxication == 23);
        m.m_Femme.m_iIntoxication = 2;
        m.m_iFemmeGlass = 0;
        match::DrinkGlasses(m);
        CHECK(m.m_Femme.m_iIntoxication == 0);  // not below 0
    }
    {
        // Last Call: reaching her maximum only sets her back to maximum - 6; 10 over it, she busts.
        match::Match m;
        match::SetLevel(3);
        match::Start(m, 0, 5);
        m.m_Rule.m_iRule = LAST_CALL;
        m.m_Femme.m_iMax = 10;
        m.m_Player.m_iMax = 99;
        m.m_Glasses = {match::Drink::HELLQUILA, match::Drink::HELLMOUTH, match::Drink::HELLSPIRYTUS};
        m.m_Femme.m_iIntoxication = 8;
        m.m_iFemmeGlass = 0;
        m.m_iPlayerGlass = 1;
        CHECK(match::DrinkGlasses(m) == match::Outcome::GOING_ON);  // 13: over by 3
        CHECK(m.m_Femme.m_iIntoxication == 4 && !m.m_Femme.m_bBusted);
        m.m_Femme.m_iIntoxication = 8;
        m.m_iFemmeGlass = 2;  // 17: over by 7
        CHECK(match::DrinkGlasses(m) == match::Outcome::GOING_ON && m.m_Femme.m_iIntoxication == 4);
        m.m_Femme.m_iMax = 6;
        m.m_Rule.m_iPartner = DOUBLE;  // 9 x 2 = 18: 5 + 18 = 23, over by 17
        m.m_Femme.m_iIntoxication = 5;
        CHECK(match::DrinkGlasses(m) == match::Outcome::PLAYER_WINS && m.m_Femme.m_bBusted);
        m.m_Rule = rules::State{};  // without the rule, reaching the maximum busts
        m.m_Femme.m_bBusted = false;
        m.m_Femme.m_iIntoxication = 5;
        m.m_Femme.m_iMax = 10;
        m.m_iFemmeGlass = 0;
        CHECK(match::DrinkGlasses(m) == match::Outcome::PLAYER_WINS);
    }
    {
        // Femme's Blessing: his drink not stronger than hers takes 10 off his maximum; a stronger one does not.
        match::Match m;
        match::SetLevel(4);
        match::Start(m, 0, 5);
        m.m_Rule.m_iRule = BLESSING;
        m.m_Femme.m_iMax = 99;
        m.m_Player.m_iMax = 30;
        m.m_Glasses = {match::Drink::HELLQUILA, match::Drink::HELLMOUTH, match::Drink::HELLQUILA};
        m.m_iFemmeGlass = 0;
        m.m_iPlayerGlass = 1;  // 1 against 5
        match::DrinkGlasses(m);
        CHECK(m.m_Player.m_iMax == 20);
        m.m_iFemmeGlass = 0;
        m.m_iPlayerGlass = 2;  // 5 against 5: not stronger
        match::DrinkGlasses(m);
        CHECK(m.m_Player.m_iMax == 10);
        m.m_Glasses = {match::Drink::HELLMOUTH, match::Drink::HELLMOUTH, match::Drink::HELLSPIRYTUS};
        m.m_iFemmeGlass = 0;
        m.m_iPlayerGlass = 2;  // 9 against 1: stronger, no drop
        match::DrinkGlasses(m);
        CHECK(m.m_Player.m_iMax == 10);
        m.m_iFemmeGlass = 0;
        m.m_iPlayerGlass = 1;
        m.m_Player.m_iIntoxication = 4;
        m.m_Glasses = {match::Drink::HELLMOUTH, match::Drink::HELLMOUTH, match::Drink::HELLMOUTH};
        CHECK(match::DrinkGlasses(m) == match::Outcome::FEMME_WINS && m.m_Player.m_iMax == 0);  // 10 - 10, at least 0 (0x144deb260): he busts
    }
    {
        // ResetFamRuleGauge: a full gauge refills from the carry, the rest stays; without carry both go to 0.
        State st;
        st.m_iCarry = 5;
        CHECK(rules::ResetGauge(st, rules::GAUGE_MAX) == 3 && st.m_iCarry == 2);
        CHECK(rules::ResetGauge(st, rules::GAUGE_MAX) == 2 && st.m_iCarry == 0);
        st.m_iCarry = 4;
        CHECK(rules::ResetGauge(st, 2) == 0 && st.m_iCarry == 0);
    }
    {
        // DrawCard's bEndsFamSkillOnBegin: the rule (and a pair's partner) ends after one turn, Limit's lock with it; the carry stays.
        match::Match m;
        match::SetLevel(3);
        match::Start(m, 0, 21);
        match::AddTrick(m, match::Trick::CHECK);
        match::ApplyRule(m, Suggestion{LIMIT, TRIPLE, 300});
        m.m_Rule.m_iCarry = 2;
        CHECK(m.m_Rule.Any() && m.m_iLimitType >= 0);
        match::EndRule(m);
        CHECK(!m.m_Rule.Any() && m.m_Rule.m_iPartner == NONE && m.m_iLimitType == -1 && m.m_Rule.m_iCarry == 2);
        CHECK(rules::GlassAbv(m.m_Rule, 5, false) == 5);  // Triple's x3 gone
    }
    {
        // Limit: one card type a turn; Hangover: a card (in hand or buff row, not a Bad Buzz +1) becomes a Bad Buzz in the buff row.
        match::Match m;
        match::SetLevel(3);
        match::Start(m, 0, 21);
        m.m_Player.m_iIntoxication = 50;
        m.m_Player.m_iMax = 99;
        m.m_iCoins = 500;
        for (match::Trick t : {match::Trick::CHECK, match::Trick::DOUBLE_FIST, match::Trick::COOL_OFF})
            match::AddTrick(m, t);
        match::ApplyRule(m, Suggestion{LIMIT, NONE, 200});
        CHECK(m.m_iLimitType >= 0);
        int iUsable = 0;
        for (int i = 0; i < m.m_iHandCount; i++)
            if (match::CanUseTrick(m, m.m_Hand[static_cast<size_t>(i)])) {
                iUsable++;
                CHECK(static_cast<int>(m.m_Hand[static_cast<size_t>(i)]) == m.m_iLimitType);
            }
        CHECK(iUsable == 1);
        std::map<int, int> types;
        for (int i = 0; i < 300; i++) {
            match::NextTurn(m);
            types[m.m_iLimitType]++;
        }
        CHECK(types.size() == 3);
        // Even over the distinct types, however many of each the hand holds; Check, once drawn, is drawn again 1 time in 3.
        {
            match::Match c = m;
            c.m_iHandCount = 0;
            for (match::Trick t : {match::Trick::CHECK, match::Trick::COOL_OFF, match::Trick::COOL_OFF, match::Trick::COOL_OFF})
                match::AddTrick(c, t);
            c.m_iLimitType = -1;
            bool bCheckUsable = match::CanUseTrick(c, match::Trick::CHECK) && match::CanUseTrick(c, match::Trick::COOL_OFF);
            int iChecks = 0;
            for (int i = 0; i < 6000; i++) {
                match::PickLimit(c);
                iChecks += c.m_iLimitType == static_cast<int>(match::Trick::CHECK);
            }
            if (bCheckUsable)
                CHECK(std::abs(iChecks - 2500) < 200);  // 1/2 x (1 - 1/3 x 1/2) = 5/12
            else
                CHECK(iChecks == 0);
        }
        m.m_Rule = rules::State{};
        match::NextTurn(m);
        CHECK(m.m_iLimitType == -1 && match::CanUseTrick(m, match::Trick::CHECK) && match::CanUseTrick(m, match::Trick::COOL_OFF));
        match::Match h;
        match::Start(h, 0, 3);
        for (match::Trick t : {match::Trick::CHECK, match::Trick::CHECK, match::Trick::COOL_OFF})
            match::AddTrick(h, t);
        match::ApplyRule(h, Suggestion{HANGOVER, NONE, 200});
        CHECK(h.m_iHandCount == 2 && h.m_iBuffCount == 1 && h.m_Buffs[0].m_Card == match::Trick::BUZZ_1);
        match::Match e;
        match::Start(e, 0, 3);
        match::ApplyRule(e, Suggestion{HANGOVER, NONE, 200});  // nothing to turn
        CHECK(e.m_iHandCount == 0 && e.m_iBuffCount == 0);
        match::AddBuff(e, match::Trick::LIVER_2);
        match::ApplyRule(e, Suggestion{HANGOVER, NONE, 200});  // an empty hand: the Liver in the buff row gives way
        CHECK(e.m_iBuffCount == 1 && e.m_Buffs[0].m_Card == match::Trick::BUZZ_1);
        match::ApplyRule(e, Suggestion{HANGOVER, NONE, 200});  // only a Bad Buzz +1 is left, and it is not a target
        CHECK(e.m_iBuffCount == 1 && e.m_Buffs[0].m_Card == match::Trick::BUZZ_1);
        // The pair: a Hangover and Trick Tax, both in force.
        match::Match pair;
        match::Start(pair, 0, 3);
        match::AddTrick(pair, match::Trick::CHECK);
        match::ApplyRule(pair, Suggestion{TAX, HANGOVER, 280});
        CHECK(pair.m_Rule.Has(TAX) && pair.m_Rule.Has(HANGOVER) && match::TrickCost(pair) == 100 && pair.m_iBuffCount == 1);
    }
    {
        // The save-kept flag: the first suggestion ever is told once, then not again until it is cleared.
        rules::SetSuggestSeen(false);
        CHECK(!SuggestSeen() && MarkSuggestSeen() && SuggestSeen() && !MarkSuggestSeen());
        rules::SetSuggestSeen(false);
        CHECK(MarkSuggestSeen());
    }
    std::printf(failures ? "rules_check: %d FAILED\n" : "rules_check: all passed\n", failures);
    return failures ? 1 : 0;
}
