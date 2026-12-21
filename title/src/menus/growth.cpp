// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "menus/growth.hpp"
#include "graphics/screen.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "system/audio.hpp"
#include "menus/help.hpp"
#include "menus/intro.hpp"
#include "game/match.hpp"

namespace {

// WB_GameOver and WB_GameOver_Gauge's Blueprints: 0.2 s, then a point of experience every 0.05 s; 0.2 s after the last
// one the OK button. The animations: FadeIn 0.5 s (its picture 0.2 s), LevelUp 0.2 s at half speed, a row's FadeIn 0.2 s.
constexpr float START_WAIT = 0.2f, POINT_SECONDS = 0.05f, OK_WAIT = 0.2f, FADE_IN = 0.5f, FADE_OUT = 0.5f, LEVEL_FADE = 0.4f, ROW_FADE = 0.2f;

// UMG units on the 1440-wide screen. The column (VerticalBox_67) is centred, its top 200 over the middle; the gauge is
// 100 above that and 760 wide, the rows under it 70 in.
constexpr float LEFT = 720 - 380, TOP = 540 - 200 - 100, RIGHT = LEFT + 760;
constexpr float ROWS_LEFT = LEFT + 70, ROWS_TOP = TOP + 200, ROW_HEIGHT = 51, VALUES = 150;

constexpr int ROWS = 5;
constexpr const char *ROW_KEYS[ROWS] = {"SYS_05BTN_MNU_020", "SYS_05BTN_MNU_021", "SYS_05BTN_MNU_022", "SYS_05BTN_MNU_023", "SYS_05BTN_MNU_024"};

int RowValue(int iLevel, int iRow)
{
    const match::PlayerStatus &s = match::StatusAt(iLevel);
    const int aValues[ROWS] = {s.m_iAlcoholMax, s.m_iLives, s.m_iStartTricks, s.m_iHandLimit, s.m_iSouls};
    return aValues[iRow];
}

// A font drawn at another size than it was baked at.
void DrawScaled(const UiFont &font, const std::string &text, float x, float flBaseline, float flScale, Align align, Colour colour)
{
    glPushMatrix();
    glTranslatef(x, flBaseline, 0);
    glScalef(flScale, flScale, 1);
    DrawText(font, text, 0, 0, align, colour);
    glPopMatrix();
}

}  // namespace

void LoadGauge(const EventPack &pack, GaugePictures &pictures)
{
    pack.Load("expbase", pictures.m_Base);
    pack.Load("expfill", pictures.m_Fill);
    pack.Load("expglass", pictures.m_Glass);
}

void DrawLevelGauge(const Ui &ui, const GaugePictures &pictures, int iExperience, int iLevel, float x, float y, float a, float flFlash)
{
    constexpr float BAR_WIDTH = 640, BAR_HEIGHT = 60;
    const float flLeft = x + 120, flTop = y + 125;
    const match::PlayerStatus status = match::StatusAt(iLevel);
    int into = iLevel == match::PLAYER_LEVELS ? status.m_iToNext : iExperience - match::ExperienceFor(iLevel);
    const UiFont *pScore = FindFont(ui, "score"), *pHeading = FindFont(ui, "heading38"), *pSmall = FindFont(ui, "small");

    // The bar, its fill (FillColorAndOpacity (0, 0.5, 1)) cut at the part reached, "into / next" in black.
    DrawTexture(pictures.m_Base.m_Texture, U(flLeft), U(flTop), U(BAR_WIDTH), U(BAR_HEIGHT), 1, 1, {1, 1, 1, a});
    float flPart = status.m_iToNext > 0 ? static_cast<float>(into) / static_cast<float>(status.m_iToNext) : 1;
    DrawTexture(pictures.m_Fill.m_Texture, U(flLeft), U(flTop), U(BAR_WIDTH) * flPart, U(BAR_HEIGHT), flPart, 1, {0, 0xBC / 255.0f, 1, a});
    if (pSmall != nullptr)
        DrawText(*pSmall, std::to_string(into) + " / " + std::to_string(status.m_iToNext), U(flLeft + (BAR_WIDTH - 45) / 2),
                 std::round(U(flTop + BAR_HEIGHT / 2) + (pSmall->m_flAscent - pSmall->m_flDescent) / 2), Align::CENTRE, {0, 0, 0, a});
    DrawTexture(pictures.m_Glass.m_Texture, U(x), U(y), U(200), U(200), 1, 1, {1, 1, 1, a});

    // "LEVEL", the level (Amarante 82.5, #00FF96), "/ 20": in a row centred on the gauge, their bottoms together.
    if (pScore != nullptr && pHeading != nullptr) {
        constexpr float WORD = 30.0f / 38, NUMBER = 82.5f / 67.5f, MAXIMUM = 33.0f / 67.5f;
        const std::string &word = Text(ui, "SYS_05BTN_MNU_015");
        std::string number = std::to_string(iLevel), most = "/" + std::to_string(match::PLAYER_LEVELS);
        float flW0 = MeasureText(*pHeading, word) * WORD, flW1 = MeasureText(*pScore, number) * NUMBER, flW2 = MeasureText(*pScore, most) * MAXIMUM;
        float flAt = U(x + 380) - (flW0 + flW1 + flW2 + U(20)) / 2, flBaseline = U(flTop - 12);
        DrawScaled(*pHeading, word, flAt, flBaseline, WORD, Align::LEFT, {1, 1, 1, a});
        DrawScaled(*pScore, number, flAt + flW0 + U(10), flBaseline, NUMBER, Align::LEFT, {0, 1, 0x96 / 255.0f, a * flFlash});
        DrawScaled(*pScore, most, flAt + flW0 + flW1 + U(20), flBaseline, MAXIMUM, Align::LEFT, {1, 1, 1, a});
    }
}

