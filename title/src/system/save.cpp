// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "system/save.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>
#include <SDL3/SDL.h>
#include <xodk.hpp>

#include "system/audio.hpp"
#include "menus/help.hpp"
#include "game/tutorial.hpp"
#include "game/match.hpp"
#include "game/rules.hpp"
#include "game/souls.hpp"
#include "game/story.hpp"

namespace saves = xodk::console::saves;
namespace safe_save = xodk::runtime::files::safe_save;
namespace ini = xodk::runtime::files::ini;

namespace save {
namespace {

// The save's name on the dashboard. The test builds play by themselves: they keep to a save of their own.
#if defined(TITLE_TEST) || defined(SKIP_TITLE) || defined(BAR_TOUR)
constexpr const char *SAVE_NAME = "Test";
#else
constexpr const char *SAVE_NAME = "Story";
#endif
constexpr int VERSION = 1;
constexpr int CHALLENGE_ENDING = 10;  // ChallengeUnlockEndingID
constexpr int CHALLENGE_COINS = 300;  // ChallengeInitialCoins
bool g_bInChallenge = false;
std::string FileName() { return g_bInChallenge ? "challenge.ini" : "save.ini"; }
std::string PreviousName() { return g_bInChallenge ? "challenge_previous.ini" : "previous.ini"; }
constexpr int MAX_COINS = 999, MAX_LEVEL = 5, MAX_WINS = 999, RABBITS = 6;

int Number(const ini::Document &document, const char *pszSection, const char *pszKey, int iFallback, int iLow, int iHigh)
{
    return static_cast<int>(std::clamp<int64_t>(document.GetIntegerValue(pszSection, pszKey, iFallback), iLow, iHigh));
}

// A row of digits, one for each thing: "01000" (missing ones are 0).
template <typename T>
std::string Digits(const T *pValues, int iCount)
{
    std::string text;
    for (int i = 0; i < iCount; i++)
        text += static_cast<char>('0' + static_cast<int>(pValues[i]));
    return text;
}

template <typename T>
void ReadDigits(const std::string &text, T *pValues, int iCount, int iHigh)
{
    for (int i = 0; i < iCount; i++) {
        int iDigit = i < static_cast<int>(text.size()) ? text[static_cast<size_t>(i)] - '0' : 0;
        pValues[i] = static_cast<T>(iDigit >= 0 && iDigit <= iHigh ? iDigit : 0);
    }
}

// Numbers in a comma-separated list ("6,0,14"): the souls swallowed (an id each) and the soul in each spot. A list of digits
// without commas is the first release's spots ("01300").
std::string List(const uint8_t *pu8Values, int iCount)
{
    std::string text;
    for (int i = 0; i < iCount; i++)
        text += (i ? "," : "") + std::to_string(pu8Values[i]);
    return text;
}

// The same for a list without gaps: a 0 ends it, as one number alone ("47") would be read as digits.
std::string EndedList(const uint8_t *pu8Values, int iCount) { return iCount > 0 ? List(pu8Values, iCount) + ",0" : ""; }

int ReadList(const std::string &text, uint8_t *pu8Values, int iCapacity, int iHigh)
{
    int iCount = 0;
    if (text.find(',') == std::string::npos) {  // digits (the first release's spots), or one number
        for (char c : text)
            if (iCount < iCapacity && c >= '0' && c <= '9')
                pu8Values[iCount++] = static_cast<uint8_t>(c - '0' <= iHigh ? c - '0' : 0);
        return iCount;
    }
    size_t nAt = 0;
    while (nAt <= text.size() && iCount < iCapacity) {
        size_t nEnd = text.find(',', nAt);
        int n = std::atoi(text.substr(nAt, nEnd == std::string::npos ? std::string::npos : nEnd - nAt).c_str());
        pu8Values[iCount++] = static_cast<uint8_t>(n >= 0 && n <= iHigh ? n : 0);
        if (nEnd == std::string::npos)
            break;
        nAt = nEnd + 1;
    }
    return iCount;
}

// What follows from the rest of a save: KeyItemsReturnedOnWin, and an item that came with its soul.
void Complete(Progress &p)
{
    if (p.m_iLevel == 4 || (p.m_iLevel == 3 && p.m_iWins >= 3))
        p.m_bHasKey = p.m_bHasGold = true;
    if (p.m_bHasKey && p.m_Acquired[souls::SILVER] == 0)
        p.m_Acquired[souls::SILVER] = 1;
    if (p.m_bHasGold && p.m_Acquired[souls::GOLD] == 0)
        p.m_Acquired[souls::GOLD] = 1;
}

// False when the file is not a whole save of a version this build knows.
bool Read(const std::string &path, Progress &progress)
{
    ini::Document document;
    if (ini::Document::LoadFile(path.c_str(), &document) != ini::Result::SUCCESS)
        return false;
    int64_t i64Version = document.GetIntegerValue("Save", "Version", 0);
    if (i64Version < 1 || i64Version > VERSION || document.GetIntegerValue("End", "Whole", 0) != 1) {
        std::printf("save: %s is not a save (version %d)\n", path.c_str(), static_cast<int>(i64Version));
        return false;
    }
    Progress p;
    p.m_iCoins = Number(document, "Progress", "Coins", p.m_iCoins, 0, MAX_COINS);
    p.m_iExperience = Number(document, "Progress", "Experience", 0, 0, match::MOST_EXPERIENCE);  // (a save from before it: LEVEL 1)
    p.m_iLives = Number(document, "Progress", "Lives", -1, -1, 3);  // (a save from before them: full)
    p.m_bFamSuggested = document.GetBoolValue("Progress", "FamSuggested", false);  // (a save from before it: she has not suggested yet)
    // (A save from before the notes: a match has been played, so only the LEVEL's is still to come.)
    p.m_bSeenFirstPlay = document.GetBoolValue("Progress", "SeenFirstPlay", true);
    p.m_bSeenLevel = document.GetBoolValue("Progress", "SeenLevel", false);
    p.m_bSeenChallenge = document.GetBoolValue("Progress", "SeenChallenge", false);
    p.m_iTutorial = Number(document, "Progress", "Tutorial", 0, 0, tutorial::MOST_STATE);
    p.m_bWonOnce = document.GetBoolValue("Progress", "Won", false);
    p.m_iLevel = Number(document, "Progress", "Level", 1, 1, MAX_LEVEL);
    p.m_iRound = Number(document, "Progress", "Round", 1, 1, p.m_iLevel == match::CHALLENGE ? match::CHALLENGE_ROUNDS : 3);
    p.m_iMood = Number(document, "Progress", "Mood", 0, 0, 5);
    p.m_iBlock = Number(document, "Progress", "Block", 1, 1, 12);
    p.m_bStrong = document.GetBoolValue("Progress", "Strong", false);
    p.m_iWins = Number(document, "Progress", "Wins", 0, 0, MAX_WINS);
    p.m_bHasKey = document.GetBoolValue("Progress", "SilverKey", false);
    // The story (a save from before it has none of these: the items not held, no ending reached).
    p.m_bHasGold = document.GetBoolValue("Progress", "GoldKey", false);
    p.m_bHasFragment = document.GetBoolValue("Progress", "GoddessFragment", false);
    p.m_u32Endings = static_cast<uint32_t>(Number(document, "Progress", "Endings", 0, 0, 0x7FFF));
    p.m_u32RunEndings = static_cast<uint32_t>(Number(document, "Progress", "RunEndings", 0, 0, 0x7FFF));
    ReadDigits(document.GetStringValue("Progress", "Notes", ""), p.m_aTipKnown, TIP_COUNT, 1);
    p.m_u8Paintings = static_cast<uint8_t>(Number(document, "Progress", "Paintings", 0, 0, 7));  // (optional: none seen in an older save)
    p.m_bFamInRoom = document.GetBoolValue("Progress", "FamInRoom", false);
    // (optional too; "Nights", from before "NightsTotal", missed the night that ended in END_010:
    // the save claimed to be a virgin every new game, right after femme had it on the leash.)
    int iOldNights = Number(document, "Progress", "Nights", 0, 0, story::MAX_NIGHTS - 1);
    bool bMissedOne = (p.m_u32Endings >> 2 & 1) != 0 && iOldNights >= story::NIGHTS_TO_ENDING - 1;
    p.m_u8Nights = static_cast<uint8_t>(Number(document, "Progress", "NightsTotal", iOldNights + (bMissedOne ? 1 : 0), 0, story::MAX_NIGHTS));
    // The souls swallowed (AcquiredSoulCounts): "id:count" pairs; a save from before them has none, but the first key item it holds
    // came with its soul. The tip LustSoul is kept for the Lust series.
    {
        std::string text = document.GetStringValue("Progress", "SoulsOwned", "");
        for (size_t nAt = 0; nAt < text.size();) {
            size_t nEnd = text.find(',', nAt);
            std::string pair = text.substr(nAt, nEnd == std::string::npos ? std::string::npos : nEnd - nAt);
            int iId = std::atoi(pair.c_str()), iCount = pair.find(':') != std::string::npos ? std::atoi(pair.c_str() + pair.find(':') + 1) : 1;
            if (iId > 0 && iId < souls::MAX_SOULS)
                p.m_Acquired[static_cast<size_t>(iId)] = static_cast<uint8_t>(std::clamp(iCount, 0, 255));
            nAt = nEnd == std::string::npos ? text.size() : nEnd + 1;
        }
        p.m_bLustTip = document.GetBoolValue("Progress", "LustTip", false);
        std::string seen = document.GetStringValue("Progress", "CardsSeen", "");
        p.m_bMenuKnown = !seen.empty();  // (optional: Restore fills them in for an older save)
        if (p.m_bMenuKnown) {
            ReadList(seen, p.m_SeenRank.data(), souls::CARD_COUNT, 4);
            uint8_t aRecent[souls::RECENT_MAX] = {};
            int iCount = ReadList(document.GetStringValue("Progress", "RecentSouls", ""), aRecent, souls::RECENT_MAX, souls::MAX_SOULS - 1);
            for (int i = 0; i < iCount; i++)
                if (aRecent[i] != 0)
                    p.m_Recent[static_cast<size_t>(p.m_iRecentCount++)] = aRecent[i];
        }
    }
    p.m_bInBar = document.GetBoolValue("Bar", "InBar", false);
    if (p.m_bInBar) {
        p.m_bBarDrinkUsed = document.GetBoolValue("Bar", "DrinkUsed", false);
        p.m_bHeadStart = document.GetBoolValue("Bar", "HeadStart", false);
        // The souls waiting for the next match (a save from the first release held one: SwallowedSoul).
        uint8_t aPending[souls::PENDING_MAX] = {};
        int iWaiting = ReadList(document.GetStringValue("Bar", "Pending", ""), aPending, souls::PENDING_MAX, souls::MAX_SOULS - 1);
        for (int i = 0; i < iWaiting; i++)
            if (aPending[i] != 0)
                p.m_Pending[static_cast<size_t>(p.m_iPendingCount++)] = aPending[i];
        if (int iOld = Number(document, "Bar", "SwallowedSoul", 0, 0, souls::SILVER); iOld > 0 && p.m_iPendingCount == 0 && iOld != souls::SILVER) {
            p.m_Pending[0] = static_cast<uint8_t>(iOld);
            p.m_iPendingCount = 1;
        }
        ReadList(document.GetStringValue("Bar", "Souls", ""), p.m_aSoul, SPOT_COUNT, souls::MAX_SOULS - 1);
        p.m_iRabbit = Number(document, "Bar", "Rabbit", -1, -1, RABBITS - 1);
        p.m_iRabbitTip = Number(document, "Bar", "RabbitNote", -1, -1, TIP_COUNT - 1);
        p.m_bRabbitFound = document.GetBoolValue("Bar", "RabbitFound", false);
    }
    Complete(p);
    progress = p;
    return true;
}

std::string Write(const Progress &p)
{
    std::string text = "[Save]\r\n";
    auto number = [&text](const char *pszKey, int iValue) { text += std::string(pszKey) + "=" + std::to_string(iValue) + "\r\n"; };
    auto yes = [&text](const char *pszKey, bool bValue) { text += std::string(pszKey) + (bValue ? "=true\r\n" : "=false\r\n"); };
    number("Version", VERSION);
    text += "\r\n[Progress]\r\n";
    number("Coins", p.m_iCoins);
    number("Experience", p.m_iExperience);
    number("Lives", p.m_iLives);
    yes("FamSuggested", p.m_bFamSuggested);
    yes("SeenFirstPlay", p.m_bSeenFirstPlay);
    yes("SeenLevel", p.m_bSeenLevel);
    yes("SeenChallenge", p.m_bSeenChallenge);
    number("Tutorial", p.m_iTutorial);
    yes("Won", p.m_bWonOnce);
    number("Level", p.m_iLevel);
    number("Round", p.m_iRound);
    number("Mood", p.m_iMood);
    number("Block", p.m_iBlock);
    yes("Strong", p.m_bStrong);
    number("Wins", p.m_iWins);
    yes("SilverKey", p.m_bHasKey);
    yes("GoldKey", p.m_bHasGold);
    yes("GoddessFragment", p.m_bHasFragment);
    number("Endings", static_cast<int>(p.m_u32Endings));
    number("RunEndings", static_cast<int>(p.m_u32RunEndings));
    text += "Notes=" + Digits(p.m_aTipKnown, TIP_COUNT) + "\r\n";
    number("Paintings", p.m_u8Paintings);
    yes("FamInRoom", p.m_bFamInRoom);
    number("NightsTotal", p.m_u8Nights);
    {
        std::string owned;
        for (int iId = 1; iId < souls::MAX_SOULS; iId++)
            if (p.m_Acquired[static_cast<size_t>(iId)] > 0)
                owned += (owned.empty() ? "" : ",") + std::to_string(iId) + ":" + std::to_string(p.m_Acquired[static_cast<size_t>(iId)]);
        text += "SoulsOwned=" + owned + "\r\n";
    }
    yes("LustTip", p.m_bLustTip);
    if (p.m_bMenuKnown) {
        text += "RecentSouls=" + EndedList(p.m_Recent.data(), p.m_iRecentCount) + "\r\n";
        text += "CardsSeen=" + List(p.m_SeenRank.data(), souls::CARD_COUNT) + "\r\n";
    }
    text += "\r\n[Bar]\r\n";
    yes("InBar", p.m_bInBar);
    yes("DrinkUsed", p.m_bBarDrinkUsed);
    yes("HeadStart", p.m_bHeadStart);
    text += "Pending=" + EndedList(p.m_Pending.data(), p.m_iPendingCount) + "\r\n";
    text += "Souls=" + List(p.m_aSoul, SPOT_COUNT) + "\r\n";
    number("Rabbit", p.m_iRabbit);
    number("RabbitNote", p.m_iRabbitTip);
    yes("RabbitFound", p.m_bRabbitFound);
    text += "\r\n[End]\r\nWhole=1\r\n";
    return text;
}

// The save's folder if it is there (looking does not make it), or empty.
std::string FindFolder()
{
    std::vector<saves::Save> list;
    if (saves::ListSaves(&list) == saves::SaveResult::SUCCESS)
        for (const saves::Save &one : list)
            if (one.name == SAVE_NAME)
                return one.path;
    return "";
}

} // namespace

// StoreSeen's writing takes longer than a frame, so it has a thread. Everything else here waits for it first: the save has one user at a time.
struct SeenWriter {
    SDL_Thread *m_pThread = nullptr;
    bool m_bFirstPlay = false;
    bool m_bLevel = false;
    int m_iTutorial = 0;
};
static SeenWriter g_SeenWriter;

void FinishSeen()
{
    if (g_SeenWriter.m_pThread != nullptr)
        SDL_WaitThread(g_SeenWriter.m_pThread, nullptr);
    g_SeenWriter.m_pThread = nullptr;
}

bool g_bChallengeSeen = false;
void UseChallenge(bool bChallenge)
{
    FinishSeen();
    g_bInChallenge = bChallenge;
}
bool ChallengeOpen(uint32_t u32Endings) { return (u32Endings >> CHALLENGE_ENDING & 1) != 0; }

Progress NewChallenge(const Progress &story)
{
    Progress p;
    p.m_iLevel = match::CHALLENGE;
    p.m_bStrong = true;
    p.m_bWonOnce = true;  // (no first win's scene)
    p.m_iCoins = CHALLENGE_COINS;
    // LEVEL 1 and no souls: only the endings and what was seen are the player's in both.
    p.m_u32Endings = story.m_u32Endings;
    p.m_u8Nights = story.m_u8Nights;
    p.m_bFamSuggested = story.m_bFamSuggested;
    p.m_bSeenFirstPlay = story.m_bSeenFirstPlay;
    p.m_bSeenLevel = story.m_bSeenLevel;
    p.m_bSeenChallenge = true;
    return p;
}

void BringOver()
{
    audio::DiscLock lock;
    std::string title, folder, contents;
    if (saves::PrepareTitleFolder(&title) != saves::SaveResult::SUCCESS)  // (this maps E: too)
        return;
    const std::string old = std::string(saves::USER_DATA_FOLDER) + "50470003\\";  // PG-003
    const std::string from = old + SAVE_NAME + "\\";  // (a save's folder has the save's name)
    auto has = [&contents](const std::string &path) { return safe_save::ReadFileContents(path.c_str(), &contents) == safe_save::Result::SUCCESS; };
#ifdef MOVE_TEST
    Progress made;
    made.m_bWonOnce = true;
    made.m_iCoins = 77;
    SDL_CreateDirectory((old + SAVE_NAME).c_str());
    (void)safe_save::ReplaceFileContents((from + "save.ini").c_str(), Write(made));
    (void)safe_save::ReplaceFileContents((old + "settings.ini").c_str(), std::string_view("[Settings]\r\nVersion=1\r\n"));
#endif
    if (!has(title + "settings.ini") && has(old + "settings.ini"))
        (void)safe_save::ReplaceFileContents((title + "settings.ini").c_str(), contents);
    const std::string here = FindFolder();
    if ((here.empty() || !has(here + "save.ini")) && (has(from + "save.ini") || has(from + "previous.ini")) &&
        saves::OpenSave(SAVE_NAME, &folder) == saves::SaveResult::SUCCESS)
        for (const char *pszName : {"challenge_previous.ini", "challenge.ini", "previous.ini", "save.ini"})  // save.ini last: with it, all are here
            if (has(from + pszName))
                std::printf("save: %s brought over: %s\n", pszName, safe_save::DescribeResult(safe_save::ReplaceFileContents((folder + pszName).c_str(), contents)));
#ifdef MOVE_TEST
    Progress read, left;
    bool bGood = Load(read) && read.m_iCoins == 77 && has(title + "settings.ini") && Read(from + "save.ini", left) && left.m_iCoins == 77;
    while (!bGood)  // the test only gets past the boot logo if everything came over and the old save is still there
        SDL_Delay(1000);
#endif
}

static bool LoadNow(Progress &progress)
{
    audio::DiscLock lock;
    std::string folder = FindFolder();
#ifdef SAVE_TEST
    g_iLoadedFrom = folder.empty() ? 0 : Read(folder + FileName(), progress) ? 1 : Read(folder + PreviousName(), progress) ? 2 : 0;
    return g_iLoadedFrom != 0;
#else
    return !folder.empty() && (Read(folder + FileName(), progress) || Read(folder + PreviousName(), progress));
#endif
}

bool Load(Progress &progress)
{
    FinishSeen();
    return LoadNow(progress);
}

#ifdef _DEBUG
bool g_bHeld = false;
#endif

static bool StoreAlways(const Progress &progress);

bool Store(const Progress &progress)
{
#ifdef _DEBUG
    if (g_bHeld)
        return true;
#endif
    FinishSeen();
    return StoreAlways(progress);
}

static int WriteSeen(void *)
{
    Progress p;
    if (!LoadNow(p))
        return 0;
    const Progress before = p;
    p.m_bSeenFirstPlay = g_SeenWriter.m_bFirstPlay;
    p.m_bSeenLevel = g_SeenWriter.m_bLevel;
    p.m_iTutorial = g_SeenWriter.m_iTutorial;
    if (!(p == before))
        (void)StoreAlways(p);
    return 0;
}

void StoreSeen()
{
    FinishSeen();
    g_SeenWriter = {nullptr, help::Seen(help::Kind::ROUND), help::Seen(help::Kind::LEVEL), tutorial::State()};
    g_SeenWriter.m_pThread = SDL_CreateThread(WriteSeen, "save", nullptr);
    if (g_SeenWriter.m_pThread == nullptr)
        (void)WriteSeen(nullptr);
}

static bool StoreAlways(const Progress &given)
{
    Progress progress = given;
    Complete(progress);  // as Read does, or the check below finds a difference (level 4 chosen in the debug menu)
    audio::DiscLock lock;
    std::string folder;
    saves::SaveResult opened = saves::OpenSave(SAVE_NAME, &folder);
    if (opened != saves::SaveResult::SUCCESS) {
        std::printf("save: %s\n", saves::DescribeSaveResult(opened));
        return false;
    }
    // The save there is now kept as the one before, if it is a good one.
    std::string path = folder + FileName(), previous = folder + PreviousName(), contents;
    if (Progress old; Read(path, old) && safe_save::ReadFileContents(path.c_str(), &contents) == safe_save::Result::SUCCESS) {
        safe_save::Result kept = safe_save::ReplaceFileContents(previous.c_str(), contents);
        if (kept != safe_save::Result::SUCCESS)
            std::printf("save: previous.ini: %s\n", safe_save::DescribeResult(kept));
    }
    safe_save::Result written = safe_save::ReplaceFileContents(path.c_str(), Write(progress));
    // Read back: what was written is what Continue will find.
    Progress check;
    bool bGood = written == safe_save::Result::SUCCESS && Read(path, check) && check == progress;
    if (!bGood)
        std::printf("save: not saved: %s\n", safe_save::DescribeResult(written));
    return bGood;
}

#ifdef SEEN_TEST
#ifndef TITLE_TEST
#error "SEEN_TEST writes over the save: it needs TITLE_TEST, which has a save of its own"
#endif
void TestSeen()
{
    Progress p, read;
    bool bGood = Store(p);
    Uint64 longest = 0;
    for (int i = 0; bGood && i < 20; i++) {
        const bool bSeen = i % 2 == 0;
        help::SetSeen(help::Kind::LEVEL, bSeen);
        const Uint64 asked = SDL_GetTicksNS();
        StoreSeen();
        longest = std::max(longest, SDL_GetTicksNS() - asked);
        if (i % 3 == 0)  // the note alone, with a moment for its thread to end by itself
            SDL_Delay(300);
        bGood = Load(read) && read.m_bSeenLevel == bSeen && read.m_iCoins == p.m_iCoins;
        StoreSeen();  // a save at once after it: the save's values are the ones that stay
        p.m_iCoins = 100 + i;
        p.m_bSeenLevel = bSeen;
        bGood = bGood && Store(p) && Load(read) && read == p;
    }
    help::SetSeen(help::Kind::LEVEL, false);
    std::printf("save: notes test %s, the call took %d us at most\n", bGood ? "passed" : "FAILED", static_cast<int>(longest / 1000));
    while (!bGood)
        SDL_Delay(1000);
}
#endif

Progress Capture(const Search &search, int iCoins, int iExperience, bool bWonOnce)
{
    Progress p;
    p.m_iCoins = std::clamp(iCoins, 0, MAX_COINS);
    p.m_iExperience = std::clamp(iExperience, 0, match::MOST_EXPERIENCE);
    p.m_bWonOnce = bWonOnce;
    p.m_bFamSuggested = rules::SuggestSeen();
    p.m_bSeenFirstPlay = help::Seen(help::Kind::ROUND);
    p.m_bSeenLevel = help::Seen(help::Kind::LEVEL);
    p.m_iTutorial = tutorial::State();
    p.m_iLevel = search.m_iLevel;
    p.m_iRound = search.m_iRound;
    p.m_iMood = search.m_iMood;
    p.m_iBlock = match::ChallengeBlock();
    p.m_bStrong = match::Strong();
    p.m_bSeenChallenge = g_bChallengeSeen;
    p.m_iWins = std::clamp(search.m_iWins, 0, MAX_WINS);
    p.m_bHasKey = search.m_bHasKey;
    p.m_bHasGold = search.m_bHasGold;
    p.m_bHasFragment = search.m_bHasFragment;
    p.m_u32Endings = search.m_u32Endings;
    p.m_u32RunEndings = search.m_u32RunEndings;
    std::copy(search.m_aTipKnown, search.m_aTipKnown + TIP_COUNT, p.m_aTipKnown);
    p.m_u8Paintings = search.m_u8Paintings;
    p.m_bFamInRoom = search.m_bFamInRoom;
    p.m_u8Nights = search.m_u8Nights;
    p.m_bInBar = true;
    p.m_bBarDrinkUsed = search.m_bBarDrinkUsed;
    p.m_bHeadStart = search.m_bHeadStart;
    const souls::State &owned = souls::Owned();
    p.m_Acquired = owned.m_Acquired;
    p.m_bLustTip = owned.m_bLustTip;
    p.m_Recent = owned.m_Recent;
    p.m_iRecentCount = owned.m_iRecentCount;
    p.m_SeenRank = owned.m_SeenRank;
    p.m_iPendingCount = owned.m_iPendingCount;
    std::copy(owned.m_Pending.begin(), owned.m_Pending.begin() + owned.m_iPendingCount, p.m_Pending.begin());
    for (int i = 0; i < SPOT_COUNT; i++)
        p.m_aSoul[i] = search.m_aSpotSouls[i].m_bThere ? search.m_aSpotSouls[i].m_u8Kind : 0;
    p.m_iRabbit = search.m_Rabbit.m_Spot.value_or(-1);
    p.m_iRabbitTip = search.m_Rabbit.m_Note.value_or(-1);
    p.m_bRabbitFound = search.m_Rabbit.m_bFound;
    return p;
}

void Restore(const Progress &progress, Search &search)
{
    search.m_iCoins = progress.m_iCoins;
    rules::SetSuggestSeen(progress.m_bFamSuggested);
    search.m_iLevel = progress.m_iLevel;
    search.m_iRound = progress.m_iRound;
    search.m_iMood = progress.m_iMood;
    search.m_iWins = progress.m_iWins;
    search.m_bHasKey = progress.m_bHasKey;
    search.m_bHasGold = progress.m_bHasGold;
    search.m_bHasFragment = progress.m_bHasFragment;
    search.m_u32Endings = progress.m_u32Endings;
    search.m_u32RunEndings = progress.m_u32RunEndings;
    std::copy(progress.m_aTipKnown, progress.m_aTipKnown + TIP_COUNT, search.m_aTipKnown);
    search.m_u8Paintings = progress.m_u8Paintings;
    search.m_bFamInRoom = progress.m_bFamInRoom;
    search.m_u8Nights = progress.m_u8Nights;
    search.m_bBarDrinkUsed = progress.m_bBarDrinkUsed;
    search.m_bHeadStart = progress.m_bHeadStart;
    souls::State &owned = souls::Owned();
    owned.m_Acquired = progress.m_Acquired;
    owned.m_bLustTip = progress.m_bLustTip;
    owned.m_Recent = progress.m_Recent;
    owned.m_iRecentCount = progress.m_iRecentCount;
    owned.m_SeenRank = progress.m_SeenRank;
    if (!progress.m_bMenuKnown)
        souls::FillRecent();
    owned.m_iPendingCount = progress.m_iPendingCount;
    std::copy(progress.m_Pending.begin(), progress.m_Pending.end(), owned.m_Pending.begin());
    for (int i = 0; i < SPOT_COUNT; i++) {
        search.m_aSpotSouls[i].m_bThere = progress.m_aSoul[i] != 0;
        search.m_aSpotSouls[i].m_u8Kind = progress.m_aSoul[i];
    }
    MoveStraySouls(search);
    auto orNone = [](int iSaved) { return iSaved >= 0 ? std::optional<int>(iSaved) : std::nullopt; };
    search.m_Rabbit.m_Spot = orNone(progress.m_iRabbit);
    search.m_Rabbit.m_Note = orNone(progress.m_iRabbitTip);
    search.m_Rabbit.m_bFound = progress.m_bRabbitFound;
}

#ifdef SAVE_TEST
int g_iOldCheck = 0, g_iLoadedFrom = 0;

void WriteOld(const Progress &progress)
{
    std::string text = Write(progress), old;
    for (size_t nAt = 0; nAt < text.size();) {
        size_t nEnd = text.find("\r\n", nAt);
        std::string line = text.substr(nAt, nEnd == std::string::npos ? std::string::npos : nEnd - nAt);
        nAt = nEnd == std::string::npos ? text.size() : nEnd + 2;
        if (line.rfind("Paintings=", 0) == 0 || line.rfind("FamInRoom=", 0) == 0 || line.rfind("Nights=", 0) == 0)
            continue;
        if (line.rfind("Souls=", 0) == 0)
            line = "Souls=" + List(progress.m_aSoul, 12);
        old += line + "\r\n";
    }
    audio::DiscLock lock;
    std::string path = FindFolder() + "save.ini";
    safe_save::Result written = safe_save::ReplaceFileContents(path.c_str(), old);
    Progress check;
    g_iOldCheck = written != safe_save::Result::SUCCESS ? 3 : Read(path, check) ? 1 : 2;
}

void Damage()
{
    audio::DiscLock lock;
    std::string path = FindFolder() + "save.ini";
    (void)safe_save::ReplaceFileContents(path.c_str(), std::string_view("[Save]\r\nVersion=1\r\n\r\n[Progress]\r\nCoins=7"));
}
#endif

} // namespace save
