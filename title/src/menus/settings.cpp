// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "menus/settings.hpp"

#include <GL/gl.h>
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <xodk.hpp>

#include "system/audio.hpp"
#include "game/event.hpp"

namespace saves = xodk::console::saves;
namespace safe_save = xodk::runtime::files::safe_save;

namespace settings {
namespace {
// A row of the screen: its text, the value's name in the file, its range and step.
struct Row {
    const char *m_pszText, *m_pszName;
    int Values::*m_iValue;
    int m_iLow, m_iHigh, m_iStep;
    const char *const *m_pszChoices;  // the texts of its values, or null for a slider
};
constexpr const char *SPEEDS[] = {"SYS_05BTN_SET_084", "SYS_05BTN_SET_085", "SYS_05BTN_SET_086", "SYS_05BTN_SET_087"};
constexpr const char *OFF_ON[] = {"SYS_05BTN_SET_038", "SYS_05BTN_SET_037"};
constexpr Row ROWS[] = {
    // General Settings: the left column, then the right.
    {"SYS_05BTN_SET_ADD_000", "SpecialEffects", &Values::m_iEffects, 0, 1, 1, OFF_ON},
    {"SYS_05BTN_SET_034", "TextSpeed", &Values::m_iTextSpeed, 0, 3, 1, SPEEDS},
    {"Gamma", "Gamma", &Values::m_iGamma, 70, 200, 10, nullptr},
    {"SYS_05BTN_SET_035", "CameraSensitivity", &Values::m_iSensitivity, 1, 10, 1, nullptr},
    {"SYS_05BTN_SET_036", "InvertCamera", &Values::m_iInvert, 0, 1, 1, OFF_ON},
    {"SYS_05BTN_SET_ADD_010", "ExplorationFov", &Values::m_iFov, 70, 110, 5, nullptr},
    {"SYS_05BTN_SET_ADD_020", "MovementSpeed", &Values::m_iWalk, 50, 130, 10, nullptr},
    // Sound Settings.
    {"SYS_05BTN_SET_040", "MasterVolume", &Values::m_iMaster, 0, 100, 10, nullptr},
    {"SYS_05BTN_SET_041", "MusicVolume", &Values::m_iMusic, 0, 100, 10, nullptr},
    {"SYS_05BTN_SET_042", "SoundVolume", &Values::m_iSound, 0, 100, 10, nullptr},
    {"SYS_05BTN_SET_043", "VoiceVolume", &Values::m_iVoice, 0, 100, 10, nullptr},
};
// Each tab: its first row, how many are in the left column, how many in all.
struct Tab {
    const char *m_pszText, *m_pszDescription;
    int m_iFirst, m_iLeft, m_iCount;
};
constexpr Tab TABS[2] = {{"SYS_05BTN_SET_010", "SYS_05BTN_SET_020", 0, 3, 7}, {"SYS_05BTN_SET_011", "SYS_05BTN_SET_021", 7, 2, 4}};
constexpr const char *LINES[] = {"SYS_SETTINGS_000", "SYS_SETTINGS_010", "SYS_SETTINGS_020", "SYS_SETTINGS_030"};
// The steps of the camera's sensitivity, as the PC's; ours is tuned for its first, 0.6.
constexpr float SENSITIVITY[10] = {0.2f, 0.4f, 0.6f, 0.8f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f, 2.5f};
constexpr float FADE = 0.25f;

Values g_Values;

// The screen: what is being changed, and where the focus is: 0 Default, then the tab's rows, then Confirm and Back.
struct Screen {
    Values m_Changed;
    int m_iTab = 0, m_iFocus = 1;
    bool m_bAsking = false, m_bClosing = false;
    int m_iAnswer = 0;
    float m_flSeconds = 0, m_flClosingAt = 0;
    const char *m_pszLine = nullptr;
    EventPicture m_Board, m_Head;
} g_Screen;

// Each colour value v becomes v^(1 / gamma) on its way to the display: the picture itself stays as it is, and it costs nothing.
void Ramp(int iGamma)
{
    xodk::graphics::video::GammaRampEntry aEntries[xodk::graphics::video::GAMMA_RAMP_ENTRIES];
    for (size_t i = 0; i < std::size(aEntries); i++) {
        auto value = static_cast<uint8_t>(std::lround(255 * std::pow(static_cast<float>(i) / 255, 100.0f / static_cast<float>(iGamma))));
        aEntries[i] = {value, value, value};
    }
    xodk::graphics::video::SetGammaRamp(0, aEntries);
}

int Last() { return TABS[g_Screen.m_iTab].m_iCount + 2; }

void Clamp(Values &v)
{
    for (const Row &row : ROWS)
        v.*row.m_iValue = std::clamp(v.*row.m_iValue, row.m_iLow, row.m_iHigh);
}

void Store()
{
    std::string text = "[Settings]\r\nVersion=1\r\n";
    for (const Row &row : ROWS)
        text += std::string(row.m_pszName) + "=" + std::to_string(g_Values.*row.m_iValue) + "\r\n";
    audio::LockDisc();
    std::string folder;
    saves::SaveResult opened = saves::PrepareTitleFolder(&folder);
    if (opened == saves::SaveResult::SUCCESS) {
        safe_save::Result written = safe_save::ReplaceFileContents((folder + "settings.ini").c_str(), text);
        if (written != safe_save::Result::SUCCESS)
            std::printf("settings: not saved: %s\n", safe_save::DescribeResult(written));
    } else {
        std::printf("settings: %s\n", saves::DescribeSaveResult(opened));
    }
    audio::UnlockDisc();
}

void Close()
{
    audio::StopSound(g_Screen.m_pszLine != nullptr ? g_Screen.m_pszLine : "");
    if (g_Screen.m_Changed.m_iGamma != g_Values.m_iGamma)
        Ramp(g_Values.m_iGamma);  // it was only tried
    g_Screen.m_bClosing = true;
    g_Screen.m_flClosingAt = g_Screen.m_flSeconds;
}

float Shown()
{
    return Smooth(g_Screen.m_bClosing ? 1 - (g_Screen.m_flSeconds - g_Screen.m_flClosingAt) / FADE : g_Screen.m_flSeconds / FADE);
}

// A triangle pointing left or right, in units.
void Arrow(float x, float y, float flSize, bool bRight, Colour colour)
{
    float flWay = bRight ? 1.0f : -1.0f;
    glDisable(GL_TEXTURE_2D);
    glColor4f(colour.m_flR, colour.m_flG, colour.m_flB, colour.m_flA);
    glBegin(GL_TRIANGLES);
    glVertex2f(U(x + flWay * flSize / 2), U(y));
    glVertex2f(U(x - flWay * flSize / 2), U(y - flSize * 0.6f));
    glVertex2f(U(x - flWay * flSize / 2), U(y + flSize * 0.6f));
    glEnd();
    glEnable(GL_TEXTURE_2D);
    glColor4f(1, 1, 1, 1);
}

void DrawRow(const Ui &ui, const Row &row, float x, float y, float w, bool bFocused, float v)
{
    constexpr float H = 58;
    const UiFont *pFont = FindFont(ui, "main22");
    if (pFont == nullptr)
        return;
    int iValue = g_Screen.m_Changed.*row.m_iValue;
    Colour ink = bFocused ? Colour{1, 1, 1, v} : Colour{0.80f, 0.80f, 0.82f, v}, pink = {1.0f, 0.0f, 0x5A / 255.0f, v};
    DrawRectangle(U(x), U(y), U(w), U(H), bFocused ? Colour{0x5A / 255.0f, 0, 0x22 / 255.0f, 0.85f * v} : Colour{0, 0, 0, 0.55f * v});
    DrawText(*pFont, row.m_iValue == &Values::m_iGamma ? std::string("Gamma") : Text(ui, row.m_pszText), U(x + 18), RowBaseline(*pFont, y, H), Align::LEFT, ink);
    float flRight = x + w - 18, flMiddle = y + H / 2;
    if (row.m_pszChoices != nullptr) {
        float flCentre = flRight - 105;
        if (iValue > row.m_iLow)
            Arrow(flRight - 198, flMiddle, 22, false, bFocused ? pink : ink);
        if (iValue < row.m_iHigh)
            Arrow(flRight - 12, flMiddle, 22, true, bFocused ? pink : ink);
        DrawText(*pFont, Text(ui, row.m_pszChoices[iValue - row.m_iLow]), U(flCentre), RowBaseline(*pFont, y, H), Align::CENTRE, ink);
        return;
    }
    // A slider: its number at the right end, the bar before it.
    char szNumber[16];
    std::snprintf(szNumber, sizeof(szNumber), "%d", row.m_iValue == &Values::m_iSensitivity ? iValue * 10 : iValue);
    DrawText(*pFont, szNumber, U(flRight), RowBaseline(*pFont, y, H), Align::RIGHT, ink);
    float flFrom = flRight - 62 - 190, flAt = static_cast<float>(iValue - row.m_iLow) / static_cast<float>(row.m_iHigh - row.m_iLow) * 190;
    DrawRectangle(U(flFrom), U(flMiddle - 4), U(190), U(8), {0.35f, 0.35f, 0.37f, v});
    DrawRectangle(U(flFrom), U(flMiddle - 4), U(flAt), U(8), pink);
    DrawRectangle(U(flFrom + flAt - 6), U(flMiddle - 15), U(12), U(30), ink);
}
} // namespace

const Values &Now() { return g_Values; }

void Load()
{
    audio::LockDisc();
    std::string folder, contents;
    bool bRead = saves::PrepareTitleFolder(&folder) == saves::SaveResult::SUCCESS &&
                safe_save::ReadFileContents((folder + "settings.ini").c_str(), &contents) == safe_save::Result::SUCCESS;
    audio::UnlockDisc();
    g_Values = Values();
    if (!bRead)
        return;
    for (const Row &row : ROWS) {
        size_t nAt = contents.find(std::string("\n") + row.m_pszName + "=");
        if (nAt != std::string::npos)
            g_Values.*row.m_iValue = std::atoi(contents.c_str() + nAt + 2 + std::strlen(row.m_pszName));
    }
    Clamp(g_Values);
}

float CharactersPerSecond()
{
    // BCS_DeveloperSettings_UserSettings.TextSpeeds: a character every 0.2 s, every 0.1 s, three every 0.1 s, all at once.
    static constexpr float SPEED[4] = {5, 10, 30, 100000};
    return SPEED[g_Values.m_iTextSpeed];
}
float TurnScale() { return SENSITIVITY[g_Values.m_iSensitivity - 1] / SENSITIVITY[2]; }
float PitchSign() { return g_Values.m_iInvert != 0 ? -1.0f : 1.0f; }
float WalkFov() { return static_cast<float>(g_Values.m_iFov); }
float WalkScale() { return static_cast<float>(g_Values.m_iWalk) / 100; }
void SetGamma() { Ramp(g_Values.m_iGamma); }
float MusicGain() { return static_cast<float>(g_Values.m_iMaster * g_Values.m_iMusic) / 10000; }

bool IsVoice(const char *pszName)
{
    for (const char *pszStart : {"BATTLE_", "BAR_", "EVE_", "SYS_", "SOULS_", "END_", "EPILOGUE_"})
        if (std::strncmp(pszName, pszStart, std::strlen(pszStart)) == 0)
            return true;
    return false;
}

float SoundGain(const char *pszName) { return static_cast<float>(g_Values.m_iMaster * (IsVoice(pszName) ? g_Values.m_iVoice : g_Values.m_iSound)) / 10000; }

void Open(bool bFemmeSpeaks)
{
    EventPicture board = g_Screen.m_Board, head = g_Screen.m_Head;
    g_Screen = Screen();
    g_Screen.m_Board = board;
    g_Screen.m_Head = head;
    g_Screen.m_Changed = g_Values;
    if (g_Screen.m_Board.m_Texture == 0) {
        EventPack pack;
        audio::LockDisc();
        if (!pack.Open(DataPath("event.pkl")) || !pack.Load("notesbg", g_Screen.m_Board) || !pack.Load("noteshead", g_Screen.m_Head))
            std::printf("settings: without its board\n");
        audio::UnlockDisc();
    }
    if (bFemmeSpeaks) {
        g_Screen.m_pszLine = LINES[SDL_GetTicks() % std::size(LINES)];
        audio::PlaySound(g_Screen.m_pszLine);
    }
}

bool Update(const Input &input, float flSeconds)
{
    g_Screen.m_flSeconds += flSeconds;
    if (g_Screen.m_bClosing) {
        if (g_Screen.m_flSeconds - g_Screen.m_flClosingAt < FADE)
            return true;
        glFinish();  // the GPU done with them before they go
        EventPack::Free(g_Screen.m_Board);
        EventPack::Free(g_Screen.m_Head);
        return false;
    }
    if (g_Screen.m_bAsking) {
        if (input.m_bUp || input.m_bDown) {
            g_Screen.m_iAnswer ^= 1;
            audio::PlaySound("FocusButton");
        }
        if (input.m_bB || (input.m_bA && g_Screen.m_iAnswer == 1)) {
            audio::PlaySound("CancelSelected");
            g_Screen.m_bAsking = false;
        } else if (input.m_bA) {
            audio::PlaySound("ClickButton");
            g_Values = g_Screen.m_Changed;
            Store();
            g_Screen.m_bAsking = false;
            Close();
        }
        return true;
    }
    if (input.m_bB) {
        audio::PlaySound("CancelSelected");
        Close();
        return true;
    }
    if (input.m_bPreviousTab || input.m_bNextTab) {
        g_Screen.m_iTab ^= 1;
        g_Screen.m_iFocus = 1;
        audio::PlaySound("SwitchTab");
        return true;
    }
    if (input.m_bUp || input.m_bDown) {
        g_Screen.m_iFocus = (g_Screen.m_iFocus + (input.m_bDown ? 1 : Last())) % (Last() + 1);
        audio::PlaySound("FocusButton");
    }
    const Tab &tab = TABS[g_Screen.m_iTab];
    if (g_Screen.m_iFocus >= 1 && g_Screen.m_iFocus <= tab.m_iCount) {
        const Row &row = ROWS[tab.m_iFirst + g_Screen.m_iFocus - 1];
        int &iValue = g_Screen.m_Changed.*row.m_iValue, before = iValue;
        if (input.m_bLeft || input.m_bRight)
            iValue = std::clamp(iValue + (input.m_bRight ? row.m_iStep : -row.m_iStep), row.m_iLow, row.m_iHigh);
        else if (input.m_bA && row.m_pszChoices != nullptr)
            iValue = iValue == row.m_iHigh ? row.m_iLow : iValue + row.m_iStep;  // A goes through the choices
        if (iValue != before)
            audio::PlaySound(row.m_pszChoices != nullptr ? "ClickButton" : "MoveSlider");
        if (iValue != before && row.m_iValue == &Values::m_iGamma)
            Ramp(iValue);  // seen at once
    } else if (input.m_bA) {
        audio::PlaySound("ClickButton");
        if (g_Screen.m_iFocus == 0) {
            // Default: the tab that is open.
            const Values first;
            for (int i = 0; i < tab.m_iCount; i++)
                g_Screen.m_Changed.*ROWS[tab.m_iFirst + i].m_iValue = first.*ROWS[tab.m_iFirst + i].m_iValue;
            Ramp(g_Screen.m_Changed.m_iGamma);
        } else if (g_Screen.m_iFocus == Last() || g_Screen.m_Changed == g_Values) {
            Close();
        } else {
            audio::PlaySound("Opendialog");
            g_Screen.m_bAsking = true;
            g_Screen.m_iAnswer = 0;
        }
    }
    return true;
}

// In the PC's units, 1440 across the 4:3 screen's middle (the wide one's 1920 from -240).
void Draw(const Ui &ui)
{
    float v = Shown();
    if (v <= 0)
        return;
    DrawRectangle(0, 0, 640, 480, {0, 0, 0, 0.8f * v});
    const bool bWide = IsWidescreen();
    float flBoxX = bWide ? -175.0f : 0.0f, flBoxW = bWide ? 1790.0f : 1440.0f;
    auto picture = [v](const EventPicture &p, float x, float y, float w, float h) {
        if (p.m_Texture != 0)
            DrawTexture(p.m_Texture, U(x), U(y), U(w), U(h), 1, 1, {1, 1, 1, v});
    };
    picture(g_Screen.m_Head, 720 - 883 / 2.0f, 0, 883, 226);
    if (const UiFont *pFont = FindFont(ui, "heading38"))
        DrawText(*pFont, Text(ui, "SYS_05BTN_SET_000"), U(720), U(28) + pFont->m_flAscent, Align::CENTRE, {0x2C / 255.0f, 0xCD / 255.0f, 0x84 / 255.0f, v});
    const UiFont *pMain24 = FindFont(ui, "main24");
    if (pMain24 != nullptr && g_Screen.m_pszLine != nullptr)
        DrawText(*pMain24, Text(ui, g_Screen.m_pszLine), U(720), U(156) + pMain24->m_flAscent, Align::CENTRE, {1, 1, 1, v}, {0, 0, 0, 0.8f * v},
                 static_cast<int>(1 + g_Screen.m_flSeconds * CharactersPerSecond()), SPOKEN_SLANT);
    picture(g_Screen.m_Board, flBoxX, 295, flBoxW, 530);
    // The tabs, with the triggers' arrows at their ends.
    for (int i = 0; i < 2; i++)
        DrawPlainButton(ui, TABS[i].m_pszText, 720 + (i == 0 ? -478.0f : 8.0f), 256, 470, 82, i == g_Screen.m_iTab, v);
    Arrow(720 - 512, 297, 26, false, {0.9f, 0.9f, 0.9f, v});
    Arrow(720 + 512, 297, 26, true, {0.9f, 0.9f, 0.9f, v});
    const Tab &tab = TABS[g_Screen.m_iTab];
    const UiFont *pMain22 = FindFont(ui, "main22");
    if (pMain22 != nullptr)
        DrawText(*pMain22, Text(ui, tab.m_pszDescription), U(720), RowBaseline(*pMain22, 352, 70), Align::CENTRE, {0.85f, 0.85f, 0.87f, v});
    float flRowW = bWide ? 725.0f : 580.0f, flLeftX = bWide ? -25.0f : 120.0f, flRightX = 740;
    DrawPlainButton(ui, "SYS_05BTN_SET_050", flRightX + flRowW - 220, 358, 220, 58, g_Screen.m_iFocus == 0, v);
    for (int i = 0; i < tab.m_iCount; i++) {
        bool bLeft = i < tab.m_iLeft;
        DrawRow(ui, ROWS[tab.m_iFirst + i], bLeft ? flLeftX : flRightX, 444 + 68.0f * static_cast<float>(bLeft ? i : i - tab.m_iLeft), flRowW, g_Screen.m_iFocus == i + 1, v);
    }
    DrawPlainButton(ui, "SYS_05BTN_SET_051", 720 - 225, 854, 450, 70, g_Screen.m_iFocus == Last() - 1, v);
    DrawPlainButton(ui, "SYS_05BTN_SET_052", flRightX + flRowW - 310, 861, 310, 56, g_Screen.m_iFocus == Last(), v);
    if (g_Screen.m_bAsking)
        DrawQuestion(ui, "SYS_05BTN_SET_060", g_Screen.m_iAnswer);
}

} // namespace settings
