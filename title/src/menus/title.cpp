// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "menus/title.hpp"
#include "graphics/screen.hpp"

#include <GL/gl.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <string>
#include <vector>
#include <xodk.hpp>

#include "system/audio.hpp"
#include "menus/intro.hpp"
#include "menus/difficulty.hpp"
#include "system/movie.hpp"
#include "menus/settings.hpp"
#include "system/stick.hpp"

namespace movie = pukey::video;

namespace {

constexpr float FADE_IN = 0.5f;
constexpr float NEW_GAME_HOLD = 2.0f;  // the line stays this long once it is out (@Dialogue ... Auto=true)
// New Game (WB_Title's "Start New Game"): the title's widgets fade out (FadeInV2, 72000 ticks at 60000, played backwards
// at 1.5 times), the frame with them (WB_Common_Frame's FadeOut, 30000 ticks), while the door opens
// (T_PRERENDER_DOOR_OPEN, 3 s, once); 2 s in the screen goes black over a second (Delay 2.0, then BlackIn).
constexpr float NEW_GAME_UI_FADE = 0.8f, NEW_GAME_FRAME_FADE = 0.5f, NEW_GAME_BLACK_AT = 2.0f, NEW_GAME_BLACK = 1.0f;

// The menu column (WB_Title's VerticalBox_0): in the middle, 200 units under the middle, drawn at 0.8. Each button is
// 400 x 70 with 8 units above it and 2 below. Continue without a save (WB_Title: SetIsEnabled(DoesSaveDataExist)) is
// drawn as the game draws a button it cannot press.
constexpr const char *BUTTONS[] = {
    "SYS_05BTN_TTL_000",  // New Game
    "SYS_05BTN_TTL_010",  // Continue
    "SYS_05BTN_TTL_005",  // 99 Showdowns in Hell (Overlay_Challenge, hidden until it is open)
    "SYS_05BTN_TTL_020",  // Settings
    "SYS_05BTN_TTL_030",  // Quit Game
};
constexpr int BUTTON_COUNT = sizeof(BUTTONS) / sizeof(BUTTONS[0]);
constexpr int NEW_GAME = 0, CONTINUE = 1, CHALLENGE = 2, SETTINGS = 3, QUIT_GAME = 4;
constexpr int TUTORIAL = 5;  // no button: New Game's question
bool Shown(int iButton, const TitleSaves &saves) { return iButton != CHALLENGE || saves.m_bUnlocked; }
bool Enabled(int iButton, const TitleSaves &saves) { return (iButton != CONTINUE || saves.m_bStory) && Shown(iButton, saves); }
// Femme's lines on Continue (CS_Title_Continue), one of them at random.
constexpr const char *CONTINUE_LINES[] = {"SYS_CONTINUE_000", "SYS_CONTINUE_010", "SYS_CONTINUE_020"};
constexpr float COLUMN_SCALE = 0.8f;
// The menu's labels, and the version and copyright: the PC's sizes are 11 pixels on the XBox's 480 lines, too small to read on a television.
#ifdef _XBOX
constexpr const char *LABEL_FONT = "main28", *SMALL_FONT = "main24plain";
constexpr float BADGE_LEFT = 60;  // (clear of the larger label)
#else
constexpr const char *LABEL_FONT = "title", *SMALL_FONT = "small";
constexpr float BADGE_LEFT = 20;
#endif
constexpr float LABEL_MARGIN = 15;  // at each side of a button, for a label that has to be made smaller

constexpr Colour PINK = {1.0f, 0.0f, 0x5A / 255.0f, 1};  // TextDefaultColor #FF005A
constexpr Colour GREY = {0xC0 / 255.0f, 0xC0 / 255.0f, 0xC0 / 255.0f, 1};
constexpr Colour LIGHT = {0xE8 / 255.0f, 0xE8 / 255.0f, 0xE8 / 255.0f, 1};

void DrawMenu(const Ui &ui, int iFocus, bool bPressed, float flOpacity, const TitleSaves &saves)
{
    const UiFont *pLabel = FindFont(ui, LABEL_FONT);
    float flSlot = 80 * COLUMN_SCALE, flHeight = 70 * COLUMN_SCALE, flWidth = 400 * COLUMN_SCALE;
    float flTop = 540 + 200 - flSlot * static_cast<float>(saves.m_bUnlocked ? BUTTON_COUNT : BUTTON_COUNT - 1) / 2 - flSlot;
    for (int i = 0; i < BUTTON_COUNT; i++) {
        if (!Shown(i, saves))
            continue;
        flTop += flSlot;
        float x = U(720 - flWidth / 2), y = U(flTop + 8 * COLUMN_SCALE);
        bool bEnabled = Enabled(i, saves), bFocused = i == iFocus && bEnabled;
        // The button picture: black when idle, its own red when focused, darker pressed, grey when it cannot be pressed.
        if (!bEnabled)
            DrawImage(ui, "Base_Button_Normal_", x, y, U(flWidth), U(flHeight), {0.35f, 0.35f, 0.35f, 0.8f * flOpacity});
        else if (!bFocused)
            DrawImage(ui, "Base_Button_Normal_", x, y, U(flWidth), U(flHeight), {0, 0, 0, flOpacity});
        else
            DrawImage(ui, bPressed ? "Base_Button_Pressed_" : "Base_Button_Hovered_", x, y, U(flWidth), U(flHeight), {1, 1, 1, flOpacity});
        if (pLabel != nullptr) {
            Colour colour = !bEnabled ? GREY : bFocused ? Colour{1, 1, 1, 1} : PINK;
            colour.m_flA = flOpacity;
            float flMiddle = y + (U(flHeight) - U(4 * COLUMN_SCALE)) / 2 + (bPressed && bFocused ? 1 : 0);
            DrawFittedText(*pLabel, Text(ui, BUTTONS[i]), 320, flMiddle, U(flWidth - 2 * LABEL_MARGIN), colour);
        }
        const UiFont *pBadge = FindFont(ui, "main22");
        if (i == CHALLENGE && !saves.m_bPressed && pBadge != nullptr)  // ChallengeNewBadge: #FF2676 with its shadow
            DrawText(*pBadge, Text(ui, "SYS_05BTN_MNU_030"), x - U(BADGE_LEFT * COLUMN_SCALE), y - U(15 * COLUMN_SCALE) + pBadge->m_flAscent, Align::LEFT, {1, 0x26 / 255.0f, 0x76 / 255.0f, flOpacity},
                     {0, 0, 0, 0.8f * flOpacity});
    }
}

enum class Phase { MENU, CHOICE, QUESTION, DIFFICULTY, SETTINGS, LEAVING, GOODBYE };

constexpr float GOODBYE_FADE = 3.0f, GOODBYE_HOLD = 1.25f;  // CS_Title_Exit's @FadeOut and @Wait

} // namespace

