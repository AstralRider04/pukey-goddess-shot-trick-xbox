// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "game/story.hpp"

#include <GL/gl.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>
#include <vector>

#include "system/audio.hpp"
#include "game/battle_data.hpp"
#include "menus/help.hpp"
#include "game/match.hpp"
#include "game/search.hpp"
#include "menus/settings.hpp"
#include "game/souls.hpp"


namespace story {

void MovieName(char (&cName)[32], const char *pszMovie, int i) { std::snprintf(cName, sizeof cName, "%s_%03d", pszMovie, i); }


namespace {

constexpr float GLASS_READY = 0.625f;  // the glasses' labels (and the pick) after they are put down, as in the match

// ---- Songs (DA_GameLevel_01 to _05) -------------------------------------------------------------------------------

// SearchBGM, the battle stems' names and the alcohol where -2 and -4 begin (BattleBGMByAlcohol).
struct LevelMusic {
    const char *m_pszSearch, *m_ppszBattle[3];
    int m_iSecond, m_iThird;
};
constexpr LevelMusic MUSIC[5] = {
    {"bgm070", {"bgm020-1", "bgm020-2", "bgm020-4"}, 7, 14},
    {"bgm080", {"bgm030-1", "bgm030-2", "bgm030-4"}, 14, 27},
    {"bgm090", {"bgm040-1", "bgm040-2", "bgm040-4"}, 21, 41},
    {"bgm100", {"bgm050-1", "bgm050-2", "bgm050-4"}, 27, 54},
    {"bgm140", {"bgm060_1", "bgm060_2", "bgm060_4"}, 28, 55},
};

// ---- The endings (EndingCall; the thumbnails; WB_Ending's layouts) ---------------------------------------------------

constexpr Ending ENDINGS[11] = {
    {1, "T_ENDING_000", "END_HEADING_BAD", "END_000", "END_000_VOICE", false, 1, 0.5f, 0.5f, 1},
    {2, "", "END_HEADING_BAD", "END_010", "END_010_VOICE", false, 1, 0.5f, 0.5f, 1},  // no picture on the XBox: its words over black
    {3, "T_ENDING_020", "END_HEADING_TRUE_Q", "END_020", "END_020_VOICE", false, 1, 0.5f, 0.5f, 1},
    {4, "T_ENDING_030", "END_HEADING_BAD", "END_030", "END_030_VOICE", false, 1, 0.5f, 0.5f, 1},
    {5, "T_ENDING_040", "END_HEADING_BAD", "END_040", "END_040_VOICE", false, 1, 0.5f, 0.5f, 1},
    {6, "T_ENDING_050", "END_HEADING_BAD", "END_050", "END_050_VOICE", false, 1, 0.5f, 0.5f, 2},
    {7, "T_ENDING_060", "END_HEADING_BAD", "END_060", "END_060_VOICE", false, 1, 0.5f, 0.5f, 1},
    {8, "T_ENDING_070", "END_HEADING_BAD", "END_070", "END_070_VOICE", false, 1, 0.5f, 0.5f, 1},
    {9, "T_ENDING_080", "END_HEADING_TRUE", "END_080", "END_080_VOICE", false, 1, 0.5f, 0.5f, 1},
    {10, "T_ENDING_090", "END_HEADING_HAPPY", "END_090", "END_090_VOICE", true, 1.55f, 0.458f, 0.425f, 0},
    {11, "T_ENDING_100", "END_HEADING_HAPPY", "END_100", "END_100_VOICE", true, 1, 0.5f, 0.5f, 0},
};

// ---- The scenes: steps ------------------------------------------------------------------------------------------------

enum class Op {
    LINE,      // a: her line (its voice the same name; i 1: @DialogueNoVoice), A to go on
    CHOICE,    // keys: the buttons; sets choice
    LABEL,     // j
    JUMP,      // j
    IFC,       // choice == i: jump to label j
    IFG,       // glass == i: jump to label j
    SAVE,      // glass = choice
    IFFRAG,    // the third key item held: jump to j
    IFESC,     // the three DA_Soul_Unique_Ice all held: jump to j
    FADE,      // the black to i (1 black, 0 clear) over t, waits
    WAIT,      // t
    NEXT,      // A (the panel stays)
    MUSIC,     // a, fading in over t
    STOP,      // the BGM out over t
    VOLUME,    // the BGM's volume i / 10 over t
    SOUND,     // a
    PANEL,     // a ("" none)
    MOVIE,     // a: @PlayMovie, i pictures looping in the comic's frame, t of them a second (0: MOVIE_FPS)
    FILM,      // a: a film (movies/a_w.mpg), keys[0] its sound; i: FILM_LOOP, FILM_HELD, FILM_WHOLE; null: gone. Waits for its first picture
    FILM_END,  // waits for its last one
    SEAT,      // i: on the stool (Femme drawn) or not
    ACHIEVE,   // i
    KEYS,      // KeyItemsReturnedOnWin
    TO_STAND,  // the scene is over: on their feet at the stool
    TO_MATCH,  // ... the match of the level (i 0: the same one) starts
    TO_LEVEL,  // ... the level i begins
    TO_ENDMATCH,  // ... the match's end (EndMatch)
    TO_ENDING, // ... the ending i
    TO_GROWTH, // ... the growth screen of the ending i, whose own was shown before
    TO_DRINK,  // ... One Drink, One Chat
    TO_EXPLORE,  // ... the player walks on where they were
    CALL,      // a: @ShowDeathCall, a name in red over the black (null: gone)
    MEMO,      // a: a note's dialog (a_TITLE, a_TEXT) over the black, A to close
    ITEM,      // a: an item panel (a_00, a_01) with the picture of the panel step in it, A to close
    PAINT,     // i: the painting i seen (bit), its tip j
    IFEND,     // the ending i reached before: jump to j
    AREA,      // i: SetPlayerInFamRoom (1, 0): main loads the area, behind the black
    SET_ROOM,  // i: SetFamInRoom
    NIGHT,     // RecordOneNight
    LUST,      // @MarkTipAcquired LustSoul
    CLEAR,     // her line off the screen
    COMIC,     // i: @StartComic (1), @StartComicNoSkip (2), @EndComic (0); it begins black inside
    BLACK,     // the black inside the frame to i over t; j: without waiting
    POS,       // @SetComicDialoguePosition Y = t percent (0: back to the top)
    BAND,      // @ShowComicImageOverlay MessageObi (i 1), gone (0)
    MOVE,      // @MoveComicImage: i and j tenths of a percent, t times the size (the next panel resets it)
    WHITE,     // @WhiteOut / @HideWhiteOut: to i over t
    NOISE,     // @ShowNoise (i 1), @HideNoise over t (0)
    VIEW,      // @SetCameraOffset: the camera to the View i over t
    GLASSES,   // two glasses put on the counter (i 1), gone (0); the next choice is made with them
    SWALLOW,   // @PlaySearchFamAnim DA_FamAnim_Drink_A_Key (i 1), its first frame held t seconds; gone (0)
};

struct Step {
    Op m_Op;
    const char *m_pszA = nullptr;
    float m_flT = 0;
    int m_iI = 0, m_iJ = 0;
    std::vector<const char *> m_Keys = {};
};

std::vector<Step> g_Script;

constexpr float MOVIE_FPS = 12;  // tools/make_paintings.py
constexpr float LUST_FPS = 8;    // PF_GHOST_A_01_SpecialTrick_070: each drawing held 3 of 24 a second

void Add(Op op, const char *a = nullptr, float t = 0, int i = 0, int j = 0) { g_Script.push_back({op, a, t, i, j, {}}); }
void Line(const char *pszKey) { Add(Op::LINE, pszKey); }
void SilentLine(const char *pszKey) { Add(Op::LINE, pszKey, 0, 1); }
void Fade(float flSeconds, int iTo) { Add(Op::FADE, nullptr, flSeconds, iTo); }
void Choice(std::vector<const char *> keys) { g_Script.push_back({Op::CHOICE, nullptr, 0, 0, 0, std::move(keys)}); }
void Seat(int iOn) { Add(Op::SEAT, nullptr, 0, iOn); }
void SeatInMatch(View view) { Seat(1); Add(Op::VIEW, nullptr, 0, view); }  // the scenes the match plays itself on the PC
void Wait(float flSeconds) { Add(Op::WAIT, nullptr, flSeconds); }
void Music(const char *pszName, float flFadeIn = 0) { Add(Op::MUSIC, pszName, flFadeIn); }
void Panel(const char *pszName) { Add(Op::PANEL, pszName); }
void Label(int iId) { Add(Op::LABEL, nullptr, 0, 0, iId); }
void Jump(int iId) { Add(Op::JUMP, nullptr, 0, 0, iId); }
void IfChoice(int i, int iId) { Add(Op::IFC, nullptr, 0, i, iId); }
void IfEnding(int iNumber, int iId) { Add(Op::IFEND, nullptr, 0, iNumber, iId); }

// The comic's shared scripts (CS_Comic_*). Between its Enter and its Exit the bar is never seen: the fades are inside the frame.
void Black(float flSeconds, int iTo, bool bWait = true) { Add(Op::BLACK, nullptr, flSeconds, iTo, bWait ? 0 : 1); }
void Clear() { Add(Op::CLEAR); }
void LinePlace(float flPercent) { Add(Op::POS, nullptr, flPercent); }
void Enter()  // CS_Comic_Enter
{
    Fade(0.3f, 1);
    Clear();
    Wait(1.0f);
}
void ComicStart(bool bSkip = true) { Add(Op::COMIC, nullptr, 0, static_cast<int>(bSkip ? ComicFrame::WITH_SKIP : ComicFrame::WITHOUT_SKIP)); }
enum FilmKind { FILM_ONCE = 0, FILM_LOOP = 1, FILM_HELD = 2, FILM_WHOLE = 4 };
void Film(const char *pszName, const char *pszSound = nullptr, int iKind = FILM_ONCE) { g_Script.push_back({Op::FILM, pszName, 0, iKind, 0, {pszSound}}); }
void ImageOut()
{
    Black(0.3f, 1);
    Clear();
    Wait(0.3f);
}
void ImageIn() { Black(0.3f, 0, false); }
void Show(const char *pszPanel, const char *pszSound = nullptr)
{
    ImageOut();
    Panel(pszPanel);
    if (pszSound != nullptr)
        Add(Op::SOUND, pszSound);
    ImageIn();
}
void ComicExit(bool bToSetup = false)  // CS_Comic_Exit, _ExitToSetup
{
    Clear();
    Add(Op::COMIC, nullptr, 0, 0);
    Wait(bToSetup ? COMIC_OUT : COMIC_OUT + 1.0f);
}

// The end of a script with an ending: its flags, the screen.
void End(int iNumber)
{
    Add(Op::ACHIEVE, nullptr, 0, iNumber);
    Add(Op::TO_ENDING, nullptr, 0, iNumber);
}

// The player sits (CS_Serach_ConfirmFinishSearch: SitDown, @FadeOut 0.2, the seat) and the screen comes in.
void SitDown()
{
    Fade(0.2f, 1);
    Add(Op::SOUND, "SitDown");
    Seat(1);
    Wait(0.2f);
}

// ---- CS_EVENT_END02_00 (and END03_00): the door ------------------------------------------------------------------------

enum Labels { L_CONTINUE = 1, L_DOOR, L_CLOSE, L_EXPLORE, L_DRINK, L_END08, L_END03, L_FATE, L_SPIRYTUS, L_220, L_AFTER, L_REFUSE = 14, L_SKIP = 20, L_READY = 40, L_WAIT, L_BACK };

void BuildDoor()
{
    Add(Op::STOP, nullptr, 1.0f);
    Line("EVE_120_040");
    Music("bgm160", 1.0f);
    Enter();
    Seat(0);
    ComicStart();
    Panel("T_EVENT_010_050");
    ImageIn();
    Wait(0.5f);
    Add(Op::SOUND, "UnlockBarDoor");
    Wait(1.2f);
    Show("T_EVENT_030_000", "OpenBarDoor_Entrance");
    Wait(1.0f);
    Show("T_EVENT_030_005");
    Wait(1.0f);
    Line("EVE_END02_000");
    Add(Op::IFESC, nullptr, 0, 0, L_END03);
    Black(0.3f, 1);
    Clear();
    Wait(1.0f);
    Panel("T_EVENT_030_010");
    ImageIn();
    Line("EVE_END02_010");
    Line("EVE_END02_020");
    Show("T_EVENT_030_020");
    Line("EVE_END02_030");
    Line("EVE_END02_040");
    Add(Op::SOUND, "CloseBarDoor");
    Black(0.3f, 1);
    Clear();
    Wait(2.6f);
    Film("corridor", "Footstep_Outside", FILM_LOOP);
    Black(1.0f, 0);
    Wait(2.0f);
    Black(1.0f, 1);
    Wait(1.0f);
    Film("title", nullptr, FILM_LOOP);
    Black(1.0f, 0);
    Wait(2.0f);
    Black(0.3f, 1);
    Wait(0.2f);
    Add(Op::SOUND, "PaperPuke");
    Wait(0.8f);
    Film("paper");
    ImageIn();
    Wait(3.3f);
    for (const char *pszPanel : {"T_EVENT_030_040", "T_EVENT_030_050", "T_EVENT_030_060"}) {
        ImageOut();
        Panel(pszPanel);
        Add(Op::MOVE, nullptr, 0.9f, 28, -191);
        Add(Op::SOUND, "YourMemoOpen");
        ImageIn();
        if (std::strcmp(pszPanel, "T_EVENT_030_060") != 0)
            Add(Op::NEXT);
    }
    LinePlace(70);
    Line("EVE_END02_045");
    Black(1.0f, 1);
    ComicExit();
    Wait(1.0f);  // (the staff roll is not made)
    Add(Op::VOLUME, nullptr, 0, 0);
    ComicStart();
    ImageIn();
    LinePlace(47.7f);
    Wait(0.5f);
    Line("EVE_END02_050");
    Line("EVE_END02_060");
    Line("EVE_END02_070");
    ComicExit();
    End(3);
    // END03: the three DA_Soul_Unique_Ice all held.
    Label(L_END03);
    Show("T_EVENT_030_020");
    Line("EVE_END03_000");
    Line("EVE_END03_010");
    Black(0.3f, 1);
    Clear();
    Wait(0.35f);
    Add(Op::SOUND, "KeyPuke");
    Wait(0.25f);
    Film("souls");
    ImageIn();
    Wait(1.9f);
    Add(Op::NEXT);
    Black(0.3f, 1);
    Wait(0.6f);
    Film("corridor", nullptr, FILM_HELD);
    ImageIn();
    LinePlace(47.7f);
    Line("EVE_END03_020");
    Black(0.3f, 1);
    Clear();
    Wait(1.0f);
    LinePlace(0);
    Panel("T_EVENT_030_020");
    ImageIn();
    Line("EVE_END03_030");
    Line("EVE_END03_040");
    Line("EVE_END03_050");
    Line("EVE_END03_060");
    Black(0.3f, 1);
    Clear();
    Wait(0.6f);
    Music("bgm200", 1.0f);
    Film("memories", "T_PRERENDER_PUKEY_CORRIDO");  // it ends on black
    Black(0, 0);
    Wait(1.9f);
    Line("EVE_END04_010");
    Line("EVE_END04_020");
    ComicExit();
    End(4);
}

// ---- CS_EVENT_END08_00 -------------------------------------------------------------------------------------------------

void BuildEnd08()
{
    Music("bgm200", 1.0f);
    Fade(0.3f, 1);
    Wait(1.0f);
    Add(Op::SOUND, "me004");
    Add(Op::SOUND, "Playerlimit");
    Wait(2.5f);
    Seat(0);
    ComicStart();
    Panel("T_EVENT_020_010");
    ImageIn();
    Line("EVE_END08_000");
    Line("EVE_END08_010");
    Show("T_EVENT_020_020");
    Line("EVE_END08_020");
    Line("EVE_END08_030");
    Line("EVE_END08_040");
    Line("EVE_END08_050");
    ComicExit();
    End(8);
}

// ---- CS_EVENT_200_00 and _220_00 ------------------------------------------------------------------------------------------

void BuildClose()
{
    Add(Op::STOP, nullptr, 1.0f);
    Line("EVE_120_050");
    Music("bgm200", 1.0f);
    Line("EVE_120_060");
    // CS_EVENT_200_00
    for (const char *pszKey : {"EVE_200_000", "EVE_200_010", "EVE_200_020", "EVE_200_030", "EVE_200_040", "EVE_200_050", "EVE_200_060"})
        Line(pszKey);
    Add(Op::VOLUME, nullptr, 0.3f, 0);
    Fade(0.3f, 1);
    Clear();
    Add(Op::STOP, nullptr, 0);
    Seat(0);
    Wait(0.7f);
    Film("pukey", "T_PRERENDER_PUKEY", FILM_WHOLE);
    Fade(0.3f, 0);
    Add(Op::FILM_END);
    Fade(0, 1);
    ComicStart();
    Film("painful", "T_PRERENDER_PAINFUL", FILM_LOOP);
    ImageIn();
    Wait(0.3f);
    LinePlace(47.7f);
    Line("EVE_200_080");
    Line("EVE_200_090");
    Line("EVE_200_100");
    Black(0.3f, 1);
    Clear();
    Film(nullptr);
    Black(0, 0);
    Wait(0.8f);
    Add(Op::BAND, nullptr, 0, 1);
    Wait(0.3f);
    SilentLine("EVE_200_110");
    Add(Op::IFFRAG, nullptr, 0, 0, L_220);
    ComicExit(true);
    Jump(L_END08);
    // CS_EVENT_220_00.
    Label(L_220);
    Clear();
    Wait(1.0f);
    Music("bgm190", 0.5f);
    Add(Op::VOLUME, nullptr, 0, 10);
    SilentLine("EVE_220_000_00");  // (the PC has no recording of these three)
    SilentLine("EVE_220_000_01");
    SilentLine("EVE_220_000_02");
    Black(1.0f, 1);
    Clear();
    Add(Op::BAND);
    Black(0, 0);
    Choice({"EVE_220_CHOICE_CONTINUE", "EVE_220_CHOICE_END08"});
    IfChoice(1, L_REFUSE);
    ComicExit(true);
    Seat(1);
    Wait(0.15f);
    Fade(0.3f, 0);
    Line("EVE_220_000");
    Line("EVE_220_010");
    Line("EVE_220_020");
    Choice({"EVE_220_025", "EVE_220_035"});
    IfChoice(1, L_AFTER);
    Line("EVE_220_030");
    Jump(L_AFTER + 1);
    Label(L_AFTER);
    Line("EVE_220_040");
    Label(L_AFTER + 1);
    Line("EVE_220_050");
    Line("EVE_220_060");
    Add(Op::VOLUME, nullptr, 0.3f, 0);
    Fade(0.3f, 1);
    Add(Op::TO_LEVEL, nullptr, 0, 4);
    Label(L_REFUSE);
    Add(Op::VOLUME, nullptr, 0.3f, 0);
    ComicExit(true);
    Label(L_END08);
    BuildEnd08();
}

// ---- CS_EVENT_120_00 -----------------------------------------------------------------------------------------------------

void BuildTalk120(const Search &search)
{
    SitDown();
    Music("bgm180");
    Fade(0.5f, 0);
    bool bDoor = search.m_bHasEscape ? !ReachedThisRun(search, 4) : !ReachedThisRun(search, 3);
    bool bHell = search.m_bHasFragment || (Achieved(search, 3) && !ReachedThisRun(search, 8));
    static const char *const NEXT_LINES[10] = {"BAR_F_NEXTBATTLE_PHASE000_000", "BAR_F_NEXTBATTLE_PHASE000_010", "BAR_F_NEXTBATTLE_PHASE000_020",
                                               "BAR_F_NEXTBATTLE_PHASE000_030", "BAR_F_NEXTBATTLE_PHASE000_040", "BAR_F_NEXTBATTLE_PHASE000_050",
                                               "BAR_F_NEXTBATTLE_PHASE000_060", "BAR_F_NEXTBATTLE_PHASE000_070", "BAR_F_NEXTBATTLE_PHASE000_080",
                                               "BAR_F_NEXTBATTLE_PHASE000_090"};
    if (bDoor) {
        Line("EVE_120_000");
        Line("EVE_120_010");
        Line("EVE_120_020");
    } else if (bHell) {
        Line("EVE_120_000");
    } else {
        Line(NEXT_LINES[SDL_GetTicks() % 10]);
    }
    std::vector<const char *> keys = {"EVE_120_CHOICE_CONTINUE"};
    std::vector<int> labels = {L_CONTINUE};
    if (bDoor) {
        keys.push_back("EVE_120_CHOICE_DOOR");
        labels.push_back(L_DOOR);
    }
    if (bHell) {
        keys.push_back("EVE_120_CHOICE_CLOSE");
        labels.push_back(L_CLOSE);
    }
    keys.push_back("SYS_05BTN_CHO_010");
    labels.push_back(L_EXPLORE);
    if (!search.m_bBarDrinkUsed) {
        keys.push_back("SYS_05BTN_CHO_020");
        labels.push_back(L_DRINK);
    }
    Choice(keys);
    for (size_t k = 0; k < labels.size(); k++)
        IfChoice(static_cast<int>(k), labels[k]);
    Label(L_CONTINUE);
    Line("EVE_120_030");
    Fade(0.3f, 1);
    Add(Op::TO_MATCH, nullptr, 0, 0);
    Label(L_DOOR);
    BuildDoor();
    Label(L_CLOSE);
    BuildClose();
    Label(L_EXPLORE);
    Fade(0.2f, 1);
    Music(MUSIC[std::clamp(search.m_iLevel, 1, 5) - 1].m_pszSearch, 1.0f);
    Add(Op::TO_STAND);
    Label(L_DRINK);
    Music(MUSIC[std::clamp(search.m_iLevel, 1, 5) - 1].m_pszSearch, 1.0f);
    Fade(0.2f, 1);
    Add(Op::TO_DRINK);
}

// ---- The others -------------------------------------------------------------------------------------------------------------

void BuildGoldKey(const Search &)
{
    // CS_EVENT_050_00.
    Fade(0.5f, 1);
    Seat(1);
    Wait(0.2f);
    Music("bgm150_2");
    Fade(0.5f, 0);
    Line("EVE_050_000");
    Line("EVE_050_010");
    Choice({"EVE_050_013", "EVE_050_015"});
    Line("EVE_050_020");
    Line("EVE_050_030");
    Fade(0.5f, 1);
    Music("bgm080", 1.0f);
    Add(Op::TO_STAND);
}

void BuildGoldStool()
{
    // CS_EVENT_070_00, "fight": CS_EVENT_060_01 (the camera further back for it), then her answer.
    Line("EVE_060_010");
    Line("EVE_060_020");
    Clear();
    Fade(0.2f, 1);
    Add(Op::SWALLOW, nullptr, 1.2f, 1);
    Fade(0.5f, 0);
    Wait(3.3f);
    Fade(0.2f, 1);
    Add(Op::SWALLOW);
    Wait(0.2f);
    Fade(0.5f, 0);
    Line("EVE_060_050");
    Line("EVE_070_000");
    Line("EVE_040_010");
    Add(Op::STOP, nullptr, 1.0f);
    Fade(1.0f, 1);
    Add(Op::TO_LEVEL, nullptr, 0, 3);
}

// FamRetreatOnWin after a scene of the win (the match says it itself otherwise): EVE_080_000, the screen black before and after.
void BuildRetreatLine(const Search &search)
{
    if (!search.m_bFamInRoom)
        return;
    Wait(0.5f);
    Fade(0.5f, 0);
    Line("EVE_080_000");
    Fade(0.5f, 1);
}

void BuildLevelStart()
{
    // CS_EVENT_040_01 / _070_01 / _220_01 play in the match itself (battle.cpp's OPENING_2 to _4): her maximum counts up on its board.
    Add(Op::TO_MATCH, nullptr, 0, 1);
}

void BuildLevel3Won(const Search &search)
{
    // CS_EVENT_110_01 (CS_EVENT_110_00 is the match's WIN_KEYS).
    SeatInMatch(VIEW_CLOSE);
    Add(Op::KEYS);
    Wait(0.1f);
    Fade(0.2f, 0);
    Line("EVE_110_020");
    Line("EVE_110_030");
    Line("EVE_110_040");
    Fade(0.5f, 1);
    BuildRetreatLine(search);
    Add(Op::TO_ENDMATCH);
}

void BuildLevel4Won()
{
    // CS_EVENT_230_00 from its black on (its start is the match's WIN_LAST): two glasses to choose from,
    // then END09 or END10. (The board, up on the PC until the glasses come, is not shown.)
    SeatInMatch(VIEW_MATCH);
    Music("bgm190", 2.0f);  // (the match began it under the fade out: it goes on)
    Wait(1.5f);
    Fade(0.5f, 0);
    for (const char *pszKey : {"EVE_230_030", "EVE_230_040", "EVE_230_050", "EVE_240_000", "EVE_240_010", "EVE_240_020", "EVE_240_030", "EVE_240_040",
                            "EVE_240_050", "EVE_240_060", "EVE_240_070"})
        Line(pszKey);
    Label(L_FATE);
    Clear();
    Panel("fateglass");
    Add(Op::VIEW, nullptr, 0.5f, VIEW_GLASSES);
    Add(Op::GLASSES, nullptr, 0, 1);
    Choice({"EVE_240_CHOICE_CLOSE", "EVE_240_CHOICE_CONTINUE"});
    Add(Op::SAVE);
    Add(Op::VIEW, nullptr, 0.5f, VIEW_MATCH);
    Line("EVE_240_080");
    Choice({"EVE_240_CHOICE_YES", "EVE_240_CHOICE_NO"});
    IfChoice(1, L_FATE);
    Add(Op::IFG, nullptr, 0, 1, L_SPIRYTUS);
    // The first glass: END09.
    Music("bgm160", 1.0f);
    Clear();
    Wait(0.8f);
    Add(Op::SOUND, "Trick_Breakthrough_Shatter");
    Add(Op::GLASSES);
    Panel("");
    Wait(1.2f);
    Add(Op::SOUND, "EVE_240_SE_KEYGLOW");
    Wait(1.0f);
    Add(Op::NEXT);
    Add(Op::SOUND, "SealFemme");
    Add(Op::WHITE, nullptr, 1.5f, 1);
    Add(Op::NEXT);
    Add(Op::NOISE, nullptr, 0, 1);
    Add(Op::SOUND, "EVE_END09_SE_NOISE");
    Add(Op::NEXT);
    Fade(0, 1);
    Seat(0);
    ComicStart();
    Panel("T_EVENT_050_030");
    Black(0, 0);
    Add(Op::WHITE);
    Add(Op::NOISE, nullptr, 0.2f, 0);
    Add(Op::SOUND, "EVE_END09_SE_KEY1");
    Add(Op::NEXT);
    Show("T_EVENT_050_040", "EVE_END09_SE_KEY2");
    Add(Op::NEXT);
    Show("T_EVENT_050_060", "EVE_END09_SE_KEY3");
    Add(Op::NEXT);
    Show("T_EVENT_050_070");
    Line("EVE_END09_000");
    Clear();
    Add(Op::NOISE, nullptr, 0, 1);
    Add(Op::SOUND, "EVE_END09_SE_NOISE");
    Add(Op::NEXT);
    Panel("T_EVENT_050_080");
    Add(Op::NOISE, nullptr, 0.2f, 0);
    Line("EVE_END09_010");
    ComicExit();
    End(9);
    // The second: END10.
    Label(L_SPIRYTUS);
    Line("EVE_END10_000");
    Music("bgm170", 1.0f);
    Fade(0.3f, 1);
    Clear();
    Add(Op::GLASSES);
    Panel("");
    Seat(0);
    Wait(1.1f);
    ComicStart();
    Black(0, 0);
    Wait(0.5f);
    Add(Op::BAND, nullptr, 0, 1);
    Wait(0.3f);
    LinePlace(47.7f);
    for (const char *pszKey : {"EVE_END10_001", "EVE_END10_002", "EVE_END10_003", "EVE_END10_004"})
        SilentLine(pszKey);
    Black(0.3f, 1);
    Clear();
    Wait(1.1f);
    Add(Op::BAND);
    Panel("T_EVENT_060_020");
    LinePlace(0);
    ImageIn();
    Add(Op::NEXT);
    Show("T_EVENT_060_010");
    Add(Op::NEXT);
    Show("T_EVENT_060_030");
    Add(Op::NEXT);
    Show("");
    LinePlace(47.7f);
    Line("EVE_END10_010");
    ComicExit();
    Add(Op::VOLUME, nullptr, 1.0f, 0);  // (the staff roll with bgm210 is not made)
    ComicStart(false);
    Black(0, 0);
    LinePlace(47.7f);
    Wait(1.0f);
    Line("EPILOGUE_000_000");
    Line("EPILOGUE_000_010");
    Line("EPILOGUE_000_020");
    ImageOut();
    LinePlace(0);
    Panel("T_EVENT_060_040");
    ImageIn();
    Add(Op::NEXT);
    ComicExit();
    End(10);
}

// ---- The ends of the PC's search scripts: END05, END06, END07, CS_EVENT_GoddessFragment_00, the back room -------------------------

// CS_EVENT_END05_00 (CS_Search_DoorToBar's TripDeath). The black, the red call,
// two lines, END_040. Its film comes first (lose::RunFall, in main), so the scene begins black.
void BuildTrip()
{
    Add(Op::STOP, nullptr, 0.0f);
    Add(Op::SOUND, "Blackout");
    Add(Op::CALL, "END_040");
    Wait(1.5f);
    Add(Op::NEXT);  // @Wait 1.5, @WaitNext
    Add(Op::CALL, nullptr);
    Music("bgm200", 1.0f);
    Wait(1.0f);
    Line("EVE_END05_000");
    Line("EVE_END05_010");
    End(5);
}

// CS_EVENT_END06_00 (TrickOveruse). The PC's drunk effect, the shake and the comic are not made.
void BuildSelfPollution()
{
    Add(Op::STOP, nullptr, 0.0f);
    Fade(0.3f, 1);
    Add(Op::SOUND, "Trick_IcePick");
    Add(Op::SOUND, "Playerlimit");
    Wait(2.0f);
    Music("bgm200", 1.0f);
    Line("EVE_END06_000");
    Line("EVE_END06_010");
    End(6);
}

// The three paintings (CS_Search_Painting_*): a looping movie (tools/make_paintings.py), its lines without voice, the tip. level: 0 FamRoom, 1 Toilet, 2 Bar.
void BuildPaintingLines(int iLevel)
{
    static const int COUNT[3] = {9, 10, 7};
    static const char *const LINES[3][10] = {
        {"PAST_000_000", "PAST_000_010", "PAST_000_020", "PAST_000_030", "PAST_000_040", "PAST_000_050", "PAST_000_060", "PAST_000_070", "PAST_000_080", nullptr},
        {"PAST_010_000", "PAST_010_010", "PAST_010_020", "PAST_010_030", "PAST_010_040", "PAST_010_050", "PAST_010_060", "PAST_010_070", "PAST_010_080", "PAST_010_090"},
        {"PAST_020_000", "PAST_020_010", "PAST_020_020", "PAST_020_030", "PAST_020_040", "PAST_020_050", "PAST_020_060", nullptr, nullptr, nullptr}};
    static const char *const MEMOS[3] = {"SYS_DIALOGUE_FEMMEART_01", "SYS_DIALOGUE_FEMMEART_02", "SYS_DIALOGUE_FEMMEART_03"};
    static const int TIPS[3] = {8, 11, 14};  // the Notes' FEMMEART_01 to _03
    static const char *const MOVIES[3] = {"past0", "past1", "past2"};
    static const int PICTURES[3] = {72, 121, 121};
    if (iLevel != 1)  // (the search after a loss has this song already)
        Music("bgm160", 0.5f);
    Enter();
    ComicStart();
    Add(Op::MOVIE, MOVIES[iLevel], 0, PICTURES[iLevel]);
    LinePlace(47.7f);
    ImageIn();
    Wait(0.3f);
    for (int k = 0; k < COUNT[iLevel]; k++)
        SilentLine(LINES[iLevel][k]);
    ComicExit();
    if (iLevel != 1)  // the room's song, or the search's again
        Music(iLevel == 0 ? "bgm110" : SearchMusic(match::Level()), 0.5f);
    Fade(0.3f, 0);
    Add(Op::PAINT, nullptr, 0, 1 << iLevel, TIPS[iLevel]);
    // The tutorial note shows while the ending 060 is not reached (the first two) and before it (the third).
    // (In the challenge the paintings give no note and no ending.)
    bool bChallenge = match::Level() == match::CHALLENGE;
    if (!bChallenge) {
        IfEnding(7, L_SKIP + iLevel);
        Add(Op::MEMO, MEMOS[iLevel]);
        Label(L_SKIP + iLevel);
    }
    if (iLevel == 2 && !bChallenge) {
        IfEnding(7, L_SKIP + 3);
        // CS_EVENT_END07_01.
        Add(Op::STOP, nullptr, 0.3f);
        Fade(0.3f, 1);
        Wait(0.4f);
        Seat(1);
        Music("bgm200", 1.0f);
        Wait(0.15f);
        Fade(0.3f, 0);
        Line("EVE_END07_000");
        Line("EVE_END07_010");
        Line("EVE_END07_020");
        Fade(0.1f, 1);
        Clear();
        Wait(0.5f);
        ComicStart();  // the fourth movie, three seconds
        Wait(0.6f);
        Add(Op::MOVIE, "past3", 0, 48);
        ImageIn();
        Wait(3.0f);
        ImageOut();
        ComicExit();
        End(7);
        Label(L_SKIP + 3);
    }
}

void BuildPainting(const Search &search, int iLevel)
{
    BuildPaintingLines(iLevel);
    Add(Op::TO_EXPLORE);
    (void)search;
}

// CS_EVENT_090_00, _01 and _100_00. After the first two the player
// walks in the back room until they leave by its door (BuildRoomExit); the third goes to END_010.
void BuildNight(const Search &search)
{
    Add(Op::SOUND, "OpenFamDoor");
    Fade(0.3f, 1);
    Music("bgm110", 1.0f);
    Wait(0.8f);
    Add(Op::SOUND, "CloseFamDoor");
    Wait(0.5f);
    ComicStart();
    Panel("T_EVENT_040_010");
    ImageIn();
    Line("EVE_090_000");
    Line("EVE_090_010");
    Show("T_EVENT_040_020", "EVE_090_020_SE_1");
    Line("EVE_090_020");
    Black(0.3f, 1);  // (the line stays over the next picture)
    Wait(0.3f);
    Panel("T_EVENT_040_030");
    Add(Op::SOUND, "EVE_090_020_SE_2");
    ImageIn();
    Add(Op::NEXT);
    ImageOut();
    Panel("T_EVENT_040_040");
    Black(0.3f, 0);
    if (search.m_u8Nights + 1 >= 3 && !ReachedThisRun(search, 2)) {  // OneNightEnding
        Wait(2.0f);
        Black(0.3f, 1);
        Add(Op::SOUND, "EVE_090_030_SE_BLACK");
        Add(Op::NIGHT);
        Add(Op::STOP, nullptr, 1.5f);
        Wait(1.5f);
        Add(Op::SOUND, "Kiss");
        Wait(1.5f);
        Panel("T_EVENT_040_050");
        Add(Op::MOVE, nullptr, 1.277f, 62, 107);
        Music("bgm200", 0.0f);
        ImageIn();
        Wait(0.3f);
        for (const char *pszKey : {"EVE_100_000", "EVE_100_010", "EVE_100_020", "EVE_100_030"})
            Line(pszKey);
        ComicExit();
        End(2);
        return;
    }
    Wait(0.5f);
    Black(3.0f, 1);
    Add(Op::SOUND, "EVE_090_030_SE_BLACK");
    Wait(1.5f);
    Add(Op::SOUND, "Kiss");
    Wait(1.5f);
    if (!souls::Owned().m_bLustTip) {
        LinePlace(17);
        Add(Op::MOVIE, "lust", LUST_FPS, 8);
        Black(0.5f, 0);
        SilentLine("EVE_090_035");  // (the PC has no recording of it)
        Clear();
        Add(Op::LUST);
        Add(Op::MEMO, "SYS_MEMO_150");
        Black(0.5f, 1);
    }
    ComicExit(true);
    Add(Op::NIGHT);
    Add(Op::AREA, nullptr, 0, 1);
    Wait(1.0f);
    Fade(0.3f, 0);
    Wait(0.5f);
    Add(Op::MEMO, "SYS_MEMO_130");  // CS_Search_FamRoomMemo
    Add(Op::TO_EXPLORE);
}

// CS_Search_FamRoomExit, and CS_EVENT_090_01 at the bar.
void BuildRoomExit(const Search &search)
{
    Choice({"EVE_090_033", "EVE_090_036"});
    IfChoice(1, L_WAIT);
    Add(Op::SOUND, "OpenFamDoor");
    Fade(0.4f, 1);
    Add(Op::AREA, nullptr, 0, 0);
    Wait(0.3f);
    Add(Op::SOUND, "CloseFamDoor");
    Add(Op::STOP, nullptr, 1.0f);
    Add(Op::SET_ROOM, nullptr, 0, 0);
    Seat(1);
    Wait(0.5f);
    Music(SearchMusic(search.m_iLevel), 1.0f);
    Fade(0.5f, 0);
    Line("EVE_090_040");
    Line("EVE_090_050");
    Line("EVE_090_060");
    Fade(0.3f, 1);
    Add(Op::TO_STAND);
    Label(L_WAIT);
    Add(Op::TO_EXPLORE);
}

// CS_Search_FamRoomDoor with bFamInRoom (BAR_F_NEXTBATTLE_PHASE000_110): her voice through the door, the player where they are and she
// not on the screen; three answers.
void BuildRoomDoor(const Search &search)
{
    Line("BAR_F_NEXTBATTLE_PHASE000_110");
    Choice({"BAR_F_NEXTBATTLE_PHASE000_115", "BAR_F_NEXTBATTLE_PHASE000_125", "BAR_F_NEXTBATTLE_PHASE000_135"});
    IfChoice(0, L_READY);
    IfChoice(1, L_WAIT);
    BuildNight(search);
    Label(L_READY);
    Line("BAR_F_NEXTBATTLE_PHASE000_120");
    Fade(0.3f, 1);
    Add(Op::SET_ROOM, nullptr, 0, 0);
    Add(Op::TO_STAND);
    Label(L_WAIT);
    Line("BAR_F_NEXTBATTLE_PHASE000_130");
    Add(Op::TO_EXPLORE);
}

// ---- 99 Showdowns in Hell (level 5) ---------------------------------------------------------------------------------------------------

// CS_EVENT_CHALLENGE_100_00 after WIN_HELL (battle.cpp), its black: her words, END_100 (the title
// button only).
void BuildChallengeEnd()
{
    Seat(1);
    Wait(1.0f);
    Fade(0.3f, 0);
    Wait(0.5f);
    Add(Op::VOLUME, nullptr, 0.5f, 10);
    Music("bgm170", 0.5f);
    Line("EVE_CHALLENGE_100_000");
    Line("EVE_CHALLENGE_100_010");
    Line("EVE_CHALLENGE_100_020");
    Add(Op::VOLUME, nullptr, 1.0f, 3);
    Fade(1.0f, 1);
    Clear();
    Seat(0);
    End(11);
}

// ... and after the ending's screen, without music: what follows it, then the song again under the growth screen.
void BuildChallengeEpilogue()
{
    ComicStart(false);
    Black(0, 0);
    LinePlace(47.7f);
    Wait(1.0f);
    Line("EPILOGUE_010_000");
    Line("EPILOGUE_010_010");
    ComicExit();
    Add(Op::VOLUME, nullptr, 1.0f, 10);
    Add(Op::TO_GROWTH, nullptr, 0, 11);
}

void StartScript(Search &search, Scene scene, int iLevel)
{
    g_Script.clear();
    switch (scene) {
    case Scene::LEVEL_START: BuildLevelStart(); break;
    case Scene::GOLD_KEY: BuildGoldKey(search); break;
    case Scene::GOLD_STOOL: BuildGoldStool(); break;
    case Scene::LEVEL3_WON: BuildLevel3Won(search); break;
    case Scene::TALK_120: BuildTalk120(search); break;
    case Scene::LEVEL4_WON: BuildLevel4Won(); break;
    case Scene::PAINTING: BuildPainting(search, iLevel); break;
    case Scene::TRIP: BuildTrip(); break;
    case Scene::SELF_POLLUTION: BuildSelfPollution(); break;
    case Scene::ROOM_DOOR: BuildRoomDoor(search); break;
    case Scene::ROOM_EXIT: BuildRoomExit(search); break;
    case Scene::CHALLENGE_END: BuildChallengeEnd(); break;
    case Scene::CHALLENGE_EPILOGUE: BuildChallengeEpilogue(); break;
    case Scene::NONE: break;
    }
}

int FindLabel(int iId)
{
    for (size_t k = 0; k < g_Script.size(); k++)
        if (g_Script[k].m_Op == Op::LABEL && g_Script[k].m_iJ == iId)
            return static_cast<int>(k);
    std::printf("story: no label %d\n", iId);
    return static_cast<int>(g_Script.size());
}

void SayLine(Search &search, const char *pszKey, bool bVoiced = true)
{
    if (search.m_Spoken.m_pszKey != nullptr)
        audio::StopSound(search.m_Spoken.m_pszKey);
    FaceFor(search, pszKey);
    search.m_Spoken = {.m_pszKey = pszKey, .m_flStartedAt = search.m_flSeconds, .m_flTyped = 1};  // the first character at once
    if (pszKey != nullptr && bVoiced)
        audio::PlaySound(pszKey);
}

void ClearLine(Search &search)
{
    if (search.m_Spoken.m_pszKey != nullptr)
        audio::StopSound(search.m_Spoken.m_pszKey);
    search.m_Spoken.m_pszKey = nullptr;
}

// The scene is over; the caller sets the state that follows.
void Finish(Search &search)
{
    ClearLine(search);
    search.m_Plot.m_Scene = Scene::NONE;
    search.m_Plot.m_Comic.m_Frame = ComicFrame::NONE;
    search.m_Plot.m_Skip.m_bRunning = search.m_Plot.m_Skip.m_bAsked = false;
    search.m_Plot.m_NoiseShownAt.reset();
    search.m_Plot.m_Swallow.m_bShown = false;
    search.m_Plot.m_flWhite = 0;
    search.m_Plot.m_Whitening.JumpTo(0);
    search.m_Plot.m_Panel.m_szName[0] = '\0';
    search.m_Plot.m_Movie = {};
    search.m_Plot.m_Choice.m_bOpen = false;
    search.m_Plot.m_bLineWaits = false;
}

} // namespace

// ---- Public ---------------------------------------------------------------------------------------------------------------

int g_iMood = 0;

const char *SearchMusic(int iLevel) { return MUSIC[std::clamp(iLevel == match::CHALLENGE && g_iMood != 0 ? g_iMood : iLevel, 1, 5) - 1].m_pszSearch; }

// CS_Search_FamTalk_Normal.
const char *TalkMusic(int iLevel)
{
    int iOf = iLevel == match::CHALLENGE && g_iMood != 0 ? g_iMood : iLevel;
    return iOf == match::CHALLENGE ? "bgm120" : iOf == 4 ? "bgm180" : "bgm150_2";
}

const char *BattleMusic(int iLevel, int iAlcohol)
{
    if (iLevel == match::CHALLENGE)  // GetBattleBGMGameLevelData
        iLevel = match::TableLevel() == 4 ? 4 : g_iMood != 0 ? g_iMood : iLevel;
    const LevelMusic &m = MUSIC[std::clamp(iLevel, 1, 5) - 1];
    return m.m_ppszBattle[iAlcohol >= m.m_iThird ? 2 : iAlcohol >= m.m_iSecond ? 1 : 0];
}

const Ending &EndingByNumber(int iNumber) { return ENDINGS[std::clamp(iNumber, 1, 11) - 1]; }

EndingLook LookOf(const Ending &ending, const EventPack &storyPack, const EventPack &eventPack)
{
    EndingLook look;
    look.m_pszPicture = ending.m_pszPicture;
    look.m_pszHeading = ending.m_pszHeading;
    look.m_pszName = ending.m_pszName;
    look.m_pszVoice = ending.m_pszVoice;
    look.m_bFull = ending.m_bFull;
    look.m_flZoom = ending.m_flZoom;
    look.m_flFocusX = ending.m_flFocusX;
    look.m_flFocusY = ending.m_flFocusY;
    look.m_pPictures = ending.m_iNumber == 1 ? &eventPack : &storyPack;
    return look;
}

bool Achieved(const Search &search, int iNumber) { return (search.m_u32Endings >> iNumber & 1) != 0; }
bool ReachedThisRun(const Search &search, int iNumber) { return (search.m_u32RunEndings >> iNumber & 1) != 0; }

void Begin(Search &search, Scene scene, int iLevel)
{
    Run &run = search.m_Plot;
    run = Run{};
    run.m_Scene = scene;
    run.m_iLevel = iLevel;
    // The scenes that start from the stool's spot with the bar on show begin clear; those from a black screen begin black.
    bool bBlack = scene == Scene::LEVEL_START || scene == Scene::LEVEL3_WON || scene == Scene::LEVEL4_WON ||
                 scene == Scene::CHALLENGE_END || scene == Scene::CHALLENGE_EPILOGUE || scene == Scene::TRIP;
    run.m_flFade = bBlack ? 1 : 0;
    run.m_Fading.JumpTo(run.m_flFade);
    run.m_bSeated = scene == Scene::GOLD_STOOL;
#ifndef STORY_TEST
    if (scene == Scene::TALK_120)
        search.m_bHasEscape = souls::AllCursed();  // HasEscapeSpecialSoul
#endif
    ClearLine(search);
    StartScript(search, scene, iLevel);
    search.m_State = SearchState::STORY;
    search.m_flSeconds = 0;
}

void StartLevel(Search &search, int iLevel)
{
    search.m_iLevel = iLevel;
    search.m_iRound = 1;
    search.m_iWins = 0;
    match::SetLevel(iLevel);
    if (iLevel == 3) {
        search.m_bHasKey = false;  // KeyItemsLostOnLevelStart (only DA_GameLevel_03 has any)
        search.m_bHasGold = false;
    }
    search.m_bLevelOpening = true;
    Begin(search, Scene::LEVEL_START, iLevel);
}

float Fade(const Search &search) { return search.m_Plot.m_flFade; }

bool UpdateFilm(Search &search)
{
    const Run &r = search.m_Plot;
    if (search.m_Film.m_pszName != nullptr && (search.m_State != SearchState::STORY || search.m_Film.m_pszName != r.m_Film.m_pszName)) {
        if (search.m_Film.m_pszSound != nullptr)
            audio::StopSound(search.m_Film.m_pszSound);
        CloseFilm(search);
    }
    if (search.m_State != SearchState::STORY || r.m_Film.m_pszName == nullptr)
        return false;
    if (!search.m_Film.m_bStarted) {
        search.m_Film.m_pszName = r.m_Film.m_pszName;
        search.m_Film.m_pszSound = r.m_Film.m_pszSound;
        skill::Prepare(search.m_Film.m_Clip, r.m_Film.m_pszName, true);
        if (search.m_Film.m_Clip.m_bFailed)
            search.m_Film.m_bStarted = search.m_Film.m_bEnded = true;
        if (!skill::Ready(search.m_Film.m_Clip))
            return true;
        search.m_Film.m_bStarted = true;
        search.m_Film.m_Picture.m_Texture = search.m_Film.m_Clip.m_Movie.m_uTexture;
        search.m_Film.m_Picture.m_iW = 1920;
        search.m_Film.m_Picture.m_iH = 1080;
        if (r.m_Film.m_bHeld)
            return true;
        skill::Start(search.m_Film.m_Clip);
        if (r.m_Film.m_pszSound != nullptr)
            audio::PlaySound(r.m_Film.m_pszSound);
        return true;
    }
    if (search.m_Film.m_Clip.m_bFailed || r.m_Film.m_bHeld || !skill::Advance(search.m_Film.m_Clip))
        return false;
    search.m_Film.m_bEnded = true;
    if (!r.m_Film.m_bLoops)
        return false;
    pukey::video::RewindMovie(search.m_Film.m_Clip.m_Movie);
    skill::Start(search.m_Film.m_Clip);
    if (r.m_Film.m_pszSound != nullptr)
        audio::PlaySound(r.m_Film.m_pszSound);
    return true;
}

void CloseFilm(Search &search)
{
    skill::Close(search.m_Film.m_Clip);
    search.m_Film.m_pszName = search.m_Film.m_pszSound = nullptr;
    search.m_Film.m_bStarted = search.m_Film.m_bEnded = false;
    search.m_Film.m_Picture = EventPicture{};
}

void Update(Search &search, const Presses &pressed, float flSeconds, bool &bStandUp)
{
    Run &r = search.m_Plot;
    Presses presses = pressed;
#ifdef SKIP_TEST
    // Test build: START four seconds into every scene that can be skipped, up to YES after two more, A after two more.
    static float s_flAsked = 0;
    float flBefore = s_flAsked;
    s_flAsked = r.m_Skip.m_bAsked ? s_flAsked + flSeconds : 0;
    presses.m_bStart = !r.m_Skip.m_bAsked && r.m_Comic.m_Frame == ComicFrame::WITH_SKIP && r.m_flClock - r.m_Comic.m_flOpenedAt > 4;
    presses.m_bUp = flBefore < 2 && s_flAsked >= 2;
    presses.m_bA = flBefore < 4 && s_flAsked >= 4;
#endif
    if (r.m_Skip.m_bAsked) {  // the scene holds while the question is up
        if (presses.m_bUp || presses.m_bDown) {
            r.m_Skip.m_Answer = r.m_Skip.m_Answer == YES ? NO : YES;
            audio::PlaySound("FocusButton");
        }
        if (presses.m_bB || presses.m_bA) {
            audio::PlaySound(presses.m_bB ? "CancelSelected" : "ClickButton");
            r.m_Skip.m_bAsked = false;
            if (!presses.m_bB && r.m_Skip.m_Answer == YES) {
                r.m_Skip.m_bRunning = true;
                r.m_bStepBegun = false;  // the step it stands on is passed over with the others
                r.m_Film = {};
                ClearLine(search);
                r.m_bLineWaits = false;
                r.m_LineTypedAt.reset();
            }
        }
        if (!r.m_Skip.m_bRunning)
            return;
    } else if (presses.m_bStart && r.m_Comic.m_Frame == ComicFrame::WITH_SKIP && !r.m_Comic.m_ClosedAt && !r.m_Choice.m_bOpen && !r.m_Skip.m_bRunning && r.m_flClock - r.m_Comic.m_flOpenedAt > COMIC_IN) {
        audio::PlaySound("ClickButton");
        r.m_Skip.m_bAsked = true;
        r.m_Skip.m_Answer = NO;
        return;
    }
    r.m_flClock += flSeconds;
    if (r.m_Movie.m_pszName != nullptr)
        MovieName(r.m_Panel.m_szName, r.m_Movie.m_pszName, static_cast<int>((r.m_flClock - r.m_Movie.m_flStartedAt) * r.m_Movie.m_flFramesPerSecond) % r.m_Movie.m_iPictures);
    r.m_flFade = r.m_Fading.Smoothed(r.m_flClock);
    r.m_flWhite = r.m_Whitening.Linear(r.m_flClock);
    if (r.m_Comic.m_Frame != ComicFrame::NONE && r.m_Comic.m_ClosedAt && r.m_flClock - *r.m_Comic.m_ClosedAt >= COMIC_OUT) {  // the frame has left: the black alone
        r.m_Comic.m_Frame = ComicFrame::NONE;
        r.m_Comic.m_ClosedAt.reset();
        r.m_Panel.m_szName[0] = '\0';
        r.m_Movie = {};
        r.m_Film = {};
        r.m_Comic.m_BandShownAt.reset();
        r.m_Comic.m_flLineY = 0;
    }
    if (r.m_Outcome != Outcome::NONE)
        return;  // main shows the ending
    bool a = presses.m_bA;
#if defined(STORY_TEST) || defined(HELL_TEST) || defined(TRIP_TEST)
    // Test build: A every 1.8 s, and each choice picked from STORY_PICKS (a digit per choice, 0 when it runs out; the
    // glasses' YES is always the first).
    static float s_flPress = 0;
    if ((s_flPress += flSeconds) > 1.8f) {
        s_flPress = 0;
        a = true;
    }
#endif
    for (int iGuard = 0; iGuard < 256; iGuard++) {
        if (r.m_iStep >= static_cast<int>(g_Script.size())) {
            Finish(search);
            search.m_State = SearchState::EXPLORE;
            return;
        }
        const Step &step = g_Script[static_cast<size_t>(r.m_iStep)];
        bool bAdvance = true;
        // A skipped comic: what it changes is still done, what it shows, says or waits for is not; a choice or a note ends the skipping.
        if (r.m_Skip.m_bRunning && ((step.m_Op == Op::COMIC && step.m_iI == 0) || step.m_Op == Op::CHOICE || step.m_Op == Op::MEMO))
            r.m_Skip.m_bRunning = false;
        if (r.m_Skip.m_bRunning && (step.m_Op == Op::LINE || step.m_Op == Op::SOUND || step.m_Op == Op::WAIT || step.m_Op == Op::NEXT || step.m_Op == Op::NOISE ||
                           step.m_Op == Op::FILM || step.m_Op == Op::FILM_END)) {
            r.m_iStep++;
            r.m_bStepBegun = false;
            continue;
        }
        if (!r.m_bStepBegun) {
            r.m_bStepBegun = true;
            r.m_flStepStartedAt = r.m_flClock;
            switch (step.m_Op) {
            case Op::LINE:
                SayLine(search, step.m_pszA, step.m_iI == 0);
                r.m_bLineWaits = true;
                break;
            case Op::COMIC:
                if (step.m_iI != 0) {
                    r.m_Comic.m_Frame = static_cast<ComicFrame>(step.m_iI);
                    r.m_Comic.m_flOpenedAt = r.m_flClock;
                    r.m_Comic.m_ClosedAt.reset();
                    r.m_Comic.m_Black.JumpTo(1);
                    r.m_Comic.m_flLineY = 0;
                    r.m_Comic.m_BandShownAt.reset();
                    r.m_Panel.m_szName[0] = '\0';
                    r.m_flFade = 1;  // the bar is black behind it, and stays so when it is over
                    r.m_Fading.JumpTo(1);
                } else {
                    ClearLine(search);
                    r.m_Comic.m_ClosedAt = r.m_flClock;
                }
                break;
            case Op::BLACK:
                r.m_Comic.m_Black = {.m_flFrom = r.m_Comic.m_Black.Smoothed(r.m_flClock), .m_flTo = static_cast<float>(step.m_iI), .m_flStartedAt = r.m_flClock, .m_flSeconds = r.m_Skip.m_bRunning ? 0 : step.m_flT};
                break;
            case Op::POS:
                r.m_Comic.m_flLineY = step.m_flT;
                break;
            case Op::BAND:
                r.m_Comic.m_BandShownAt.reset();
                if (step.m_iI != 0)
                    r.m_Comic.m_BandShownAt = r.m_flClock;
                break;
            case Op::MOVE:
                r.m_Panel.m_flMoveX = static_cast<float>(step.m_iI) / 10;
                r.m_Panel.m_flMoveY = static_cast<float>(step.m_iJ) / 10;
                r.m_Panel.m_flScale = step.m_flT;
                break;
            case Op::WHITE:
                r.m_Whitening = {.m_flFrom = r.m_flWhite, .m_flTo = static_cast<float>(step.m_iI), .m_flStartedAt = r.m_flClock, .m_flSeconds = step.m_flT};
                if (step.m_flT <= 0)
                    r.m_flWhite = r.m_Whitening.m_flTo;
                break;
            case Op::NOISE:
                if (step.m_iI != 0) {
                    r.m_NoiseShownAt = r.m_flClock;
                    r.m_NoiseHiddenAt.reset();
                } else {
                    r.m_NoiseHiddenAt = r.m_flClock;
                    audio::StopSound("EVE_END09_SE_NOISE");
                }
                break;
            case Op::VIEW:
                r.m_Camera.m_From = r.m_Camera.m_View;
                r.m_Camera.m_View = static_cast<View>(step.m_iI);
                r.m_Camera.m_flMovedAt = r.m_flClock;
                r.m_Camera.m_flMoveSeconds = step.m_flT;
                break;
            case Op::GLASSES:
                r.m_Glasses = {};
                if (step.m_iI != 0) {
                    r.m_Glasses.m_ShownAt = r.m_flClock;
                    audio::PlaySound("PutGlass");
                }
                break;
            case Op::SWALLOW:
                r.m_Swallow.m_bShown = step.m_iI != 0;
                break;
            case Op::CHOICE:
                r.m_Choice.m_bOpen = true;
                r.m_Choice.m_iFocused = 0;
                r.m_Choice.m_iCount = static_cast<int>(std::min<size_t>(step.m_Keys.size(), 6));
#ifdef STORY_TEST
                {
                    const char *pszPicks = STORY_PICKS;
                    int iDigit = r.m_Choice.m_iTestPicks < static_cast<int>(std::strlen(pszPicks)) ? pszPicks[r.m_Choice.m_iTestPicks] - '0' : 0;
                    r.m_Choice.m_iTestPicks++;
                    r.m_Choice.m_iFocused = std::strcmp(step.m_Keys[0], "EVE_240_CHOICE_YES") == 0 || r.m_Scene == Scene::ROOM_EXIT ? 0 : std::min(iDigit, r.m_Choice.m_iCount - 1);
                }
#endif
                for (int k = 0; k < r.m_Choice.m_iCount; k++)
                    r.m_Choice.m_ppszKeys[k] = step.m_Keys[static_cast<size_t>(k)];
                break;
            case Op::FADE:
                r.m_Fading = {.m_flFrom = r.m_flFade, .m_flTo = static_cast<float>(step.m_iI), .m_flStartedAt = r.m_flClock, .m_flSeconds = step.m_flT};
                if (step.m_iI == 1)
                    ClearLine(search);
                break;
            case Op::MUSIC:
                audio::SetMusicVolume(1.0f, 0.0f);
                audio::PlayMusic(step.m_pszA, step.m_flT, 1.0f);
                break;
            case Op::STOP:
                audio::StopMusic(step.m_flT);
                break;
            case Op::VOLUME:
                audio::SetMusicVolume(static_cast<float>(step.m_iI) / 10.0f, step.m_flT);
                break;
            case Op::SOUND:
                audio::PlaySound(step.m_pszA);
                break;
            case Op::FILM:
                r.m_Film.m_pszName = step.m_pszA;
                r.m_Film.m_pszSound = step.m_Keys[0];
                r.m_Film.m_bLoops = (step.m_iI & FILM_LOOP) != 0;
                r.m_Film.m_bHeld = (step.m_iI & FILM_HELD) != 0;
                r.m_Film.m_bWholeScreen = (step.m_iI & FILM_WHOLE) != 0;
                break;
            case Op::PANEL:
                r.m_Film = {};
                r.m_Movie = {};
                std::snprintf(r.m_Panel.m_szName, sizeof r.m_Panel.m_szName, "%s", step.m_pszA);
                r.m_Panel.m_flMoveX = r.m_Panel.m_flMoveY = 0;
                r.m_Panel.m_flScale = 1;
                break;
            case Op::MOVIE:
                r.m_Movie.m_pszName = step.m_pszA;
                r.m_Movie.m_iPictures = step.m_iI;
                r.m_Movie.m_flFramesPerSecond = step.m_flT > 0 ? step.m_flT : MOVIE_FPS;
                r.m_Movie.m_flStartedAt = r.m_flClock;
                MovieName(r.m_Panel.m_szName, r.m_Movie.m_pszName, 0);
                r.m_Panel.m_flMoveX = r.m_Panel.m_flMoveY = 0;
                r.m_Panel.m_flScale = 1;
                break;
            case Op::AREA:
                r.m_AreaAsked = step.m_iI;
                break;
            case Op::SEAT:
                r.m_bSeated = step.m_iI != 0;
                search.m_Face.m_iWanted = USUAL_FACE;  // (the scene's next line gives her its own)
                break;
            case Op::ACHIEVE:
                search.m_u32Endings |= 1u << step.m_iI;
                search.m_u32RunEndings |= 1u << step.m_iI;
                break;
            case Op::KEYS:
                search.m_bHasKey = search.m_bHasGold = true;  // KeyItemsReturnedOnWin
                break;
            case Op::CALL:
                r.m_DeathCall.m_pszText = step.m_pszA;
                r.m_DeathCall.m_flShownAt = r.m_flClock;
                break;
            case Op::MEMO:
                ClearLine(search);
                r.m_Note.m_pszKey = step.m_pszA;
                r.m_Note.m_flOpenedAt = r.m_flClock;
                search.m_Notes.m_bPicturesWanted = true;  // the note's board
                break;
            case Op::ITEM:
                r.m_pszItem = step.m_pszA;
                break;
            case Op::PAINT:
                search.m_u8Paintings |= static_cast<uint8_t>(step.m_iI);
                if (search.m_iLevel != match::CHALLENGE)
                    search.m_aTipKnown[step.m_iJ] = true;
                break;
            case Op::SET_ROOM:
                search.m_bFamInRoom = step.m_iI != 0;
                break;
            case Op::NIGHT:
                search.m_u8Nights = static_cast<uint8_t>(std::min(search.m_u8Nights + 1, 99));
                break;
            case Op::LUST:
                souls::Owned().m_bLustTip = true;
                break;
            case Op::CLEAR:
                ClearLine(search);
                break;
            default:
                break;
            }
        }
        float flIn = r.m_flClock - r.m_flStepStartedAt;
        switch (step.m_Op) {
        case Op::LINE: {
            int iLength = search.m_pUi != nullptr && search.m_Spoken.m_pszKey != nullptr ? CountCharacters(Text(*search.m_pUi, search.m_Spoken.m_pszKey)) : 0;
            search.m_Spoken.m_flTyped = std::min(static_cast<float>(iLength), search.m_Spoken.m_flTyped + flSeconds * settings::CharactersPerSecond());
            if (a && search.m_Spoken.m_flTyped < static_cast<float>(iLength)) {
                search.m_Spoken.m_flTyped = static_cast<float>(iLength);
                a = false;
            }
            if (search.m_Spoken.m_flTyped >= static_cast<float>(iLength) && !r.m_LineTypedAt)
                r.m_LineTypedAt = r.m_flClock;
            bAdvance = a;
            if (bAdvance) {
                a = false;
                audio::PlaySound("ClickButton");
                r.m_bLineWaits = false;
                r.m_LineTypedAt.reset();
            }
            break;
        }
        case Op::CHOICE: {
            bool bGlasses = r.m_Glasses.m_ShownAt && !r.m_Glasses.m_TakenAt;
            if (bGlasses && (presses.m_bLeft || presses.m_bRight)) {
                if (r.m_Choice.m_iFocused != (presses.m_bRight ? 1 : 0))
                    audio::PlaySound("FocusGlass");
                r.m_Choice.m_iFocused = presses.m_bRight ? 1 : 0;
            } else if (!bGlasses && (presses.m_bUp || presses.m_bDown)) {
                r.m_Choice.m_iFocused = (r.m_Choice.m_iFocused + (presses.m_bDown ? 1 : r.m_Choice.m_iCount - 1)) % r.m_Choice.m_iCount;
                audio::PlaySound("FocusButton");
            }
            bAdvance = a && (!bGlasses || r.m_flClock - *r.m_Glasses.m_ShownAt > GLASS_READY);
            if (bAdvance) {
                a = false;
                audio::PlaySound(bGlasses ? "SelectGlass" : "ClickButton");
                if (bGlasses) {
                    r.m_Glasses.m_iTaken = r.m_Choice.m_iFocused;
                    r.m_Glasses.m_TakenAt = r.m_flClock;
                }
                r.m_Choice.m_iTaken = r.m_Choice.m_iFocused;
                r.m_Choice.m_bOpen = false;
                if (search.m_Spoken.m_pszKey != nullptr)
                    audio::StopSound(search.m_Spoken.m_pszKey);
            }
            break;
        }
        case Op::NEXT:
            bAdvance = a;
            if (bAdvance) {
                a = false;
                audio::PlaySound("ClickButton");
            }
            break;
        case Op::MEMO:
        case Op::ITEM:
#ifdef STORY_TEST
            bAdvance = a && flIn > 4.0f;  // the test build holds the note and the panel a few seconds for the pictures
#else
            bAdvance = a && flIn > 0.3f;
#endif
            if (bAdvance) {
                a = false;
                audio::PlaySound("ClickButton");
                r.m_Note.m_pszKey = nullptr;
                r.m_pszItem = nullptr;
                search.m_Notes.m_bPicturesWanted = false;
            }
            break;
        case Op::IFEND:
            if (Achieved(search, step.m_iI))
                r.m_iStep = FindLabel(step.m_iJ) - 1;
            break;
        case Op::FADE:
        case Op::WAIT:
            bAdvance = flIn >= step.m_flT;
            break;
        case Op::FILM:
            bAdvance = r.m_Film.m_pszName == nullptr || (search.m_Film.m_pszName == r.m_Film.m_pszName && search.m_Film.m_bStarted);
            break;
        case Op::FILM_END:
            bAdvance = search.m_Film.m_bEnded;
            break;
        case Op::BLACK:
            bAdvance = r.m_Skip.m_bRunning || step.m_iJ != 0 || flIn >= step.m_flT;
            break;
        case Op::COMIC:
            bAdvance = step.m_iI == 0 || search.m_ScenePictures.m_bFrameRead;  // main has read the frame
            break;
        case Op::PANEL:
        case Op::MOVIE:
            bAdvance = r.m_Skip.m_bRunning || std::strcmp(search.m_ScenePictures.m_szPanelName, r.m_Panel.m_szName) == 0;  // main has read it (or found it missing)
            break;
        case Op::AREA:
            bAdvance = !r.m_AreaAsked;  // main has loaded it
            break;
        case Op::SWALLOW:
            bAdvance = search.m_ScenePictures.m_bSwallowRead == r.m_Swallow.m_bShown;
            r.m_Swallow.m_flStartsAt = r.m_flClock + step.m_flT;
            break;
        case Op::SAVE:
            r.m_iSavedChoice = r.m_Choice.m_iTaken;
            break;
        case Op::IFC:
            if (r.m_Choice.m_iTaken == step.m_iI)
                r.m_iStep = FindLabel(step.m_iJ) - 1;
            break;
        case Op::IFG:
            if (r.m_iSavedChoice == step.m_iI)
                r.m_iStep = FindLabel(step.m_iJ) - 1;
            break;
        case Op::IFFRAG:
            if (search.m_bHasFragment)
                r.m_iStep = FindLabel(step.m_iJ) - 1;
            break;
        case Op::IFESC:
            if (search.m_bHasEscape)
                r.m_iStep = FindLabel(step.m_iJ) - 1;
            break;
        case Op::JUMP:
            r.m_iStep = FindLabel(step.m_iJ) - 1;
            break;
        case Op::TO_STAND:
            Finish(search);
            bStandUp = true;  // back on the stool's spot, standing, facing her
            search.m_Standing.m_flBlackSeconds = 0.2f;
            search.m_Standing.m_flFadeSeconds = 0.5f;
            search.m_State = SearchState::STANDING;
            search.m_flSeconds = 0;
            return;
        case Op::TO_MATCH:
            Finish(search);
            audio::SetMusicVolume(1.0f, 0.0f);
            audio::PlayMusic(BattleMusic(search.m_iLevel, 0), 0.0f, 1.0f);
            search.m_State = SearchState::MATCH;
            search.m_flSeconds = 0;
            return;
        case Op::TO_LEVEL:
            Finish(search);
            StartLevel(search, step.m_iI);
            return;
        case Op::TO_ENDMATCH:
            Finish(search);
            EndMatch(search, false);
            return;
        case Op::TO_ENDING:
        case Op::TO_GROWTH:
            r.m_iEnding = step.m_iI;
            r.m_Outcome = step.m_Op == Op::TO_ENDING ? Outcome::ENDING : Outcome::GROWTH;
            ClearLine(search);
            r.m_bLineWaits = false;
            return;
        case Op::TO_EXPLORE:
            Finish(search);
            search.m_State = SearchState::EXPLORE;
            search.m_flSeconds = 0;
            return;
        case Op::TO_DRINK:
            Finish(search);
            search.m_State = SearchState::BAR_DRINK;  // main runs it
            search.m_flSeconds = 0;
            return;
        default:
            break;
        }
        if (!bAdvance)
            return;
        r.m_iStep++;
        r.m_bStepBegun = false;
    }
}

void ViewEye(const Run &run, const float *pflTalk, float *pflEye)
{
    // The match's camera (battle.cpp: SEAT_POSE, CLOSE_POSE, and the 20 cm forward and down to the glasses).
    static const float MATCH[3][3] = {{0.0f, 1.65f, 0.02f}, {-0.55f, 1.90f, -0.98f}, {0.0f, 1.45f, -0.18f}};
    const float *pflFrom = run.m_Camera.m_From == VIEW_TALK ? pflTalk : MATCH[run.m_Camera.m_From - 1], *pflTo = run.m_Camera.m_View == VIEW_TALK ? pflTalk : MATCH[run.m_Camera.m_View - 1];
    float k = run.m_Camera.m_flMoveSeconds <= 0 ? 1 : Smooth((run.m_flClock - run.m_Camera.m_flMovedAt) / run.m_Camera.m_flMoveSeconds);
    for (int i = 0; i < 3; i++)
        pflEye[i] = pflFrom[i] + (pflTo[i] - pflFrom[i]) * k;
    if (!IsWidescreen() && run.m_Camera.m_View == VIEW_CLOSE)
        pflEye[0] *= 0.65f;  // (as the match's close-up on 4:3)
}

static void DrawTexturePart(GLuint texture, float x, float y, float w, float h, float flU0, float flV0, float flU1, float flV1, Colour colour)
{
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, texture);
    glColor4f(colour.m_flR, colour.m_flG, colour.m_flB, colour.m_flA);
    glBegin(GL_QUADS);
    glTexCoord2f(flU0, flV0);
    glVertex2f(x, y);
    glTexCoord2f(flU1, flV0);
    glVertex2f(x + w, y);
    glTexCoord2f(flU1, flV1);
    glVertex2f(x + w, y + h);
    glTexCoord2f(flU0, flV1);
    glVertex2f(x, y + h);
    glEnd();
}

