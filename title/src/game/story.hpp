// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The story from level 2 on: level 3 to 5's songs, and the scenes of the events
// (CS_EVENT_050 to _240 and the endings' scripts) played at the stool as lines, choices and fades, ending in an ending's
// screen or the next level's match. The bar's state machine (search.cpp) runs a scene in SearchState::STORY.
#pragma once

#if defined(STORY_TEST) && !defined(STORY_PICKS)
#define STORY_PICKS ""  // the test builds' picks, a digit per choice
#endif

#include <cstdint>
#include <optional>

#include "game/event.hpp"
#include "graphics/ui.hpp"

struct Search;
struct Presses;

namespace story {

// OneNightEndingCount (0x144de839d): every third night ends in END_010. RecordOneNight counts from 0 again at the third; here the total is kept.
// how many times have i had sex with femme until she wants to put me on a dog leash
constexpr int NIGHTS_TO_ENDING = 3, MAX_NIGHTS = 99;

// DA_GameLevel_01 to _05: the level's SearchBGM, and its BattleBGMByAlcohol (the stem for the alcohol of the drunker of
// the two: -1, -2 and -4 from two thresholds each).
const char *SearchMusic(int iLevel);
const char *BattleMusic(int iLevel, int iAlcohol);
// The challenge's "Change the Mood": the level whose songs play instead (1 to 5; 0: not chosen). A round with level 4's Femme keeps level 4's.
extern int g_iMood;
const char *TalkMusic(int iLevel);

// The endings (EndingCall; AchieveEnding's number is id + 1 of END_0n0's n).
struct Ending {
    int m_iNumber;             // AchieveEnding's argument, 1 to 11
    const char *m_pszPicture;  // T_ENDING_nnn in story.pkl (event.pkl for END_000)
    const char *m_pszHeading, *m_pszName, *m_pszVoice;
    bool m_bFull;             // WB_Ending's Layout=Full (the picture over the screen)
    float m_flZoom, m_flFocusX, m_flFocusY;
    int m_iRetry;             // the growth screen's second button: 0 none (ShowGrowthScreenLeftOnly), 1 Continue from the search before
                           // (RetryFromSearch / RetryFromPreviousSearch), 2 from the start of the last battle (RetryFromLastBattle)
};
const Ending &EndingByNumber(int iNumber);
// The ending's look for the ending screen (RunEnding); the picture is in the story pack unless it is the first ending's.
EndingLook LookOf(const Ending &ending, const EventPack &storyPack, const EventPack &eventPack);

enum class Scene : uint8_t {
    NONE,
    LEVEL_START,   // CS_EVENT_040_01 / _070_01 / _220_01: Femme's lines as the level's first match begins
    GOLD_KEY,      // CS_EVENT_050_00
    GOLD_STOOL,    // CS_EVENT_060_01, _070_00's fight, EVE_070_000, EVE_040_010, level 3
    LEVEL3_WON,    // CS_EVENT_110_00 and _01
    TALK_120,      // CS_EVENT_120_00
    LEVEL4_WON,    // CS_EVENT_230_00, then END09 or END10
    PAINTING,      // CS_Search_Painting_* (level: 0 FamRoom, 1 Toilet, 2 Bar), END07 after the third
    TRIP,          // CS_EVENT_END05_00
    SELF_POLLUTION,  // CS_EVENT_END06_00
    CHALLENGE_END,    // CS_EVENT_CHALLENGE_100_00, then END_100
    CHALLENGE_EPILOGUE,  // ... and what follows its screen, then the growth screen
    ROOM_DOOR,     // CS_Search_FamRoomDoor with bFamInRoom (and CS_EVENT_090_00)
    ROOM_EXIT,     // CS_Search_FamRoomExit, then CS_EVENT_090_01
};

// The places of the camera on the stool: the talk's (the bar's), the match's seat, its close-up, its look down at the glasses.
enum View : int { VIEW_TALK, VIEW_MATCH, VIEW_CLOSE, VIEW_GLASSES };
void ViewEye(const struct Run &run, const float *pflTalk, float *pflEye);  // where it is now

// A movie's picture i, as paintings.pkl names it.
void MovieName(char (&cName)[32], const char *pszMovie, int i);

// What a scene ended with (main acts on it).
enum class Outcome : uint8_t { NONE, ENDING, GROWTH };  // GROWTH: an ending whose screen was shown before, its growth screen now

struct ChoiceButtons {
    bool m_bOpen = false;
    int m_iCount = 0;
    const char *m_ppszKeys[6] = {};
    int m_iFocused = 0;
    int m_iTaken = 0;  // the last choice's
    int m_iTestPicks = 0;  // how many of STORY_PICKS were used
};

// The comic (WB_ComicEvent): its frame, with the bar all black behind it. The picture in it is the run's panel, movie or film.
enum class ComicFrame : uint8_t { NONE, WITH_SKIP, WITHOUT_SKIP };
struct Comic {
    ComicFrame m_Frame = ComicFrame::NONE;
    float m_flOpenedAt = 0;
    std::optional<float> m_ClosedAt;  // it goes out from then on
    Transition m_Black;               // the black inside the frame
    float m_flLineY = 0;              // @SetComicDialoguePosition, in percent (0: at the top)
    std::optional<float> m_BandShownAt;  // the message band
};

// A still picture, which main reads from the story pack or the event pack into search.scenePictures.panel.
struct PanelPicture {
    char m_szName[32] = {};  // "": none
    float m_flMoveX = 0, m_flMoveY = 0;  // @MoveComicImage, in percent of the picture
    float m_flScale = 1;
};

// A looping movie out of paintings.pkl, NAME_000 and on: its picture of the moment is the panel.
struct PanelMovie {
    const char *m_pszName = nullptr;
    int m_iPictures = 0;
    float m_flStartedAt = 0;
    float m_flFramesPerSecond = 12;
};

// A film with its sound, which UpdateFilm plays. It stays on its last picture.
struct SceneFilm {
    const char *m_pszName = nullptr;
    const char *m_pszSound = nullptr;
    bool m_bLoops = false;
    bool m_bHeld = false;         // on its first picture
    bool m_bWholeScreen = false;  // otherwise it is in the comic's frame
};

// "Skip this scene?"
struct Skip {
    bool m_bAsked = false;
    Answer m_Answer = NO;
    bool m_bRunning = false;  // after YES: the steps run on unseen to the comic's end or a choice
};

// @ShowDeathCall: a name in red over the black.
struct DeathCall {
    const char *m_pszText = nullptr;
    float m_flShownAt = 0;
};

// A note's dialog over the scene, until A.
struct Note {
    const char *m_pszKey = nullptr;  // without _TITLE / _TEXT
    float m_flOpenedAt = 0;
};

// CS_EVENT_060_01's clip, on the stool.
struct KeySwallow {
    bool m_bShown = false;   // main holds its pictures while this is set
    float m_flStartsAt = 0;  // its first picture until then
};

// @SetCameraOffset on the stool. The match's views have the match's view angle.
struct Camera {
    View m_View = VIEW_TALK;
    View m_From = VIEW_TALK;
    float m_flMovedAt = 0;
    float m_flMoveSeconds = 0;
};

// CS_EVENT_230_00's two glasses.
struct FateGlasses {
    std::optional<float> m_ShownAt;
    std::optional<float> m_TakenAt;
    int m_iTaken = 0;
};

// A scene's running state (in Search). Its times are read from its own clock, which stands still while the Skip question is up.
struct Run {
    Scene m_Scene = Scene::NONE;
    int m_iLevel = 0;  // LEVEL_START's level
    float m_flClock = 0;

