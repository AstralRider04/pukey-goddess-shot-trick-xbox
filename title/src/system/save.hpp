// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The player's progress on the hard disk: E:\UDATA\<title ID>\<save>\save.ini, where the dashboard's memory screen lists
// it, and beside it previous.ini, the save before it, read when save.ini is missing or damaged. Each is written whole
// beside the old one and renamed over it, so a power cut leaves the old save or the new one.
//
// What is kept is the PC's (BCS_SaveGame) as far as this build has it. As there, a round being played is not saved:
// Continue goes back to the bar as it was before it, or, with no match won yet, to the first match.
#pragma once

#include <array>
#include <cstdint>

#include "game/search.hpp"
#include "game/souls.hpp"

namespace save {

struct Progress {
    int m_iCoins = 100;
    int m_iExperience = 0;  // the alcohol drunk in matches: the player's LEVEL (match::LevelAt)
    int m_iLives = -1;      // the candles left (match::Lives); -1: full, as a save from before them
    bool m_bWonOnce = false;
    int m_iLevel = 1, m_iRound = 1;
    int m_iMood = 0;         // the challenge's songs (story::mood)
    int m_iBlock = 1;        // match::ChallengeBlock
    bool m_bStrong = false;  // match::SetStrong
    int m_iWins = 0;         // matches won in the level
    bool m_bHasKey = false;  // the first key item
    bool m_bHasGold = false, m_bHasFragment = false;  // the second and the third
    uint32_t m_u32Endings = 0, m_u32RunEndings = 0;   // bit n: ending n (1 to 11) reached; and reached since New Game
    bool m_aTipKnown[TIP_COUNT] = {};
    uint8_t m_u8Paintings = 0;  // the series of paintings seen (a bit for each)
    uint8_t m_u8Nights = 0;
    bool m_bFamInRoom = false;  // bFamInRoom (FamRetreatOnWin)
    // The visit to the bar going on (BCS_SearchSaveState): false before the first win, and nothing below counts then.
    bool m_bInBar = false;
    bool m_bBarDrinkUsed = false, m_bHeadStart = false;
    uint8_t m_aSoul[SPOT_COUNT] = {};  // the soul in each spot (souls.hpp's id; 0: none)
    // What the player has swallowed: how many of each soul (what they unlocked and raised follows), the ones waiting for the next match.
    std::array<uint8_t, souls::MAX_SOULS> m_Acquired{};
    std::array<uint8_t, souls::PENDING_MAX> m_Pending{};
    int m_iPendingCount = 0;
    bool m_bLustTip = false;
    // The souls swallowed last and the cards' ranks looked at (the in-game menu); m_bMenuKnown false: a save from before them.
    std::array<uint8_t, souls::RECENT_MAX> m_Recent{};
    int m_iRecentCount = 0;
    std::array<uint8_t, souls::CARD_COUNT> m_SeenRank{1, 1, 1};
    bool m_bMenuKnown = true;
    int m_iRabbit = -1, m_iRabbitTip = -1;
    bool m_bRabbitFound = false;
    bool m_bFamSuggested = false;  // MarkFamRuleSuggestSeen: she has suggested a rule once (the first time has her extra line); an optional key
    bool m_bSeenFirstPlay = false, m_bSeenLevel = false;  // the notes help.hpp shows once
    int m_iTutorial = 0;            // tutorial::State(); an optional key, off without it
    bool m_bSeenChallenge = false;  // the title's 99 Showdowns in Hell was pressed (bHasPressedChallengeButton): no NEW on it

    bool operator==(const Progress &) const = default;
};

// Which of the two saves the functions below are about: the story's, or 99 Showdowns in Hell's (challenge.ini, challenge_previous.ini beside it).
void UseChallenge(bool bChallenge);
extern bool g_bChallengeSeen;  // Progress::m_bSeenChallenge as it is now
// Whether the endings reached open 99 Showdowns in Hell, and a new game of it for who has this story.
bool ChallengeOpen(uint32_t u32Endings);
Progress NewChallenge(const Progress &story);
// Whether there is a save to continue, and it in progress. Nothing is written to the disk.
bool Load(Progress &progress);
// Copies the save and the settings made under the title's first ID (PG-003) into this one's folder, if there are none here yet.
// The old ones stay. Call it before settings::Load.
void BringOver();
// Writes the save (a moment of disk time: the audio thread waits for the disc meanwhile). False when it could not be.
bool Store(const Progress &progress);
// The notes seen (help.hpp, tutorial.hpp) into the save on the disk, the rest of it as it is there: also in a match, and with cheats used.
// A thread writes them; FinishSeen waits for it (before the program ends).
void StoreSeen();
void FinishSeen();
#ifdef SEEN_TEST
// The test build: notes and saves written right after each other, 20 times; returns only if each one is in the save.
void TestSeen();
#endif

#ifdef _DEBUG
extern bool g_bHeld;  // the debug menu's cheats were used: Store writes nothing
#endif

// The progress as the bar has it, and the bar as the progress has it (its state is the caller's).
Progress Capture(const Search &search, int iCoins, int iExperience, bool bWonOnce);
void Restore(const Progress &progress, Search &search);

#ifdef SAVE_TEST
// The test build: save.ini overwritten with rubbish.
void Damage();
// The save as an older build wrote it (before the paintings and the 16 spots: 12 souls, no Paintings / FamInRoom), from this progress.
void WriteOld(const Progress &progress);
extern int g_iLoadedFrom;  // Load's: 0 nothing, 1 save.ini, 2 previous.ini
extern int g_iOldCheck;  // WriteOld's read back: 0 not run, 1 read well, 2 not read, 3 not written
#endif

} // namespace save