[[noreturn]] void LeaveForDashboard()
{
    std::printf("title: leaving for the dashboard\n");
    xodk::title::RunExitSteps();
    if (!xodk::title::LaunchTitle("E:\\Dashboard\\default.xbe", nullptr))
        std::printf("title: no E:\\Dashboard\\default.xbe: the kernel's dashboard\n");
    xodk::title::LaunchDashboard(xodk::title::DashboardPage::MAIN);
}

TitleResult RunTitle(SDL_Window *pWindow, Ui &ui, SDL_Gamepad *&pPad, TitleSaves &saves)
{
    // The door and its candles, looping (WB_Title's Movie: M_EventScript playing T_PRERENDER_TITLE, with its sound).
    std::string path = MoviePath("title");
    movie::Movie background;
    if (movie::OpenMovie(path.c_str(), background) == xodk::media::video::OpenResult::SUCCESS)
        movie::StartMovie(background);
    else
        std::printf("title: %s did not open\n", path.c_str());

    // The title's song (CS_EVENT_000_00 keeps it, "the title's song until entering the bar", BGM list C004).
    audio::PlayMusic("bgm010", 0.5f, 1.0f);

    Phase phase = Phase::MENU;
    int iFocus = 0, iQuestionFocus = 1;
    int iAsking = NEW_GAME;  // the question: overwriting the save, the challenge's, leaving (QUIT_GAME), or the tutorial
    int iChoiceFocus = 0;    // the challenge's Continue or New Game
    // New Game or Continue picked, the door opening: which, and the line said over it.
    TitleResult picked = TitleResult::NEW_GAME;
    const char *pszLine = "";
    float flSaidAt = 0;  // when the goodbye was over, in its phase
    float flPressedFor = 0;  // the focused button drawn pressed this long after A
    float flTyped = 0;
    Uint64 phaseStart = SDL_GetTicksNS();
    auto askTutorial = [&](Uint64 now) {
        phase = Phase::QUESTION;
        phaseStart = now;
        iAsking = TUTORIAL;
        iQuestionFocus = 0;
    };
    auto leave = [&](TitleResult choice, Uint64 now) {
        picked = choice;
        phase = Phase::LEAVING;
        phaseStart = now;
        flTyped = 1;  // the first character at once
        if (choice == TitleResult::CONTINUE || choice == TitleResult::CHALLENGE_CONTINUE) {
            // WB_Title: StopAllBGM 3 (@SetBGMVolume 0.3 is on the song going away); CS_Title_Continue: the jingle, one line.
            audio::StopMusic(3.0f);
            audio::SetMusicVolume(0.3f, 0.3f);
            audio::PlaySound("me001");
            pszLine = CONTINUE_LINES[(now / 1000000) % std::size(CONTINUE_LINES)];
        } else if (choice == TitleResult::CHALLENGE) {
            pszLine = "";  // (WB_Title's StartChallengeNewGame runs no script: only the film and the fade)
            audio::StopMusic(3.0f);
        } else {
            pszLine = "SYS_NEWGAME_000";
        }
        if (*pszLine != '\0')
            audio::PlaySound(pszLine);  // @Dialogue plays the voice of the line's key: Femme says it
        // "Play Movie OpenDoor": the door's movie on the same player, once (its own sound is silent).
        movie::CloseMovie(background);
        std::string door = MoviePath("door");
        if (movie::OpenMovie(door.c_str(), background) == xodk::media::video::OpenResult::SUCCESS)
            movie::StartMovie(background);
        else
            std::printf("title: %s did not open\n", door.c_str());
    };
#ifdef SAVE_TEST
    static int s_iVisit = 0;
    static bool s_bAsked = false;
    s_iVisit++;
#endif
    StickPresses stick;
    bool bLeftTrigger = true, bRightTrigger = true;  // held until let go, as the stick
    Uint64 start = SDL_GetTicksNS(), last = start;
    for (;;) {
        bool a = false, b = false, bUp = false, bDown = false, bLeft = false, bRight = false, bPreviousTab = false, bNextTab = false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                movie::CloseMovie(background);
                return TitleResult::QUIT;
            }
            if (event.type == SDL_EVENT_GAMEPAD_ADDED && pPad == nullptr)
                pPad = SDL_OpenGamepad(event.gdevice.which);
            if (event.type == SDL_EVENT_GAMEPAD_REMOVED && pPad != nullptr && SDL_GetGamepadID(pPad) == event.gdevice.which) {
                SDL_CloseGamepad(pPad);
                pPad = nullptr;
            }
            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                switch (event.gbutton.button) {
                case SDL_GAMEPAD_BUTTON_SOUTH: case SDL_GAMEPAD_BUTTON_START: a = true; break;
                case SDL_GAMEPAD_BUTTON_EAST: case SDL_GAMEPAD_BUTTON_BACK: b = true; break;
                case SDL_GAMEPAD_BUTTON_DPAD_UP: bUp = true; break;
                case SDL_GAMEPAD_BUTTON_DPAD_DOWN: bDown = true; break;
                case SDL_GAMEPAD_BUTTON_DPAD_LEFT: bLeft = true; break;
                case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: bRight = true; break;
                default: break;
                }
            }
        }
        stick.Read(pPad, bLeft, bRight, bUp, bDown);
        auto trigger = [&](SDL_GamepadAxis axis, bool &bHeld) {
            bool bNow = pPad != nullptr && SDL_GetGamepadAxis(pPad, axis) > (bHeld ? 8000 : 16000), bPressed = bNow && !bHeld;
            bHeld = bNow;
            return bPressed;
        };
        bPreviousTab = trigger(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, bLeftTrigger);
        bNextTab = trigger(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, bRightTrigger);
        Uint64 now = SDL_GetTicksNS();
        float flSeconds = std::min(static_cast<float>(now - last) / 1e9f, 0.1f);
        last = now;
        float flSinceStart = static_cast<float>(now - start) / 1e9f, flInPhase = static_cast<float>(now - phaseStart) / 1e9f;
        flPressedFor = std::max(0.0f, flPressedFor - flSeconds);

        if (background.m_Step == movie::OpenStep::READY && movie::AdvanceMovie(background) && phase != Phase::LEAVING) {
            movie::RewindMovie(background);
            movie::StartMovie(background);
        }