// The two glasses (@ArrangeGlassesSymmetric: 26 cm either side) as the match draws its own, over the picture where they would stand, their
// labels (WB_GlassLabel, 480 x 240 at 0.105 and the glass's own 0.6 or 0.8) and the plate "Choose".
static void DrawFateGlasses(const Run &r, const Ui &ui, GLuint texture)
{
    constexpr float HALF_TAN = 0.3939f, GLASS_X = 0.26f, GLASS_Y = 1.41f, GLASS_Z = -1.40f, FPS = 24;
    constexpr float QUAD = 0.30f / 1200;  // metres a pixel of the sprite's canvas; the drawn box is 252, 65, 705, 970 of it
    static const char *const LABELS[2] = {"EVE_240_CHOICE_CLOSE", "EVE_240_CHOICE_CONTINUE"};
    float aEye[3], flLight = 1 - r.m_flFade;
    ViewEye(r, STOOL_EYE, aEye);
    float k = 240 / (HALF_TAN * (aEye[2] - GLASS_Z));
    for (int i = 0; i < 2; i++) {
        float x = 320 + ((i == 0 ? -GLASS_X : GLASS_X) - aEye[0]) * k;
        bool bTaken = r.m_Glasses.m_TakenAt && r.m_Glasses.m_iTaken == i, bFocused = !r.m_Glasses.m_TakenAt && r.m_Choice.m_bOpen && r.m_Choice.m_iFocused == i;
        int iFrame = static_cast<int>((r.m_flClock - (bTaken ? *r.m_Glasses.m_TakenAt : *r.m_Glasses.m_ShownAt)) * FPS), iCell;
        if (bTaken) {
            if (iFrame >= battle_data::GLASS_SELECT_COUNT)
                continue;  // HideAfterPick
            iCell = 10 + battle_data::GLASS_SELECT_FRAMES[iFrame];
        } else {
            iCell = iFrame < battle_data::GLASS_START_COUNT ? battle_data::GLASS_START_FRAMES[iFrame]
                                                          : 6 + battle_data::GLASS_LOOP_FRAMES[(iFrame - battle_data::GLASS_START_COUNT) % battle_data::GLASS_LOOP_COUNT];
        }
        float flLeft = x + (252 - 600) * QUAD * k, flTop = 240 - (GLASS_Y - 0.10f + (600 - 65) * QUAD - aEye[1]) * k, w = 705 * QUAD * k, h = 970 * QUAD * k;
        float u = static_cast<float>(iCell % 6 * 85 + 1) / 512, v = static_cast<float>(iCell / 6 * 112 + 1) / 512;
        float c = (bFocused || bTaken ? 1.0f : 0.8f) * flLight;
        DrawTexturePart(texture, flLeft, flTop, w, h, u, v, u + 83 / 512.0f, v + 110 / 512.0f, {c, c, c, 1 - r.m_flFade});
        const UiFont *pFont = FindFont(ui, "main36plain");
        if (pFont != nullptr && r.m_Choice.m_bOpen && !bTaken && !r.m_Glasses.m_TakenAt && r.m_flClock - *r.m_Glasses.m_ShownAt > GLASS_READY) {
            float flScale = (bFocused ? 0.8f : 0.6f) * 0.00105f * k;  // pixels a unit of the label
            const std::string &text = Text(ui, LABELS[i]);
            float flSize = std::min(80 * 96 / 72.0f * flScale / pFont->m_flPixels, 464 * flScale / std::max(MeasureText(*pFont, text), 1.0f));
            glPushMatrix();
            glTranslatef(x, 240 - (GLASS_Y + 0.12f * (bFocused ? 0.8f : 0.6f) - aEye[1]) * k, 0);
            glScalef(flSize, flSize, 1);
            float flBaseline = (pFont->m_flAscent - pFont->m_flDescent) / 2;
            for (const auto &d : {std::pair{-1.5f, 0.0f}, std::pair{1.5f, 0.0f}, std::pair{0.0f, -1.5f}, std::pair{0.0f, 1.5f}, std::pair{1.5f, 1.5f}})
                DrawText(*pFont, text, d.first, flBaseline + d.second, Align::CENTRE, {0.25f, 0.15f, 0.15f, flLight});
            DrawText(*pFont, text, 0, flBaseline, Align::CENTRE, {1, 0.98f, 0.94f, flLight});
            glPopMatrix();
        }
    }
    if (r.m_Choice.m_bOpen && !r.m_Glasses.m_TakenAt) {
        float v = flLight * Smooth((r.m_flClock - *r.m_Glasses.m_ShownAt) / 0.15f);
        DrawTexturePart(texture, 320 - U(335), U(910), U(670), U(90), 0, 456 / 512.0f, 298 / 512.0f, 496 / 512.0f, {1, 1, 1, v});
        if (const UiFont *pMain28 = FindFont(ui, "main28"))
            DrawText(*pMain28, Text(ui, "SYS_BATTLE_GRASSCHOSEN"), 320, std::round(U(951) + (pMain28->m_flAscent - pMain28->m_flDescent) / 2), Align::CENTRE, {1, 1, 1, v});
    }
}