    int m_iStep = 0;  // of the scene's script
    bool m_bStepBegun = false;
    float m_flStepStartedAt = 0;

    bool m_bSeated = false;     // the player on the stool (Femme's talk loop drawn)
    bool m_bLineWaits = false;  // her line is up, A goes on
    std::optional<float> m_LineTypedAt;
    ChoiceButtons m_Choice;
    int m_iSavedChoice = 0;  // the glass taken, for a later step to ask
    FateGlasses m_Glasses;
    KeySwallow m_Swallow;
    Camera m_Camera;

    float m_flFade = 1;  // the black over the screen, as of this frame
    Transition m_Fading{.m_flFrom = 1, .m_flTo = 1};
    float m_flWhite = 0;  // @WhiteOut, as of this frame
    Transition m_Whitening;
    std::optional<float> m_NoiseShownAt;
    std::optional<float> m_NoiseHiddenAt;

    Comic m_Comic;
    PanelPicture m_Panel;
    PanelMovie m_Movie;
    SceneFilm m_Film;
    Skip m_Skip;

    DeathCall m_DeathCall;
    Note m_Note;
    const char *m_pszItem = nullptr;  // an item panel (SYS_00KEY_n without _00 / _01) with the panel's picture, until A

    std::optional<int> m_AreaAsked;  // for main: SetPlayerInFamRoom (1) or back to the bar (0) while the screen is black
    Outcome m_Outcome = Outcome::NONE;
    int m_iEnding = 0;  // the one to show with the outcome
};

// Begins the scene on a search that is on its feet at the stool (the sit-down fade is part of it), or just back from a match
// (the screen black), or, for GOLD_STOOL, already seated; iLevel is LEVEL_START's.
void Begin(Search &search, Scene scene, int iLevel = 0);
// LevelAdvanced: the level's first round with its wins reset (KeyItemsLostOnLevelStart), its lines, then the match.
void StartLevel(Search &search, int iLevel);
// One frame of a running scene. When it is over search.state has moved on (or the outcome is ENDING/GROWTH for main).
void Update(Search &search, const Presses &presses, float flSeconds, bool &bStandUp);
// The black over the screen (0 clear).
float Fade(const Search &search);
// Opens, plays and closes the film a scene asks for: each frame. True when that took long enough to leave out of the clock.
bool UpdateFilm(Search &search);
void CloseFilm(Search &search);
// After the fade: the scene's panel picture (main loads it into search.scenePictures.panel), its
// lines when the screen is black, and its choices.
void DrawOverlay(const Search &search, const Ui &ui);
// WB_ItemGet over the screen: the item's picture and the panel with its name and text (item_00, item_01).
void DrawItemPanel(const Ui &ui, GLuint texture, const char *pszItem);

// Whether the ending was reached before (the save's bits), and reached since New Game.
bool Achieved(const Search &search, int iNumber);
bool ReachedThisRun(const Search &search, int iNumber);

} // namespace story
