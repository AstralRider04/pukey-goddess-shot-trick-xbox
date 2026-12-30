// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The bar between matches (the game's search mode): walking about with the HUD, and the way into the drinking match:
// the stool's "Talk", sitting down, Femme's line and the choice of challenging her (the ChobiScripts
// CS_Serach_ConfirmFinishSearch and CS_Search_FamTalk_Normal, played the way the game plays them).
#pragma once

#include <SDL3/SDL.h>
#include <cstdint>
#include <optional>

#include "game/event.hpp"
#include "graphics/scene.hpp"
#include "game/skill_movie.hpp"
#include "game/story.hpp"
#include "graphics/ui.hpp"

class Walker;

// The buttons pressed this frame.
struct Presses {
    bool m_bA = false, m_bB = false, m_bUp = false, m_bDown = false, m_bLeft = false, m_bRight = false;
    bool m_bMoving = false;  // the left stick is pushed
    bool m_bStart = false;
    bool m_bX = false, m_bY = false;
};

enum class SearchState {
    EXPLORE,     // walking, the HUD up; "Talk" when looking at the stool
    SITTING,     // the screen fading out (0.2 s), then black (0.2 s), then in (0.5 s) on the seat
    LINE,        // her line fading in; A goes on
    CHOICES,     // the line stays, the three choices under it
    LEAVING,     // a choice taken: the fade out of the seat
    STANDING,    // fading back in on the stool, standing
    MATCH,       // the drinking match (battle.cpp): main runs it, then calls EndMatch
    // The first event (CS_EVENT_000_00 after its comic, and CS_EVENT_000_01 up to its comic):
    ARRIVING,    // in at the door: the fade in, her arm waving from behind the pillar, "This way."; then EXPLORE
    EVENT_SEAT,  // at the stool: the fade to the seat, her lines, the toast, the drink, the fade out
    TOAST_COMIC, // the comic after the toast: main plays it (RunComic), then calls EndToastComic
    // One Drink, One Chat (CS_Search_BarDrink, the menu's third choice, once a visit):
    BAR_DRINK,   // main runs the drink (StartBarDrink), then calls StartBarTalk
    BAR_TALK,    // black 0.2 s, the fade in 0.5 s, her two lines (A each), then the fade out 0.3 s
    // The book pile (CS_Search_Tips): the notes' list (WB_TipsList), a note open over it (WB_TutorialDialog).
    NOTES,
    // A soul spot (CS_Search_InteractSoul, CS_Search_AcquireSoul): the soul's offer, then, swallowed, its last line and the drink.
    SOUL,
    // A rabbit (CS_Search_Rabbit): the puff of smoke, the coin panel and +50, then, if it sat on a note, the belt and the note.
    RABBIT,
    // CS_Search_GetKey_Silver after its soul: the clip, the item shown, WB_ItemGet; the same screen from the item's stand.
    KEY,
    // Her talk after it (CS_EVENT_030_00), and the stool's "challenge" (CS_EVENT_040_00's end).
    KEY_TALK,
    // A scene of the story (story.cpp): lines, choices and fades at the stool, up to a match or an ending.
    STORY,
    // The search after a loss with a life left (CS_Search_StartFromLose): DoorToBar was used (CS_Search_DoorToBar's
    // fade out); main plays its movie, loads the bar and calls StartReturnTalk.
    LOSE_DOOR,
};
// The rabbit's pictures from the event pack (main reads them while a rabbit is out, gives them back when it is gone).
struct RabbitPictures {
    EventPicture m_Rabbit;
    EventPicture m_aSmoke[6];
    EventPicture m_MoneyObi;  // WB_Coin's strip
};
// The soul flow's pictures from the event pack (main reads them when wanted, gives them back when not).
struct SoulPictures {
    EventPicture m_aGhost[8];  // PF_GHOST_A's drawings
    EventPicture m_Box;        // WB_CommonDialogue_ForSearch's box, heading strip and line
    EventPicture m_Obi;
    EventPicture m_Line;
    EventPicture m_Coin;       // WB_Choise's coin
    EventPicture m_MoneyObi;   // WB_Coin's strip while the soul is chosen (kept a moment after, for its going out)
    EventPicture m_aLeft[2];   // the hands' labels, plain and focused: obiL / obiLf
    EventPicture m_aRight[2];  // obiR2 / obiR2f
    std::vector<EventPicture> m_Wait;
    std::vector<EventPicture> m_Yes;
    std::vector<EventPicture> m_No;
    std::vector<EventPicture> m_Drink;
};
constexpr int TIP_COUNT = 17;  // DA_Tips' entries