#ifdef SETTINGS_TEST
        // Opens Settings, changes Text Speed, the sensitivity and the field of view, then the music's volume, and confirms. Reads the file back
        // and opens it again: what is shown then came from the disk. Then New Game as in the other tests.
        static int s_iOpened = 0;
        static size_t s_nPressedSteps = 0;
        static const char STEPS[] = "drdrddrrTddlll" "ddA.A";
        if (phase == Phase::MENU && flSinceStart > 3.0f && (s_iOpened == 0 || flInPhase > 1.0f)) {
            if (s_iOpened == 1)
                settings::Load();
            iFocus = s_iOpened < 2 ? SETTINGS : NEW_GAME;
            s_iOpened++;
            a = true;
        }
        if (phase == Phase::SETTINGS && s_iOpened == 1 && s_nPressedSteps < sizeof(STEPS) - 1 && flInPhase > 2.0f + 0.7f * static_cast<float>(s_nPressedSteps)) {
            char cStep = STEPS[s_nPressedSteps++];
            bUp = cStep == 'u', bDown = cStep == 'd', bLeft = cStep == 'l', bRight = cStep == 'r', bNextTab = cStep == 'T', a = cStep == 'A';
        }
        if (phase == Phase::SETTINGS && s_iOpened == 2)
            bNextTab = bNextTab || (s_nPressedSteps == sizeof(STEPS) - 1 && flInPhase > 3.0f && s_nPressedSteps++ > 0), b = flInPhase > 6.0f;
        if (phase == Phase::QUESTION) {
            iQuestionFocus = 0;
            a = true;
        }