namespace {

struct Growth {
    const Ui &m_Ui;
    EventPicture m_Frame, m_Arrow, m_Line;
    GaugePictures m_Gauge;
    float m_flClock = 0;
    int m_iExperience = 0, m_iLevel = 1;
    float m_flLevelAt = -10;
    struct Row {
        int m_iBefore = 0, m_iNow = 0;
        float m_flAt = 0;
    } m_aRows[ROWS];
    bool m_bCounting = false, m_bDone = false;
    float m_flOkAt = -1, m_flOutAt = -1;
    bool m_bEnding = false;       // after an ending: Title Screen and Continue instead of OK
    const char *m_pszRetryKey = nullptr;
    int m_iFocus = 0;             // 0 Title Screen, 1 the retry
};

void Draw(const Growth &g, bool bFadeIn)
{
    const Ui &ui = g.m_Ui;
    glViewport(0, 0, screen::WIDE, screen::TALL);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    Begin2D();
    float flIn = bFadeIn ? Smooth(g.m_flClock / FADE_IN) : 1, flOut = g.m_flOutAt >= 0 ? Smooth((g.m_flClock - g.m_flOutAt) / FADE_OUT) : 0;
    float a = flIn * (1 - flOut), flGrown = 1 + 0.06f * (1 - flIn) + 0.06f * flOut;
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glTranslatef(320, 240, 0);
    glScalef(flGrown, flGrown, 1);
    glTranslatef(-320, -240, 0);
    DrawScreenFrame(g.m_Frame.m_Texture, a);

    const UiFont *pText = FindFont(ui, "main24plain");
    DrawLevelGauge(ui, g.m_Gauge, g.m_iExperience, g.m_iLevel, LEFT, TOP, a, 0.25f + 0.75f * Smooth((g.m_flClock - g.m_flLevelAt) / LEVEL_FADE));
    help::DrawMark(ui, RIGHT - 51, TOP + 60, 102, true, a);  // (over the gauge's right end)

    // The rows: the name, the value before (grey once it rose), the arrow and the value now (green), a line under each.
    for (int i = 0; pText != nullptr && i < ROWS; i++) {
        const Growth::Row &row = g.m_aRows[i];
        float flShown = Smooth((g.m_flClock - row.m_flAt) / ROW_FADE), o = a * flShown;
        float y = U(ROWS_TOP + ROW_HEIGHT * static_cast<float>(i) + 10 * (1 - flShown));
        float flBaseline = std::round(y + U(ROW_HEIGHT - 4) / 2 + (pText->m_flAscent - pText->m_flDescent) / 2);
        DrawText(*pText, Text(ui, ROW_KEYS[i]), U(ROWS_LEFT), flBaseline, Align::LEFT, {1, 1, 1, o});
        Colour grey{0xA5 / 255.0f, 0xA0 / 255.0f, 0xA5 / 255.0f, o};
        DrawText(*pText, std::to_string(row.m_iBefore), U(RIGHT - VALUES), flBaseline, Align::LEFT, grey);
        if (row.m_iNow != row.m_iBefore) {
            DrawTexture(g.m_Arrow.m_Texture, U(RIGHT - VALUES / 2 - 5), y + U((ROW_HEIGHT - 4) / 2 - 5), U(10), U(10), 1, 1, {1, 1, 1, o});
            DrawText(*pText, std::to_string(row.m_iNow), U(RIGHT), flBaseline, Align::RIGHT, {0, 1, 0x97 / 255.0f, o});
        }
        DrawTexture(g.m_Line.m_Texture, U(ROWS_LEFT), y + U(ROW_HEIGHT - 4), U(RIGHT - ROWS_LEFT), U(4), 1, 1, {1, 1, 1, o});
    }

    // WB_LevelUpOk: "OK", 200 under the middle (here below the rows, as there).
    const UiFont *pLabel = FindFont(ui, "main28");
    if (g.m_flOkAt >= 0 && pLabel != nullptr && !g.m_bEnding) {
        float o = a * Smooth((g.m_flClock - g.m_flOkAt) / 0.2f), w = U(469.5f), h = U(81.5f), y = std::round(U(540 + 200 + 6) - h / 2);
        DrawImage(ui, "Bacchus_GUI_05_AcceptBUTTON_Base_Button_Hovered", 320 - w / 2, y, w, h, {1, 1, 1, o});
        DrawText(*pLabel, Text(ui, "SYS_05BTN_MNU_060"), 320, std::round(y + h / 2 + (pLabel->m_flAscent - pLabel->m_flDescent) / 2), Align::CENTRE, {1, 1, 1, o});
    }
    if (g.m_flOkAt >= 0 && pLabel != nullptr && g.m_bEnding) {
        // The ending's choice: "Title Screen" and the retry, side by side where the OK was (the focused one lit).
        float o = a * Smooth((g.m_flClock - g.m_flOkAt) / 0.2f), w = U(440), h = U(81.5f), y = std::round(U(540 + 200 + 6) - h / 2);
        int iCount = g.m_pszRetryKey != nullptr ? 2 : 1;
        for (int i = 0; i < iCount; i++) {
            float x = 320 + (iCount == 1 ? 0 : (i == 0 ? -1 : 1) * U(240)) - w / 2;
            DrawImage(ui, g.m_iFocus == i ? "Bacchus_GUI_05_AcceptBUTTON_Base_Button_Hovered" : "Bacchus_GUI_05_AcceptBUTTON_Base_Button_Normal", x, y, w, h,
                      {1, 1, 1, o});
            DrawText(*pLabel, Text(ui, i == 0 ? "SYS_05BTN_END_000" : g.m_pszRetryKey), x + w / 2,
                     std::round(y + h / 2 + (pLabel->m_flAscent - pLabel->m_flDescent) / 2), Align::CENTRE, {1, 1, 1, o});
        }
    }
    glPopMatrix();
    if (g.m_bCounting)
        DrawSkipButton(ui, a, 190, 170);
    help::Draw(ui);
    End2D();
}

} // namespace