// The bar's interactables (BP_InteractObjectReward in LV_Sandbox_MainGame_InteractObject; docs in search.cpp's SPOTS).
enum class SpotKind : uint8_t {
    STOOL,      // "Talk": the way into the match
    BOOKS,      // the book pile: the notes (CS_Search_Tips)
    SOUL,       // a soul spot: only with a soul in it (one Femme puked up after a win)
    WALL_MIRROR,  // the bar's mirror: the special souls only
    UNUSED,     // in the PC's level too, but no soul is ever put there (kept: the saves count the spots)
    BACK_DOOR,  // the back room's door: "It's locked." (CS_Search_FamRoomDoor)
    KEY_TABLE,  // the first key item on its stand (CS_Search_KeyItem_Silver): only while it is owned
    // The next three are the story's: the mirror of the search after a loss (a soul spot of its own),
    // and the series of paintings (CS_Search_Painting_*; the first of the series is PAINTING_ROOM).
    MIRROR,
    PAINTING_TOILET,
    PAINTING_BAR,
    GOLD_TABLE,      // ... the second one on its own
    FRAGMENT_TABLE,  // SpecialPoint00: the third (CS_Search_KeyItem_GoddessFragment), while it is owned
    // In the back room.
    ROOM_DOOR,      // its door from the inside (CS_Search_FamRoomExit)
    PAINTING_ROOM,  // CS_Search_Painting_FamRoom
};
constexpr int SPOT_COUNT = 19;
constexpr int MIRROR_SPOT = 12;

// The toast's animations (CS_EVENT_000_01), read from the event pack while the screen is black for sitting down and
// given back before its comic.
struct ToastPictures {
    std::vector<EventPicture> m_PlayerCheer;
    std::vector<EventPicture> m_PlayerDrink;
    std::vector<EventPicture> m_FamCheer;
    std::vector<EventPicture> m_FamDrink;
    bool m_bWanted = false;
    bool m_bLoaded = false;
    float m_flLoadSeconds = 0;  // how long reading them took (the test build shows it)
};

// In the structs below main reads the pictures from the disc when the bar sets m_bPicturesWanted, sets m_bPicturesLoaded when they are
// there, and gives them back once they are no longer wanted.

// The interactable looked at and its prompt.
struct Look {
    std::optional<int> m_Spot;
    float m_flFocusedAt = 0;        // (the clock)
    std::optional<int> m_LastSpot;  // the one before it, whose glow fades out
    float m_flLeftAt = 0;
    const char *m_pszPromptKey = nullptr;
    float m_flPromptShown = 0;  // how far it is in, 0 to 1
    bool m_bAtStool = false;
};

// Her question at the stool and the choices under it.
struct StoolTalk {
    int m_iLine = 0;  // BAR_F_NEXTBATTLE_PHASE000_0N0, or one of search.cpp's (KEY_LINE and the like)
    float m_flTyped = 0;
    bool m_bFadingIn = false;  // the line came up under the sitting fade-in (input locked until it is done)
    int m_iFocused = 0;        // (the choice after the first key item uses it too)
    int m_iChosen = 0;         // what the button taken does: search.cpp's TO_MATCH and on
};

// The talk over a drink (One Drink, One Chat), and the one on the way back after a loss.
struct BarTalk {
    const char *m_pszSet = "BAR_TALK_PHASE000";
    int m_iNumber = 0;  // this visit's talk: <set>_<number>_0<line>0
    int m_iLine = 0;
    std::optional<float> m_LeavingAt;  // its fade out began (search.m_flSeconds)
    std::optional<int> m_LivesLeft;    // on the way back to the match (CS_Search_DoorToBar's RemainLife)
};