#elif defined(TITLE_TEST)
        if (phase == Phase::DIFFICULTY) {
#ifdef DIFFICULTY_TEST
            // [Strong] picked, then Confirm.
            static constexpr struct { float m_flAt; char m_cPress; } STEPS[] = {{3, 'd'}, {5, 'a'}, {8, 'd'}, {10, 'a'}};
#else
            static constexpr struct { float m_flAt; char m_cPress; } STEPS[] = {{0.2f, 'd'}, {0.3f, 'd'}, {0.4f, 'a'}};
#endif
            static size_t s_nStep = 0;
            if (flInPhase < 0.1f)
                s_nStep = 0;
            if (s_nStep < std::size(STEPS) && flInPhase > STEPS[s_nStep].m_flAt) {
                bDown = STEPS[s_nStep].m_cPress == 'd';
                a = !bDown;
                s_nStep++;
            }
        }
#ifdef SAVE_TEST
        // The first title: New Game. The second to the fourth: Continue (main writes the save as an older build did before the third, and damages it before the fourth). The
        // fifth: New Game, whose question is left up 4 s and refused.
        if (phase == Phase::MENU && s_iVisit < 5 && flSinceStart > 3.0f) {
            iFocus = s_iVisit == 1 ? NEW_GAME : CONTINUE;
            a = true;
        }
        if (phase == Phase::MENU && s_iVisit == 5 && !s_bAsked && flSinceStart > 3.0f)
            a = s_bAsked = true;
        if (phase == Phase::QUESTION && flInPhase > 4.0f)
            b = true;
#else
        if (phase == Phase::MENU && flSinceStart > 3.0f)
            a = true;