bool RunGrowth(SDL_Window *pWindow, const Ui &ui, SDL_Gamepad *&pPad, const EventPack &pack, int iExperience, int iGained, bool bFadeIn, bool *pbRetry,
               const char *pszRetryKey)
{
    Growth g{ui};
    g.m_bEnding = pbRetry != nullptr;
    g.m_pszRetryKey = pszRetryKey;
    if (pbRetry != nullptr)
        *pbRetry = false;
    pack.Load("frame", g.m_Frame);
    LoadGauge(pack, g.m_Gauge);
    pack.Load("exparrow", g.m_Arrow);
    pack.Load("soulline", g.m_Line);
    g.m_iExperience = std::min(iExperience, match::MaxExperience());
    int iTarget = std::min(iExperience + std::max(0, iGained), match::MaxExperience());
    g.m_iLevel = match::LevelAt(g.m_iExperience);
    float flReady = (bFadeIn ? FADE_IN : 0) + START_WAIT;
    for (int i = 0; i < ROWS; i++) {
        g.m_aRows[i].m_iBefore = g.m_aRows[i].m_iNow = RowValue(g.m_iLevel, i);
        g.m_aRows[i].m_flAt = flReady;
    }

    auto levelUp = [&g](int iLevel) {
        g.m_iLevel = iLevel;
        g.m_flLevelAt = g.m_flClock;
        bool bRose = false;
        for (int i = 0; i < ROWS; i++) {
            int iValue = RowValue(iLevel, i);
            if (iValue != g.m_aRows[i].m_iNow) {
                g.m_aRows[i].m_iNow = iValue;
                g.m_aRows[i].m_flAt = g.m_flClock;
                bRose = true;
            }
        }
        audio::PlaySound("LevelUp");
        audio::PlaySound("LevelCountUp");
        if (bRose)
            audio::PlaySound("StatUp");
    };

    bool bGoing = true, bQuit = false;
    float flNextPoint = flReady, flFinishedAt = -1;
    Uint64 last = SDL_GetTicksNS();
    while (bGoing) {
        bool a = false, b = false, y = false;
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                bQuit = true;
                bGoing = false;
            }
            if (event.type == SDL_EVENT_GAMEPAD_ADDED && pPad == nullptr)
                pPad = SDL_OpenGamepad(event.gdevice.which);
            if (event.type == SDL_EVENT_GAMEPAD_REMOVED && pPad != nullptr && SDL_GetGamepadID(pPad) == event.gdevice.which) {
                SDL_CloseGamepad(pPad);
                pPad = nullptr;
            }
            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH)
                a = true;
            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.button == SDL_GAMEPAD_BUTTON_NORTH)
                y = true;
            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && event.gbutton.button == SDL_GAMEPAD_BUTTON_EAST)
                b = true;
            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN && g.m_bEnding && g.m_pszRetryKey != nullptr && g.m_flOkAt >= 0 && g.m_flOutAt < 0 &&
                (event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_LEFT || event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT)) {
                int iTo = event.gbutton.button == SDL_GAMEPAD_BUTTON_DPAD_RIGHT ? 1 : 0;
                if (iTo != g.m_iFocus) {
                    g.m_iFocus = iTo;
                    audio::PlaySound("FocusButton");
                }
            }
        }
        Uint64 now = SDL_GetTicksNS();
        float flPassed = std::min(static_cast<float>(now - last) / 1e9f, 0.1f);
        g.m_flClock += flPassed;
        last = now;