// CS_EVENT_030_00, and the end of CS_EVENT_040_00: the stool's challenge.
struct KeyTalk {
    enum class Step : uint8_t { SITTING, LINES, CHOICE, ANSWER, LEAVING };
    bool m_bIsChallenge = false;  // one line, then she leaves for the match
    Step m_Step = Step::SITTING;
    int m_iLine = 0;
    float m_flLeavingAt = 0;  // search.m_flSeconds
};

// The player back on their feet at the stool: the screen black, then its fade in.
struct StandUp {
    float m_flBlackSeconds = 0.2f;
    float m_flFadeSeconds = 0.2f;
};

// Her line at the top of the screen (SayEventLine). It goes once its voice is done while the player walks.
struct SpokenLine {
    const char *m_pszKey = nullptr;
    float m_flStartedAt = 0;  // search.m_flSeconds, in its state
    float m_flTyped = 0;
    std::optional<float> m_FadingFor;  // seconds, once it goes
};

// The black belt (WB_MessageBlackBelt) across the middle.
struct Belt {
    const char *m_pszKey = nullptr;  // none: it is not up
    float m_flSeconds = 0;
};

// From New Game until the comic after the toast is over.
struct FirstEvent {
    bool m_bRunning = false;
    int m_iSeatedLine = 0;     // search.cpp's EVENT_SEATED_LINES
    bool m_bToasting = false;  // the last of them is up; its timeline counts from there
    std::optional<float> m_WaveSeconds;  // since the arm came out from behind the pillar
    const EventPicture *m_pWave = nullptr;
    bool m_bMoveGuide = false;  // "Move" until the stick is pushed
};

// WB_Coin at the left. Its times are the clock's.
struct CoinPanel {
    std::optional<float> m_ShownAt;
    std::optional<float> m_HiddenAt;
    std::optional<float> m_CountedAt;  // the count began
    int m_iFrom = 0;
    int m_iTo = 0;

    bool Open() const { return m_ShownAt && (!m_HiddenAt || *m_HiddenAt < *m_ShownAt); }
};

struct SpotSoul {
    bool m_bThere = false;
    uint8_t m_u8Kind = 0;  // souls.hpp's id
};

// A soul taken up. Its times are search.m_flSeconds. What is swallowed is in souls::Owned().
enum class OfferStep : uint8_t {
    OFFER,      // its line, then the panel and the hands
    LAST_LINE,  // swallowed
    DRINK,
    RESULT,  // soul_result.cpp's screen
};
enum Hand { DONT_SWALLOW, SWALLOW };
struct SoulOffer {
    std::optional<int> m_Spot;
    OfferStep m_Step = OfferStep::OFFER;
    float m_flStepAt = 0;
    float m_flTyped = 0;

    std::optional<float> m_ChoiceShownAt;  // A brought the panel and the hands up under its line
    int m_iFocusedHand = SWALLOW;
    std::optional<int> m_TakenHand;
    float m_flTakenAt = 0;
    float m_aRaised[2] = {0, 1};  // how far each hand is up

    skill::Clip m_Prayer;  // T_PLAYER_PRAY_SOUL_A, between "Swallow" and the soul's last line
    bool m_bPraying = false;
    float m_flPrayerAt = 0;
    std::optional<float> m_GhostGoneAt;

    bool m_bShowsCoins = false;  // the coin panel up for the price (with a strip of its own: the rabbit's is not loaded)
    bool m_bCoinStripLoaded = false;
    std::optional<float> m_PaidAt;  // the coin panel goes out a second after

    SoulPictures m_Pictures;
    bool m_bPicturesWanted = false;
    bool m_bPicturesLoaded = false;
};

// The book pile's list, and a note open over it.
struct NotesList {
    int m_iFocused = 0;
    std::optional<int> m_Open;
    float m_flOpenedAt = 0;
    std::optional<float> m_ClosingAt;  // the whole list
    EventPicture m_Board;
    EventPicture m_Heading;
    EventPicture m_Frame;
    bool m_bPicturesWanted = false;
    bool m_bPicturesLoaded = false;
};