#ifdef SEEN_TEST
        static int s_iSeenVisits = 0;  // New Game, then Continue
        if (phase == Phase::MENU && flSinceStart > 3.0f)
            iFocus = s_iSeenVisits++ == 0 ? NEW_GAME : CONTINUE;
#endif
#ifdef HELL_TEST
        // 99 Showdowns in Hell each time: its NEW seen first; over a save of its own New Game the first time, Continue the next.
        static int s_iHellVisit = 0;
        if (phase == Phase::MENU && flSinceStart > 3.0f) {
            iFocus = CHALLENGE;
            a = flSinceStart > 7.5f;
            s_iHellVisit += a;
        }
        if (phase == Phase::CHOICE) {
            iChoiceFocus = s_iHellVisit == 1 ? 1 : 0;
            a = flInPhase > 3.0f;
        }
#endif
        if (phase == Phase::QUESTION) {  // its save from the last run overwritten
            iQuestionFocus = 0;
            a = true;
#ifdef TUTORIAL_TEST
            a = iAsking != TUTORIAL || flInPhase > 3.0f;
#else
            if (iAsking == TUTORIAL)
                iQuestionFocus = 1;
#endif
        }
#endif
#endif
        if (phase == Phase::MENU && flSinceStart > FADE_IN) {
            if (bUp || bDown) {
                int iStep = bDown ? 1 : BUTTON_COUNT - 1, iNext = iFocus;
                do
                    iNext = (iNext + iStep) % BUTTON_COUNT;
                while (!Enabled(iNext, saves) && iNext != iFocus);
                if (iNext != iFocus) {
                    iFocus = iNext;
                    audio::PlaySound("FocusButton");
                }
            }
            if (a) {
                // Entering the bar rings its door bell (WB_Title's Continue: DoorBell as its pressed sound); the
                // other buttons click, and so does New Game while its question is to come.
                bool bAsks = iFocus == QUIT_GAME || (iFocus == NEW_GAME && saves.m_bStory), bPicks = iFocus == NEW_GAME && !bAsks, bChooses = iFocus == CHALLENGE && saves.m_bChallenge;
                audio::PlaySound(bAsks || bPicks || bChooses || iFocus == SETTINGS ? "ClickButton" : "DoorBell");
                flPressedFor = 0.12f;
                if (iFocus == CHALLENGE)
                    saves.m_bPressed = true;
                if (bChooses) {
                    phase = Phase::CHOICE;
                    phaseStart = now;
                    iChoiceFocus = 0;
                } else if (bAsks) {
                    phase = Phase::QUESTION;
                    phaseStart = now;
                    iAsking = iFocus;
                    iQuestionFocus = 1;
                } else if (bPicks) {
                    askTutorial(now);
                } else if (iFocus == SETTINGS) {
                    phase = Phase::SETTINGS;
                    phaseStart = now;
                    settings::Open(true);
                } else {
                    leave(iFocus == CONTINUE ? TitleResult::CONTINUE : TitleResult::CHALLENGE, now);
                }
            }
        } else if (phase == Phase::SETTINGS) {
            if (!settings::Update({a, b, bUp, bDown, bLeft, bRight, bPreviousTab, bNextTab}, flSeconds)) {
                phase = Phase::MENU;
                phaseStart = now;
            }
        } else if (phase == Phase::CHOICE) {  // WB_Title's ChallengeChoice
            if (bUp || bDown) {
                iChoiceFocus ^= 1;
                audio::PlaySound("FocusButton");
            }
            if (b) {
                audio::PlaySound("CancelSelected");
                phase = Phase::MENU;
            } else if (a && iChoiceFocus == 0) {
                audio::PlaySound("DoorBell");
                leave(TitleResult::CHALLENGE_CONTINUE, now);
            } else if (a) {
                audio::PlaySound("ClickButton");
                phase = Phase::QUESTION;
                phaseStart = now;
                iAsking = CHALLENGE;
                iQuestionFocus = 1;
            }
        } else if (phase == Phase::QUESTION) {
            bool bQuitting = iAsking == QUIT_GAME;
            if (bUp || bDown) {
                iQuestionFocus ^= 1;
                audio::PlaySound("FocusButton");
            }
            if (iAsking == TUTORIAL && (a || b)) {  // B is its No
                saves.m_bTutorial = a && iQuestionFocus == 0;
                audio::PlaySound("ClickButton");
                phase = Phase::DIFFICULTY;
                phaseStart = now;
                difficulty::Open(saves.m_iCoins, saves.m_iExperience);
            } else if (b) {
                audio::PlaySound("CancelSelected");
                phase = Phase::MENU;
            } else if (a) {
                phase = Phase::MENU;
                bool bYes = iQuestionFocus == 0;
                audio::PlaySound(bYes && iAsking == CHALLENGE ? "DoorBell" : "ClickButton");
                if (bYes && bQuitting) {
                    // CS_Title_Exit: the jingle over the song going down, 3 s to black, one of her goodbyes by itself.
                    static constexpr const char *GOODBYES[] = {"SYS_EXIT_000", "SYS_EXIT_010", "SYS_EXIT_020"};
                    audio::SetMusicVolume(0, 0.3f);
                    audio::PlaySound("me007");
                    pszLine = GOODBYES[(now / 1000000) % std::size(GOODBYES)];
                    audio::PlaySound(pszLine);
                    phase = Phase::GOODBYE;
                    phaseStart = now;
                    flSaidAt = 0;
                } else if (bYes && iAsking == CHALLENGE) {
                    leave(TitleResult::CHALLENGE, now);
                } else if (bYes) {
                    askTutorial(now);
                }
            }
        } else if (phase == Phase::DIFFICULTY) {  // OpenDifficultySelect, then StartNewGameWithDifficulty
            difficulty::Result result = difficulty::Update({a, b, bUp, bDown, bLeft, bRight}, flSeconds);
            if (result == difficulty::Result::BACK) {
                phase = Phase::MENU;
                phaseStart = now;
            } else if (result == difficulty::Result::CONFIRMED) {
                saves.m_bStrong = difficulty::Strong();
                leave(TitleResult::NEW_GAME, now);
            }
        } else if (phase == Phase::GOODBYE) {
            float flTyping = static_cast<float>(CountCharacters(Text(ui, pszLine))) / settings::CharactersPerSecond();  // (longer than her voice)
            if (flSaidAt <= 0 && flInPhase > std::max(GOODBYE_FADE, flTyping) && !audio::SoundPlaying(pszLine))
                flSaidAt = flInPhase;
            if (flSaidAt > 0 && flInPhase - flSaidAt >= GOODBYE_HOLD) {
                movie::CloseMovie(background);
                LeaveForDashboard();
            }
        } else if (phase == Phase::LEAVING) {
            // CS_Title_NewGame: "Abandon all despair, ye who enter here." types out at the top over the door's movie and
            // goes by itself; then the first event (main plays its comic). CS_Title_Continue's line does the same.
            int iLength = *pszLine != '\0' ? CountCharacters(Text(ui, pszLine)) : 0;
            flTyped += flSeconds * settings::CharactersPerSecond();
            if (a && flTyped < iLength)
                flTyped = static_cast<float>(iLength);
            float flDone = iLength == 0 ? 0 : static_cast<float>(iLength) / settings::CharactersPerSecond() + NEW_GAME_HOLD;
            // The level opens once the script's line is done, and the black is down.
            if (flInPhase > std::max(flDone, NEW_GAME_BLACK_AT + NEW_GAME_BLACK) && !audio::SoundPlaying(pszLine)) {
                movie::CloseMovie(background);
                return picked;
            }
        }

        glViewport(0, 0, screen::WIDE, screen::TALL);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        Begin2D();
        if (background.m_uTexture != 0) {
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
            DrawTexture(background.m_uTexture, 0, 0, 640, 480, 1, 1);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        }
        float flLeaving = phase == Phase::LEAVING ? static_cast<float>(now - phaseStart) / 1e9f : 0;
        float flShown = phase == Phase::LEAVING ? 1 - std::clamp(flLeaving / NEW_GAME_UI_FADE, 0.0f, 1.0f) : 1;
        float flFrameShown = phase == Phase::LEAVING ? 1 - std::clamp(flLeaving / NEW_GAME_FRAME_FADE, 0.0f, 1.0f) : 1;
        if (flShown > 0) {
            DrawMenu(ui, iFocus, flPressedFor > 0, flShown, saves);
            // Version top left (150, 150) and the copyright centred 270 in from the right and 190 up from the bottom, not over the frame.
            if (const UiFont *pSmall = FindFont(ui, SMALL_FONT)) {
                Colour light = LIGHT;
                light.m_flA *= flShown;
                DrawText(*pSmall, Text(ui, "SYS_VERSION_000"), U(150) - g_flSideRoom, U(150) + pSmall->m_flAscent, Align::LEFT, light);
                const std::string &rights = Text(ui, "SYS_COPYRIGHT");
                float flMiddle = std::min(U(1440 - 270), U(1440 - 150) - 4 - MeasureText(*pSmall, rights) / 2) + g_flSideRoom;
                DrawText(*pSmall, rights, flMiddle, U(1080 - 190) + (pSmall->m_flAscent - pSmall->m_flDescent) / 2, Align::CENTRE, light);
            }
            if (auto logo = ui.m_Pictures.find("logo"); logo != ui.m_Pictures.end())
                DrawPicture(ui, "logo", 320 - static_cast<float>(logo->second.m_iWidth) / 2, U(540 - 150) - static_cast<float>(logo->second.m_iHeight) / 2,
                            flShown);
        }
        if (flFrameShown > 0)
            if (auto frame = ui.m_Pictures.find("frame"); frame != ui.m_Pictures.end())
                DrawScreenFrame(frame->second.m_Texture, flFrameShown);
        if (phase == Phase::LEAVING) {
            // The black under the line (the dialogue is a widget of its own, over the title's).
            float flFade = Smooth((flInPhase - NEW_GAME_BLACK_AT) / NEW_GAME_BLACK);
            if (flFade > 0)
                DrawRectangle(0, 0, 640, 480, {0, 0, 0, flFade});
            if (const UiFont *pMain24 = FindFont(ui, "main24"); pMain24 != nullptr && *pszLine != '\0')
                DrawText(*pMain24, Text(ui, pszLine), 320, U(150 + 25) + pMain24->m_flAscent, Align::CENTRE, {1, 1, 1, 1}, {0, 0, 0, 0.8f},
                         static_cast<int>(flTyped), SPOKEN_SLANT);
        }
        if (phase == Phase::SETTINGS)
            settings::Draw(ui);
        if (phase == Phase::DIFFICULTY)
            difficulty::Draw(ui);
        if (phase == Phase::QUESTION && iAsking == TUTORIAL)
            DrawQuestion(ui, "TUT_ASK", iQuestionFocus, "TUT_ASK_YES", "TUT_ASK_NO");
        else if (phase == Phase::QUESTION)
            DrawQuestion(ui, iAsking == QUIT_GAME ? "SYS_05BTN_TTL_090" : iAsking == CHALLENGE ? "SYS_05BTN_TTL_081" : "SYS_05BTN_TTL_080", iQuestionFocus);
        if (phase == Phase::CHOICE)
            DrawQuestion(ui, BUTTONS[CHALLENGE], iChoiceFocus, BUTTONS[CONTINUE], BUTTONS[NEW_GAME]);
        if (phase == Phase::GOODBYE) {
            DrawRectangle(0, 0, 640, 480, {0, 0, 0, std::min(1.0f, flInPhase / GOODBYE_FADE)});
            if (const UiFont *pMain24 = FindFont(ui, "main24"))
                DrawText(*pMain24, Text(ui, pszLine), 320, U(25) + pMain24->m_flAscent, Align::CENTRE, {1, 1, 1, 1}, {0, 0, 0, 0.8f},
                         static_cast<int>(1 + flInPhase * settings::CharactersPerSecond()), SPOKEN_SLANT);
        }
        if (flSinceStart < FADE_IN)
            DrawRectangle(0, 0, 640, 480, {0, 0, 0, 1 - Smooth(flSinceStart / FADE_IN)});
        End2D();
        if (g_fnMemoryOverlay != nullptr)
            g_fnMemoryOverlay();
        SDL_GL_SwapWindow(pWindow);
    }
}