void DrawItemPanel(const Ui &ui, GLuint texture, const char *pszItem)
{
    // WB_ItemGet: the item turned 45 degrees, the panel under it with its name and text, and OK (as search.cpp's item panel).
    DrawRectangle(0, 0, 640, 480, {0, 0, 0, 0.5f});
    float h = U(600), w = h * 900.0f / 1600.0f;
    glPushMatrix();
    glTranslatef(U(720), U(340), 0);
    glRotatef(45, 0, 0, 1);
    DrawTexture(texture, -w / 2, -h / 2, w, h, 1, 1, {1, 1, 1, 1});
    glPopMatrix();
    float flBottom = 540 + 304, flTop = flBottom - 234;
    std::string base = pszItem;
    DrawImage(ui, "daialgue_0316", U(720 - 492.5f), U(flTop - 2), U(985), U(234));
    if (const UiFont *pSmall = FindFont(ui, "small")) {
        std::vector<std::string> lines;
        for (const std::string &part : SplitLines(Text(ui, (base + "_01").c_str())))
            for (const std::string &wrapped : WrapText(*pSmall, part, U(810)))
                lines.push_back(wrapped);
        float flTy = U(flBottom - 9.075f - 54) - static_cast<float>(lines.size()) * pSmall->m_flLineHeight / 2;
        for (const std::string &line : lines) {
            DrawText(*pSmall, line, U(720), std::round(flTy + pSmall->m_flAscent), Align::CENTRE, {1, 1, 1, 1});
            flTy += pSmall->m_flLineHeight;
        }
    }
    float y = flBottom - 9.075f - 50 - 4 - 106 - 38;
    DrawImage(ui, "DialogueBox_Obi_White", U(720 - 285), U(y), U(570), U(38));
    if (const UiFont *pHeading = FindFont(ui, "heading22"))
        DrawText(*pHeading, Text(ui, (base + "_00").c_str()), U(720), std::round(U(y + 19) + (pHeading->m_flAscent - pHeading->m_flDescent) / 2), Align::CENTRE, {0, 0, 0, 1});
    float flOkTop = 540 + 384 - 28;
    DrawImage(ui, "Base_Button_Hovered_", U(720 - 190), U(flOkTop), U(380), U(56));
    if (const UiFont *pOk = FindFont(ui, "main24plain"))
        DrawText(*pOk, Text(ui, "SYS_05BTN_MNU_060"), U(720), std::round(U(flOkTop + 28 - 2) + (pOk->m_flAscent - pOk->m_flDescent) / 2), Align::CENTRE, {1, 1, 1, 1});
}