// This visit's rabbit. Its times are search.m_flSeconds in its state.
struct Rabbit {
    std::optional<int> m_Spot;  // search.cpp's RABBITS
    std::optional<int> m_Note;  // the note it sits on (a DA_Tips index); none: coins only
    bool m_bFound = false;
    float m_flFoundAt = 0;
    std::optional<float> m_NoteOpenedAt;
    std::optional<float> m_NoteClosingAt;
    uint32_t m_u32Draws = 0;  // the draw's seed: how often one was put out
    RabbitPictures m_Pictures;
    bool m_bPicturesWanted = false;
    bool m_bPicturesLoaded = false;
};

// The sequence after a special soul is swallowed, and the item panel of what is on its stand.
enum KeyItem : uint8_t { SILVER_KEY, GOLD_KEY, GODDESS_FRAGMENT };
enum class KeyStep : uint8_t { VOMIT, TO_BLACK, ITEM_PANEL };  // (VOMIT to the item shown over the black)
struct ViewAngles {
    float m_flYaw = 0;
    float m_flPitch = 0;
};
struct KeyScene {
    KeyStep m_Step = KeyStep::VOMIT;
    float m_flStepAt = 0;  // search.m_flSeconds
    bool m_bFromTable = false;
    bool m_bIsGold = false;
    std::optional<ViewAngles> m_ViewBefore;  // the camera's, before the vomit's look at the floor

    uint8_t m_u8Item = SILVER_KEY;  // the one shown
    uint8_t m_u8ItemLoaded = SILVER_KEY;
    EventPicture m_Image;
    bool m_bImageWanted = false;
    bool m_bImageLoaded = false;
    std::vector<EventPicture> m_Vomit;  // T_PLAYER_BLOODVOMIT_A's drawings
    bool m_bVomitWanted = false;
    bool m_bVomitLoaded = false;
};

// The messages at the entrance and at DoorToBar (BCS_ApproachMessageActor). Their times are the clock's.
struct ApproachMessage {
    std::optional<int> m_StandingIn;  // search.cpp's APPROACHES
    std::optional<int> m_Shown;       // the last one
    float m_flShownAt = 0;
    float m_flLeftAt = 0;
};

// Her face at the stool (T_FAM_STANDBY_A_TYPEA_nn).
constexpr int USUAL_FACE = 3;  // the talk loop's own
struct Face {
    int m_iWanted = USUAL_FACE;
    int m_iLoaded = USUAL_FACE;
    EventPicture m_Picture;  // its six drawings (faces.pkl)
};

// What main has read for the story's scene (story::Run asks for it).
struct ScenePictures {
    EventPicture m_Panel;
    char m_szPanelName[32] = {};
    EventPicture m_Frame;  // WB_Common_Frame and her line's shadow, while a comic is up
    EventPicture m_Shadow;
    bool m_bFrameRead = false;
    std::vector<EventPicture> m_Swallow;  // T_FAM_DRINK_A_KEY's, while m_Plot.m_Swallow.m_bShown
    bool m_bSwallowRead = false;
};

// The scene's film as it plays (story::UpdateFilm).
struct FilmPlayer {
    const char *m_pszName = nullptr;
    const char *m_pszSound = nullptr;
    skill::Clip m_Clip;
    EventPicture m_Picture;   // the clip's, over all of 1920 x 1080
    bool m_bStarted = false;  // (or its file is missing)
    bool m_bEnded = false;    // its last picture was shown once
};

struct Search {
    const Ui *m_pUi = nullptr;  // for the lines' lengths

    SearchState m_State = SearchState::EXPLORE;
    float m_flSeconds = 0;  // in the state
    float m_flFrameSeconds = 0;  // the last frame's
    float m_flClock = 0;    // in the bar

