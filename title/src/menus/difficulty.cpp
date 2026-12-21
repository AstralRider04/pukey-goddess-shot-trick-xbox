// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "menus/difficulty.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "system/audio.hpp"
#include "game/event.hpp"
#include "menus/growth.hpp"
#include "menus/intro.hpp"
#include "game/match.hpp"

namespace difficulty {
namespace {

constexpr float FADE_IN = 0.2f;
// WB_DifficultySelect's focus: the two cards, Confirm, Back.
enum { STRAIGHT, STRONG, CONFIRM, BACK };

struct Screen {
    int m_iCoins = 0, m_iExperience = 0;
    int m_iFocus = STRAIGHT;
    bool m_bStrong = false;
    float m_flSeconds = 0;
    EventPicture m_Frame, m_Head, m_Coin, m_Line;
    GaugePictures m_Gauge;
} g_Screen;

void ForEachPicture(void (*fnAct)(EventPicture &))
{
    for (EventPicture *p : {&g_Screen.m_Frame, &g_Screen.m_Head, &g_Screen.m_Coin, &g_Screen.m_Line, &g_Screen.m_Gauge.m_Base, &g_Screen.m_Gauge.m_Fill, &g_Screen.m_Gauge.m_Glass})
        fnAct(*p);
}

void Focus(int iTo)
{
    if (iTo != g_Screen.m_iFocus)
        audio::PlaySound("FocusButton");
    g_Screen.m_iFocus = iTo;
}

// The left panel, 734 units wide: the coins, the LEVEL's gauge, the four rows.
void DrawPreview(const Ui &ui, float v)
{
    DrawTexture(g_Screen.m_Coin.m_Texture, U(-42), U(10 + 107.5f * 0.05f), U(456 * 0.9f), U(107.5f * 0.9f), 1, 1, {1, 1, 1, v});
    if (const UiFont *pScore = FindFont(ui, "score")) {  // Amarante 40.5, as in the bar
        glPushMatrix();
        glTranslatef(U(-42 + 228 * 0.9f), U(10 + 107.5f * 0.05f + 78 * 0.9f), 0);
        glScalef(0.54f, 0.54f, 1);
        DrawText(*pScore, std::to_string(g_Screen.m_iCoins), 0, 0, Align::CENTRE, {1, 1, 1, v});
        glPopMatrix();
    }
    int iLevel = match::LevelAt(g_Screen.m_iExperience);
    glPushMatrix();
    glTranslatef(U(3), U(132.5f), 0);
    glScalef(0.96f, 0.96f, 1);
    DrawLevelGauge(ui, g_Screen.m_Gauge, std::min(g_Screen.m_iExperience, match::MaxExperience()), iLevel, 0, 0, v, 1);
    glPopMatrix();
    const UiFont *pFont = FindFont(ui, "main28");
    if (pFont == nullptr)
        return;
    const match::PlayerStatus status = match::StatusAt(iLevel);
    const std::pair<const char *, int> aRows[] = {{"SYS_05BTN_MNU_020", status.m_iAlcoholMax}, {"SYS_05BTN_MNU_021", status.m_iLives},
                                                 {"SYS_05BTN_MNU_022", status.m_iStartTricks}, {"SYS_05BTN_MNU_023", status.m_iHandLimit}};
    float y = 322.5f;
    for (const auto &[key, value] : aRows) {
        y += 6;
        DrawText(*pFont, Text(ui, key), U(68), RowBaseline(*pFont, y, 54), Align::LEFT, {1, 1, 1, v});
        DrawText(*pFont, std::to_string(value), U(660), RowBaseline(*pFont, y, 54), Align::RIGHT, {1, 1, 1, v});
        DrawTexture(g_Screen.m_Line.m_Texture, U(68), U(y + 54), U(592), U(4), 1, 1, {1, 1, 1, v});
        y += 58;
    }
}

// WB_DifficultyCard: the plate, the box with its check when chosen, the name on its band, the text. The one not chosen is at
// UnselectedContentOpacity 0.55, its band BandColorUnselected (0.35, linear).
void DrawCard(const Ui &ui, int iCard, float x, float y, float w, float v)
{
    constexpr float H = 283;
    bool bChosen = g_Screen.m_bStrong == (iCard == STRONG);
    float o = v * (bChosen ? 1 : 0.55f), flBand = bChosen ? 1 : 0.627f;
    DrawImage(ui, "daialgue_0316", U(x), U(y), U(w), U(H), {1, 1, 1, o});
    DrawImage(ui, "checkbox_box", U(x + 65), U(y + 41), U(46), U(46), {1, 1, 1, o});
    if (bChosen)
        DrawImage(ui, "T_CardCheck", U(x + 65 + 23 + 14 - 40), U(y + 41 + 23 - 22 - 31.5f), U(80), U(63), {1, 1, 1, o});
    float flLeft = x + 65 + 46 + (IsWidescreen() ? 84 : 40), flRight = x + w - 8 - (IsWidescreen() ? 132 : 60);
    DrawImage(ui, "DialogueBox_Obi_White", U(flLeft), U(y + 43), U(flRight - flLeft), U(38), {flBand, flBand, flBand, o});
    if (const UiFont *pFont = FindFont(ui, "small"))
        DrawText(*pFont, Text(ui, iCard == STRONG ? "SYS_SELECT_DIFFICULTY_02_TITLE" : "SYS_SELECT_DIFFICULTY_01_TITLE"), U((flLeft + flRight) / 2),
                 RowBaseline(*pFont, y + 43, 38), Align::CENTRE, {0, 0, 0, o});
    if (const UiFont *pFont = FindFont(ui, "main24plain")) {
        constexpr float SIZE = 23.5f / 24;
        float flTop = 0;
        glPushMatrix();
        glTranslatef(U(x + 72), U(y + 111), 0);
        glScalef(SIZE, SIZE, 1);
        for (const std::string &line : WrapText(*pFont, Text(ui, iCard == STRONG ? "SYS_SELECT_DIFFICULTY_02_TEXT" : "SYS_SELECT_DIFFICULTY_01_TEXT"), U(w - 80) / SIZE)) {
            DrawText(*pFont, line, 0, std::round(flTop + pFont->m_flAscent), Align::LEFT, {1, 1, 1, o});
            flTop += pFont->m_flLineHeight * 0.8f;
        }
        glPopMatrix();
    }
    if (g_Screen.m_iFocus == iCard)  // NavButton hovered: white at 0.05
        DrawRectangle(U(x), U(y), U(w), U(H), {1, 1, 1, 0.05f * v});
}

} // namespace

void Open(int iCoins, int iExperience)
{
    g_Screen = Screen();
    g_Screen.m_iCoins = iCoins;
    g_Screen.m_iExperience = iExperience;
    match::SetLevel(1);  // (the challenge's level would be [Strong] by itself)
    match::SetStrong(false);
    audio::PlaySound("Opendialog");
    EventPack pack;
    audio::LockDisc();
    if (pack.Open(DataPath("event.pkl"))) {
        pack.Load("frame", g_Screen.m_Frame);
        pack.Load("noteshead", g_Screen.m_Head);
        pack.Load("moneyobi", g_Screen.m_Coin);
        pack.Load("soulline", g_Screen.m_Line);
        LoadGauge(pack, g_Screen.m_Gauge);
    } else {
        std::printf("difficulty: without its pictures\n");
    }
    audio::UnlockDisc();
}

Result Update(const Input &input, float flSeconds)
{
    g_Screen.m_flSeconds += flSeconds;
    if (input.m_bUp)
        Focus(g_Screen.m_iFocus >= CONFIRM ? STRONG : STRAIGHT);
    else if (input.m_bDown)
        Focus(g_Screen.m_iFocus == STRAIGHT ? STRONG : std::max(g_Screen.m_iFocus, static_cast<int>(CONFIRM)));
    else if (input.m_bRight && g_Screen.m_iFocus == CONFIRM)
        Focus(BACK);
    else if (input.m_bLeft && g_Screen.m_iFocus == BACK)
        Focus(CONFIRM);
    Result result = Result::OPEN;
    if (input.m_bB || (input.m_bA && g_Screen.m_iFocus == BACK)) {
        audio::PlaySound("CancelSelected");
        result = Result::BACK;
    } else if (input.m_bA && g_Screen.m_iFocus == CONFIRM) {
        audio::PlaySound("DoorBell");  // (OnDifficultySelected)
        result = Result::CONFIRMED;
    } else if (input.m_bA) {
        audio::PlaySound("ClickButton");
        g_Screen.m_bStrong = g_Screen.m_iFocus == STRONG;
        match::SetStrong(g_Screen.m_bStrong);
    }
    if (result != Result::OPEN) {
        glFinish();  // the GPU done with them before they go
        ForEachPicture(EventPack::Free);
    }
    return result;
}

bool Strong() { return g_Screen.m_bStrong; }

// In the PC's units: 1920 across the wide screen from -240, 1440 across the 4:3 one, where both columns are narrower.
void Draw(const Ui &ui)
{
    float v = Smooth(g_Screen.m_flSeconds / FADE_IN);
    const bool bWide = IsWidescreen();
    DrawRectangle(-g_flSideRoom, 0, 640 + 2 * g_flSideRoom, 480, {0, 0, 0, 0.8f * v});
    if (g_Screen.m_Frame.m_Texture != 0)
        DrawScreenFrame(g_Screen.m_Frame.m_Texture, v);
    if (g_Screen.m_Head.m_Texture != 0)
        DrawTexture(g_Screen.m_Head.m_Texture, U(720 - 883 / 2.0f), 0, U(883), U(226), 1, 1, {1, 1, 1, v});
    if (const UiFont *pFont = FindFont(ui, "heading38"))
        DrawText(*pFont, Text(ui, "SYS_SELECT_DIFFICULTY"), U(720), U(28) + pFont->m_flAscent, Align::CENTRE, {0x2C / 255.0f, 0xCD / 255.0f, 0x84 / 255.0f, v});

    constexpr float TOP = 187;
    float flLeft = bWide ? 140 - 240.0f : 150.0f, flScale = bWide ? 1.0f : 0.72f;
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glTranslatef(U(flLeft), U(TOP + (bWide ? 0.0f : 80.0f)), 0);
    glScalef(flScale, flScale, 1);
    DrawPreview(ui, v);
    glPopMatrix();

    float x = bWide ? 910 - 240.0f : 690.0f, w = bWide ? 836.0f : 620.0f;
    DrawCard(ui, STRAIGHT, x, TOP, w, v);
    DrawCard(ui, STRONG, x, TOP + 283 + 30, w, v);

    DrawPlainButton(ui, "SYS_05BTN_SET_051", bWide ? 692 - 240.0f : 380.0f, 808, 460, 84, g_Screen.m_iFocus == CONFIRM, v);
    float flBack = bWide ? 1325 - 240.0f : 960.0f, flBackWidth = bWide ? 452.0f : 350.0f;
    DrawPlainButton(ui, "SYS_05BTN_SET_052", flBack, 852, flBackWidth, 80, g_Screen.m_iFocus == BACK, v);
    DrawButtonGlyph(ui, "glyph28", SDL_GAMEPAD_BUTTON_EAST, U(flBack + flBackWidth - 14 - 44), U(852 + 80 - 26), v);
}

} // namespace difficulty