void DrawOverlay(const Search &search, const Ui &ui)
{
    const Run &r = search.m_Plot;
    float flCover = r.m_flFade;
    float flWaiting = r.m_LineTypedAt ? std::max(0.0f, r.m_flClock - *r.m_LineTypedAt) : -1;
    float flLineOpacity = Smooth((search.m_flSeconds - search.m_Spoken.m_flStartedAt) / 0.2f);
    float flNoise = !r.m_NoiseShownAt ? 0 : !r.m_NoiseHiddenAt ? 1 : 1 - Smooth((r.m_flClock - *r.m_NoiseHiddenAt) / 0.2f);
    if (r.m_Comic.m_Frame != ComicFrame::NONE) {
        ComicView view;
        view.m_pFrame = &search.m_ScenePictures.m_Frame;
        view.m_pShadow = &search.m_ScenePictures.m_Shadow;
        view.m_pPanel = r.m_Film.m_pszName != nullptr ? (search.m_Film.m_pszName == r.m_Film.m_pszName && search.m_Film.m_bStarted ? &search.m_Film.m_Picture : nullptr)
                     : r.m_Panel.m_szName[0] != '\0' && std::strcmp(search.m_ScenePictures.m_szPanelName, r.m_Panel.m_szName) == 0 ? &search.m_ScenePictures.m_Panel : nullptr;
        view.m_flAmount = r.m_Comic.m_ClosedAt ? 1 - Smooth((r.m_flClock - *r.m_Comic.m_ClosedAt) / COMIC_OUT) : Smooth((r.m_flClock - r.m_Comic.m_flOpenedAt) / COMIC_IN);
        view.m_flBlack = r.m_Comic.m_Black.Smoothed(r.m_flClock);
        view.m_flBand = r.m_Comic.m_BandShownAt ? Smooth((r.m_flClock - *r.m_Comic.m_BandShownAt) / 0.3f) : 0;
        view.m_flMoveX = r.m_Panel.m_flMoveX;
        view.m_flMoveY = r.m_Panel.m_flMoveY;
        view.m_flScale = r.m_Panel.m_flScale;
        view.m_flNoise = flNoise;
        view.m_pszLine = r.m_Choice.m_bOpen ? nullptr : search.m_Spoken.m_pszKey;
        view.m_flLineOpacity = flLineOpacity;
        view.m_flWaiting = flWaiting;
        view.m_iTyped = static_cast<int>(search.m_Spoken.m_flTyped);
        view.m_flLineAt = r.m_Comic.m_flLineY;
        view.m_bSkip = r.m_Comic.m_Frame == ComicFrame::WITH_SKIP;
        view.m_bSkipAsked = r.m_Skip.m_bAsked;
        view.m_iSkipFocus = r.m_Skip.m_Answer;
        DrawComicView(ui, view);
    } else {
        if (r.m_Film.m_pszName != nullptr && r.m_Film.m_bWholeScreen && search.m_Film.m_bStarted && search.m_Film.m_Picture.m_Texture != 0) {
            DrawClipPicture(search.m_Film.m_Picture, 1080);
            DrawRectangle(0, 0, 640, 480, {0, 0, 0, flCover});
        }
        // The dialogue is a widget over the black: her line stays where it stands in the bar.
        const UiFont *pFont = FindFont(ui, "main24");
        if (search.m_Spoken.m_pszKey != nullptr && flCover > 0 && pFont != nullptr) {
            const std::string &text = Text(ui, search.m_Spoken.m_pszKey);
            float flRows = static_cast<float>(SpokenLines(*pFont, text).size()) * pFont->m_flLineHeight / U(1);
            DrawEventLine(ui, text, 45 + flRows, static_cast<int>(search.m_Spoken.m_flTyped), flLineOpacity * flCover, flWaiting, 576);
        }
        if (flNoise > 0)
            DrawNoise(flNoise);
    }
    if (r.m_flWhite > 0)
        DrawRectangle(0, 0, 640, 480, {1, 1, 1, r.m_flWhite});
    if (r.m_Glasses.m_ShownAt && std::strcmp(search.m_ScenePictures.m_szPanelName, "fateglass") == 0)
        DrawFateGlasses(r, ui, search.m_ScenePictures.m_Panel.m_Texture);
    if (r.m_Choice.m_bOpen && r.m_Choice.m_iCount > 0 && (!r.m_Glasses.m_ShownAt || r.m_Glasses.m_TakenAt))
        DrawChoiceButtons(ui, r.m_Choice.m_ppszKeys, r.m_Choice.m_iCount, r.m_Choice.m_iFocused, false);
    if (r.m_DeathCall.m_pszText != nullptr) {
        // @ShowDeathCall (BCS_DeathCallWidget, its command's defaults): the name in red in the middle, in over 2.5 s, its letters 150
        // thousandths of the size apart, growing to 1.1 times over 6 s, fast first.
        constexpr float IN_SECONDS = 2.5f, SCALE = 1.1f, SCALE_SECONDS = 6.0f, SPACING = 0.150f;
        if (const UiFont *pFont = FindFont(ui, "death57")) {
            const std::string &text = Text(ui, r.m_DeathCall.m_pszText);
            float t = r.m_flClock - r.m_DeathCall.m_flShownAt, flLeft = 1 - std::clamp(t / SCALE_SECONDS, 0.0f, 1.0f);
            float flScale = 1 + (SCALE - 1) * (1 - flLeft * flLeft * flLeft), flGap = SPACING * pFont->m_flPixels;
            float x = -(MeasureText(*pFont, text) + flGap * static_cast<float>(text.size() - 1)) / 2;
            glPushMatrix();
            glTranslatef(U(720), U(540), 0);
            glScalef(flScale, flScale, 1);
            for (char cLetter : text) {  // (plain letters only: make_ui.py's DEATH_CALL)
                std::string one(1, cLetter);
                if (cLetter != ' ')  // (a space alone would be a draw of nothing)
                    DrawText(*pFont, one, x, HalfHeight(*pFont), Align::LEFT, {1, 0, 0, Smooth(t / IN_SECONDS)});
                x += MeasureText(*pFont, one) + flGap;
            }
            glPopMatrix();
        }
    }
    if (r.m_Note.m_pszKey != nullptr) {
        const std::string base = r.m_Note.m_pszKey;  // WB_TutorialDialog, over the scene
        if (search.m_Notes.m_bPicturesLoaded)
            help::DrawNote(ui, search.m_Notes.m_Board, {Text(ui, (base + "_TITLE").c_str()), Text(ui, (base + "_TEXT").c_str())}, Smooth((r.m_flClock - r.m_Note.m_flOpenedAt) / 0.2f));
    } else if (r.m_pszItem != nullptr && search.m_ScenePictures.m_Panel.m_Texture != 0 && flCover < 0.95f) {
        DrawItemPanel(ui, search.m_ScenePictures.m_Panel.m_Texture, r.m_pszItem);
    }
}

} // namespace story