    // Where the story is (save.cpp keeps it).
    int m_iLevel = 1;
    int m_iRound = 1;
    int m_iWins = 0;  // matches won in the level
    int m_iCoins = 100;
    int m_iMood = 0;  // the challenge's chosen songs (story::g_iMood)
    bool m_bHasKey = false;   // KEY_SILVER
    bool m_bHasGold = false;  // KEY_GOLD
    bool m_bHasFragment = false;
    bool m_bHasEscape = false;     // the three DA_Soul_Unique_Ice all held (HasEscapeSpecialSoul)
    uint8_t m_u8Paintings = 0;     // the series seen (MarkPaintingSeen): a bit for each
    uint32_t m_u32Endings = 0;     // the endings reached (bit n: AchieveEnding n)
    uint32_t m_u32RunEndings = 0;  // ... since New Game
    uint8_t m_u8Nights = 0;        // RecordOneNight, in all: New Game keeps them (0x144e11214)
    bool m_bFamInRoom = false;     // SetFamInRoom (FamRetreatOnWin)
    bool m_aTipKnown[TIP_COUNT] = {};  // the notes found (all by rabbits, Memo000 the first)
    bool m_bBarDrinkUsed = false;  // One Drink, One Chat taken this visit (the menu no longer offers it)
    bool m_bHeadStart = false;     // ... and the next match starts both at 1
    bool m_bLevelOpening = false;  // the next match is its level's first: the level's opening scene plays in it

    // Where the player is, when not in the bar.
    bool m_bRestroom = false;  // after a loss (main walks the player there; only its door, its mirror and its painting can be used)
    bool m_bInRoom = false;    // SetPlayerInFamRoom: main has loaded its area

    Look m_Look;
    SpotSoul m_aSpotSouls[SPOT_COUNT];
    uint32_t m_u32SoulDraws = 0;  // the draw's seed: how many visits have had souls
    Rabbit m_Rabbit;
    ApproachMessage m_Approach;
    Belt m_Belt;
    CoinPanel m_CoinPanel;

    StoolTalk m_Stool;
    BarTalk m_Talk;
    KeyTalk m_KeyTalk;
    StandUp m_Standing;
    SpokenLine m_Spoken;
    Face m_Face;

    SoulOffer m_Offer;
    NotesList m_Notes;
    KeyScene m_Key;
    EventPicture m_aKeyStands[3];  // each KeyItem on its stand, while owned

    FirstEvent m_FirstEvent;
    ToastPictures m_Toast;

    story::Run m_Plot;
    ScenePictures m_ScenePictures;
    FilmPlayer m_Film;
};

// After the first event's door comic: the player is at the bar's door (main has placed it), the screen black.
void StartArrival(Search &search);
// The comic after the toast is over (main played it): the match.
void EndToastComic(Search &search);
// One Drink, One Chat's drink is over (the screen black, the player seated): her talk, then back to walking.
void StartBarTalk(Search &search, uint32_t u32Seed);

// The way back to the match (CS_Search_DoorToBar after its movie): the bar is loaded, the player seated, the
// screen black; her lines for the lives left (iLivesAfter), then the match.
void StartReturnTalk(Search &search, int iLivesAfter);
// After a loss with a life left: the search of LV_Sandbox_SearchMode_Toilet, walking (only its door can be used).
void StartRestroom(Search &search);

// The match is over and the player won (main has placed them on the stool, standing; the screen is black): the bar
// fades in with its music; after the first win (CS_EVENT_010_00's end) the belt "SYS_BAR_SEARCHSTART" and her line.
void EndMatch(Search &search, bool bFirstWin);
// Continue (CS_Search_Continue): back in the bar where the save left it (main has put the saved state back and placed the
// player as EndMatch), or, with no match won yet, straight into the first match.
void ResumeSearch(Search &search, bool bInBar);
// WB_AutoSaveToast, seconds after the save: "Autosave Complete" (or that it failed) at the bottom left, 2 s.
void DrawSaveToast(const Ui &ui, float flSeconds, bool bSaved);
// The match to come ends its level's story: the third of levels 3 and 4, the 99th in Hell.
bool FinalMatch(const Search &search);
// Puts this visit's souls in their spots (EndMatch does; a test build calls it at the start).
void PlaceSouls(Search &search, uint32_t u32Seed);
void MoveStraySouls(Search &search);  // after a save is read
// Puts this visit's rabbit out, if one comes (EndMatch does; a test build calls it with a spot and a note to force one).
void PlaceRabbit(Search &search, uint32_t u32Seed, std::optional<int> forceSpot = {}, std::optional<int> forceNote = {});