#ifdef TITLE_TEST
        // Unattended: OK two seconds after it shows.
        a = a || (g.m_flOkAt >= 0 && g.m_flClock - g.m_flOkAt > 2);
#ifdef RETRY_TEST
        if (g.m_bEnding && g.m_pszRetryKey != nullptr)
            g.m_iFocus = g.m_flClock - g.m_flOkAt > 1 ? 1 : 0;  // the retry is taken after a second on the title button
#endif
#endif

#ifdef HELP_TEST
        if (float flSince = g.m_flClock - g.m_flOkAt; g.m_flOkAt >= 0) {  // Y two seconds after the OK, the note closed after five, OK after eight
            help::SetSeen(help::Kind::LEVEL, true);
            auto at = [&](float t) { return flSince >= t && flSince - flPassed < t; };
            y = at(2);
            a = at(5) || at(8);
        }
#endif

        if (!g.m_bDone && g.m_flClock >= flReady) {
            g.m_bCounting = true;
            if (a) {  // SkipToEnd: straight to the total, the rises told once
                a = false;
                audio::PlaySound("ClickButton");
                g.m_iExperience = iTarget;
                if (int iLevel = match::LevelAt(iTarget); iLevel != g.m_iLevel)
                    levelUp(iLevel);
            }
            while (g.m_iExperience < iTarget && g.m_flClock >= flNextPoint) {
                g.m_iExperience++;
                flNextPoint += POINT_SECONDS;
                if (g.m_iLevel < match::PLAYER_LEVELS && g.m_iExperience >= match::ExperienceFor(g.m_iLevel + 1))
                    levelUp(g.m_iLevel + 1);
            }
            if (g.m_iExperience >= iTarget) {
                g.m_bDone = true;
                g.m_bCounting = false;
                flFinishedAt = g.m_flClock;
                audio::StopSound("ExpGauge_Loop");
                audio::PlaySound("ExpGauge_Stop");
            } else if (!audio::SoundPlaying("ExpGauge_Loop")) {
                audio::PlaySound("ExpGauge_Loop");
            }
        }
        if (g.m_bDone && g.m_flOkAt < 0 && g.m_flClock - flFinishedAt >= OK_WAIT)
            g.m_flOkAt = g.m_flClock;
        // The first growth screen explains the LEVEL ("Your liver evolves!!!"), half a second after the OK is there.
        if (help::Showing()) {
            help::Update(a, b || y, flPassed);
            a = false;
        } else if (g.m_flOkAt >= 0 && g.m_flOutAt < 0 && !help::Seen(help::Kind::LEVEL)) {
            a = false;
            if (g.m_flClock - g.m_flOkAt >= 0.5f)
                help::Open(help::Kind::LEVEL, ui, pack);
        } else if (y && g.m_flOutAt < 0) {
            help::Open(help::Kind::LEVEL, ui, pack);  // WB_GameOver_Gauge's "?"
        }
        if (a && g.m_flOkAt >= 0 && g.m_flOutAt < 0) {
            audio::PlaySound("ClickButton");
            g.m_flOutAt = g.m_flClock;
            if (g.m_bEnding && g.m_iFocus == 1 && pbRetry != nullptr)
                *pbRetry = true;
        }
        if (g.m_flOutAt >= 0 && g.m_flClock - g.m_flOutAt >= FADE_OUT)
            bGoing = false;
        Draw(g, bFadeIn);
        if (g_fnComicOverlay != nullptr)
            g_fnComicOverlay();
        SDL_GL_SwapWindow(pWindow);
    }
    audio::StopSound("ExpGauge_Loop");
    glFinish();  // the GPU done with them before they go
    for (EventPicture *pPicture : {&g.m_Frame, &g.m_Gauge.m_Base, &g.m_Gauge.m_Fill, &g.m_Arrow, &g.m_Gauge.m_Glass, &g.m_Line})
        EventPack::Free(*pPicture);
    return !bQuit;
}