// Where the camera is while seated (the script's @SetPlayerLocation {0,0,95} and @SetCameraOffset {90,-60,10}, in the
// camera's frame), and where the player stands after it, in glTF metres.
extern const float SEAT_EYE[3];
extern const float STOOL_EYE[3];

// Which of Femme's bar pictures (ui.pkl's talk loop, her standing picture) are drawn now; main keeps those loaded and
// gives the others back (LoadBarTalk and the like).
bool BarWantsTalkLoop(const Search &search);
bool BarWantsStanding(const Search &search);

// One frame: the state goes on by seconds with the buttons pressed. flEye, flYaw and flPitch are the walker's view; while
// seated they are replaced by the seat's. Returns true while the player can walk.
// The choice in focus at the stool is One Drink, One Chat, the one with a "?" (@WaitChoiceWithHelp).
bool OnBarDrinkChoice(const Search &search);
// `walker` has the walls that hide what is behind them from the look.
bool UpdateSearch(Search &search, const Presses &presses, float flSeconds, Walker &walker, float flEye[3], float &flYaw, float &flPitch, bool &bStandUp);

// Femme in the bar, after the scene and with its view: standing behind the bar facing the camera, or, seated, the
// drawings of her talking loop on the movie's plane.
void FaceFor(Search &search, const char *pszKey);  // her face for the line she says now
bool SearchFemmeInClip(const Search &search);  // seated: the clips on the movie's plane, not the standing picture
void DrawSearchFemme(const Search &search, const Ui &ui, const float *pflViewProjection, const float flEye[3]);
// The rabbit (S_Rabbit_Temp, turned to the camera) and its puff of smoke (PF_RabbitSmoke_Temp), after the scene.
void DrawSearchRabbit(const Search &search, const float *pflViewProjection, const float flEye[3]);
// Whether the first event's light is up (CS_EVENT_000_00 shows LV_Sandbox_MainGame_Light_Event000 for the arrival;
// CS_EVENT_000_01 hides it once the screen is black for sitting down).
bool EventLighting(const Search &search);
// The drunk effect after the toast's drink (BP_DrunkEffectPostProcess at level 3, M_PostProcess_Drunk): 0 to 1.
float DrunkAmount(const Search &search);
// Its brightening (BrightScale 1.27) over the 3D, drawn before the UI. (Its ripple, a scrolled water normal map bending
// the picture about 1%, is not done: the camera itself does not move.)
void DrawDrunkLight(const Search &search);
// That light's shaft (EventLightShaftCone): an additive cone from the ceiling's spot to the floor round the stool, drawn
// after the scene.
void DrawEventShaft(const float *pflViewProjection, const float flEye[3]);

// The glow on the interactable looked at (magenta, white on the books) and the blue pulse on the spots holding a soul,
// after the scene with its matrix.
// Whether the painting of the place is still to come: RefreshPaintingDisplays gives each its picture once
// the one before it was seen; until then its frame holds a black canvas
// (MI_SPECIALART_Blank). flLow and flHigh: a box round the canvas, without the frame.
bool PaintingHidden(const Search &search, float flLow[3], float flHigh[3]);
void DrawSearchGlow(const Search &search, const Scene &scene, const float *pflViewProjection, const float flEye[3]);
// The blue aura (BP_InteractObjectReward's NS_AnimeAura_Noise_Hard_Blue) on the spots holding a soul, while walking.
void DrawSearchAura(const Search &search, const float *pflViewProjection, const float flEye[3], double dblSeconds);

// The 2D part: the HUD, the prompt, her line and the choices, the fades.
void DrawSearchUi(const Search &search, const Ui &ui);
