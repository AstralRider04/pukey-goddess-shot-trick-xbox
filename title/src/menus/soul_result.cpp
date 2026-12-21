// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "menus/soul_result.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "system/audio.hpp"
#include "menus/intro.hpp"
#include "game/match.hpp"
#include "game/souls.hpp"

// The screens after a soul is swallowed. The PC's four widgets (WB_SoulResult and its icon, WB_SoulTrickResult and its help
// dialog) are exported as widget trees and class defaults only: their native logic was not readable, so which soul gets which
// screen, what each lists and how the focus moves are guesses, each marked below; the layouts are the widgets' own (UMG units on the 1440 x 1080
// canvas, 4:3 cut of the PC's 1920 x 1080).

namespace soulresult {
namespace {

constexpr float FADE = 0.25f;  // in and out [INF: not read]
constexpr int CARDS = 10;

const EventPack *g_pEvents = nullptr;
EventPack g_SoulPack, g_BattlePack;
std::string g_SoulPath, g_BattlePath;
bool g_bSoulOpened = false, g_bBattleOpened = false;
EventPicture g_Aura;
bool g_bAuraTried = false;

enum class Screen { NONE, STATUS, CARDS };

struct Shown {
    Screen m_Screen = Screen::NONE;
    int m_iSoul = 0;
    float m_flT = 0, m_flClosingAt = -1;
    int m_iFrames = 0;
    bool m_bLoaded = false;
    // WB_SoulResult: the souls listed (ids), the focus (a soul, or the OK button after them).
    std::vector<int> m_List;
    int m_iFocus = 0;
    // WB_SoulTrickResult: the cards the soul changed, the focus (a card 0 to 9, 10: OK), the help dialog (WB_SoulTrickHelpDialog).
    bool m_aAffected[CARDS] = {};
    bool m_bHelp = false;
    float m_flHelpAt = 0;
    EventPicture m_Frame, m_Board, m_Head, m_CardBack, m_Bonus, m_Obi, m_Line;
    EventPicture m_aCards[CARDS], m_aIcons[ICON_KINDS];
    bool m_aIconWanted[ICON_KINDS] = {};
};
Shown g_Shown;

}  // namespace

// The icon a soul's menu shows (MenuIconFlipbook, tools/make_soul.py's ICONS: common, Dareka, virtue, Silver, Gold, then the sins
// as their special tricks 050 to 110, and DA_Soul_Unique_Ice01 to 03).
int IconOf(int iSoul)
{
    const char *pszKey = souls::Get(iSoul).m_pszKey;
    struct Sin {
        const char *m_pszName;
        int m_iIcon;
    };
    static const Sin SINS[] = {{"PRIDE", 5}, {"SLOTH", 6}, {"LUST", 7}, {"WRATH", 8}, {"GREED", 9}, {"GLUTTONY", 11}, {"ENVY", 10}};
    for (const Sin &sin : SINS)
        if (std::strstr(pszKey, sin.m_pszName) != nullptr)
            return sin.m_iIcon;
    if (std::strstr(pszKey, "DAREKA") != nullptr)
        return 1;
    if (std::strstr(pszKey, "SILVER") != nullptr)
        return 3;
    if (std::strstr(pszKey, "GOLD") != nullptr)
        return 4;
    if (std::strstr(pszKey, "SOULS_UNIQUE_ICE") != nullptr)
        return 12;
    if (std::strstr(pszKey, "SOULS_UNIQUE_") != nullptr)
        return 2;
    return 0;
}

namespace {

using souls::CardUnlocked;

bool OpenPack(EventPack &pack, bool &bOpened, const std::string &path)
{
    if (!bOpened)
        bOpened = !path.empty() && pack.Open(path);
    return bOpened;
}

void LoadAll()
{
    Shown &s = g_Shown;
    if (g_pEvents != nullptr) {
        g_pEvents->Load("frame", s.m_Frame);
        if (s.m_Screen == Screen::CARDS) {
            g_pEvents->Load("notesbg", s.m_Board);
            g_pEvents->Load("noteshead", s.m_Head);
        }
    }
    if (OpenPack(g_BattlePack, g_bBattleOpened, g_BattlePath)) {
        g_BattlePack.Load("cardobi", s.m_Obi);
        if (s.m_Screen == Screen::CARDS) {
            g_BattlePack.Load("cardback", s.m_CardBack);
            g_BattlePack.Load("bonus", s.m_Bonus);
            g_BattlePack.Load("cardline", s.m_Line);
            for (int i = 0; i < CARDS; i++)
                if (CardUnlocked(i))
                    g_BattlePack.Load(("c" + std::to_string(i + 1) + "r" + std::to_string(std::clamp(souls::CardRank(i), 0, 3))).c_str(), s.m_aCards[i]);
        }
    }
    if (OpenPack(g_SoulPack, g_bSoulOpened, g_SoulPath))
        for (int i = 0; i < ICON_KINDS; i++)
            if (s.m_aIconWanted[i])
                g_SoulPack.Load(("icon" + std::to_string(i)).c_str(), s.m_aIcons[i]);
    s.m_bLoaded = true;
}

void FreeAll()
{
    Shown &s = g_Shown;
    glFinish();
    for (EventPicture *pPicture : {&s.m_Frame, &s.m_Board, &s.m_Head, &s.m_CardBack, &s.m_Bonus, &s.m_Obi, &s.m_Line})
        EventPack::Free(*pPicture);
    for (EventPicture &picture : s.m_aCards)
        EventPack::Free(picture);
    for (EventPicture &picture : s.m_aIcons)
        EventPack::Free(picture);
    s = Shown{};
}

// WB_SoulResult's OkButton / WB_Common_Frame's buttons: the plate (red when focused), the label.
void OkButton(const Ui &ui, float flCentreY, bool bFocused, float v)
{
    float flTop = flCentreY - 28;
    DrawImage(ui, bFocused ? "Base_Button_Hovered_" : "Base_Button_Normal_", U(720 - 160), U(flTop), U(320), U(56), {1, 1, 1, v});
    if (const UiFont *pOk = FindFont(ui, "main24plain")) {
        Colour colour = bFocused ? Colour{1, 1, 1, v} : Colour{0x3F / 255.0f, 0x3F / 255.0f, 0x45 / 255.0f, v};
        DrawText(*pOk, Text(ui, "SYS_05BTN_MNU_060"), U(720), std::round(U(flCentreY - 2) + HalfHeight(*pOk)), Align::CENTRE, colour);
    }
}

// ---- WB_SoulResult ----

void DrawStatus(const Ui &ui, float v)
{
    const Shown &s = g_Shown;
    if (s.m_Frame.m_Texture != 0)
        DrawScreenFrame(s.m_Frame.m_Texture, v);  // WB_Common_Frame (no heading)
    const UiFont *pFont = FindFont(ui, "main24plain");
    const UiFont *pSmall = FindFont(ui, "small");
    const UiFont *pName = FindFont(ui, "main22");
    if (pFont == nullptr)
        return;
    // StatusSize: 600 wide, the four rows (a 40-unit RowSize between 2 of padding, the divider under it), the SoulPanel (112 high,
    // 5 above) and the OK button (56 high, 30 above), centred on the screen.
    constexpr float ROW = 50, TOP_SOULS = 4 * ROW + 5, OK_TOP = TOP_SOULS + 112 + 30;
    float flTop = 540 - (OK_TOP + 56) / 2;
    const match::PlayerStatus &status = match::StatusAt(match::PlayerLevel());
    struct Row {
        const char *m_pszKey;
        int m_iValue, m_iBonus;
    };
    const Row aRows[4] = {{"SYS_05BTN_MNU_020", status.m_iAlcoholMax, souls::MaxBonus()},
                         {"SYS_05BTN_MNU_021", status.m_iLives, 0},  // Text_LP's bonus is Hidden
                         {"SYS_05BTN_MNU_022", status.m_iStartTricks, 0},
                         {"SYS_05BTN_MNU_023", status.m_iHandLimit, souls::HandBonus()}};
    for (int i = 0; i < 4; i++) {
        float y = flTop + ROW * static_cast<float>(i);
        float flBaseline = std::round(U(y + 2 + 20) + HalfHeight(*pFont));
        DrawText(*pFont, Text(ui, aRows[i].m_pszKey), U(720 - 300), flBaseline, Align::LEFT, {1, 1, 1, v});
        DrawText(*pFont, std::to_string(aRows[i].m_iValue), U(720 - 300 + 420 + 80), flBaseline, Align::RIGHT, {1, 1, 1, v});
        if (aRows[i].m_iBonus > 0)
            DrawText(*pFont, "(+" + std::to_string(aRows[i].m_iBonus) + ")", U(720 - 300 + 420 + 80 + 18), flBaseline, Align::LEFT,
                     {0x45 / 255.0f, 1, 0xAE / 255.0f, v});
        DrawEventPicture(s.m_Line, 720 - 300, y + 2 + 40 + 2 + 2, 600, 2, 0.5f * v);
    }
    // SoulPanel: the soul icons (112 units square, the picture 96 x 108 inside), the focused one lit.
    int iCount = static_cast<int>(s.m_List.size());
    float flLeft = 720 - 56.0f * static_cast<float>(iCount), y = flTop + TOP_SOULS;
    for (int i = 0; i < iCount; i++) {
        float x = flLeft + 112.0f * static_cast<float>(i);
        if (s.m_iFocus == i)
            DrawRectangle(U(x + 2), U(y + 2), U(108), U(108), {1, 1, 1, 0.18f * v});
        DrawEventPicture(s.m_aIcons[IconOf(s.m_List[static_cast<size_t>(i)])], x + 8, y + 2, 96, 108, v);
    }
    OkButton(ui, flTop + OK_TOP + 28, s.m_iFocus == iCount, v);
    // SoulPopup (854 x 200: the plate, the board, the name on its strip, the effect in #45FFAE wrapped at 734), over the
    // focused icon. [INF: its place, the native code puts it by the button; here above the list]
    if (s.m_iFocus < iCount && pSmall != nullptr && pName != nullptr) {
        int iSoul = s.m_List[static_cast<size_t>(s.m_iFocus)];
        float flPx = 720 - 427, flPy = std::max(20.0f, flTop - 220);
        DrawRectangle(U(flPx), U(flPy), U(854), U(200), {0x1C / 255.0f, 0x19 / 255.0f, 0x1F / 255.0f, 0.97f * v});
        DrawImage(ui, "daialgue_0316", U(flPx), U(flPy), U(854), U(200), {1, 1, 1, v});
        DrawEventPicture(s.m_Obi, 720 - 260, flPy + 22, 520, 36, v);
        std::string key = souls::Get(iSoul).m_pszKey;
        DrawText(*pName, Text(ui, (key + "_NAME").c_str()), U(720), std::round(U(flPy + 22 + 18) + HalfHeight(*pName)), Align::CENTRE,
                 {0x19 / 255.0f, 0x19 / 255.0f, 0x19 / 255.0f, v});
        float flTy = U(flPy + 22 + 36 + 14);
        for (const std::string &line : WrapText(*pSmall, Text(ui, (key + "_TEXT").c_str()), U(734))) {
            DrawText(*pSmall, line, U(720), std::round(flTy + pSmall->m_flAscent), Align::CENTRE, {0x45 / 255.0f, 1, 0xAE / 255.0f, v});
            flTy += pSmall->m_flLineHeight;
        }
    }
}

// ---- WB_SoulTrickResult and its help dialog ----

// WB_TrickList_RankPanel / the match's card panel: "Drunken Deception", the name and level on the strip, the text, the line, the
// required intoxication; the card unknown shows "???".
void DrawRankPanel(const Ui &ui, int iCard, float flTop, float v)
{
    const Shown &s = g_Shown;
    bool bKnown = CardUnlocked(iCard);
    DrawEventPicture(s.m_Bonus, 720 - 492, flTop, 984, 234, v);
    if (const UiFont *pHead = FindFont(ui, "main22"))
        DrawText(*pHead, Text(ui, "SYS_05BTN_ING_020"), U(720), U(flTop + 30), Align::CENTRE, {0.8f, 0.8f, 0.8f, v});
    DrawEventPicture(s.m_Obi, 720 - 285, flTop + 38, 570, 38, v);
    int iRank = std::clamp(souls::CardRank(iCard), 0, 3);
    char szKey[32];
    std::snprintf(szKey, sizeof szKey, "SYS_00TRK_%02d_00", iCard + 1);
    std::string title = bKnown ? Text(ui, szKey) + " " + Text(ui, ("SYS_00TRK_00_0" + std::to_string(iRank + 1)).c_str()) : "???";  // MNU_050
    if (const UiFont *pH22 = FindFont(ui, "heading22"))
        DrawText(*pH22, title, U(720), std::round(U(flTop + 57) + HalfHeight(*pH22) - 1), Align::CENTRE, {0, 0, 0, v});
    if (const UiFont *pMain = FindFont(ui, "main22")) {
        if (bKnown) {
            std::snprintf(szKey, sizeof szKey, "SYS_00TRK_%02d_0%d", iCard + 1, iRank + 1);
            std::vector<std::string> lines = WrapText(*pMain, Text(ui, szKey), U(900));
            float y = flTop + 122 - 15.0f * static_cast<float>(lines.size() - 1);
            for (const std::string &line : lines) {
                DrawText(*pMain, line, U(720), U(y), Align::CENTRE, {0, 0.925f, 0.545f, v});
                y += 30;
            }
        }
    }
    DrawEventPicture(s.m_Line, 720 - 453, flTop + 176, 906, 4, v);
    if (bKnown)
        if (const UiFont *pMain = FindFont(ui, "main24"))
            DrawText(*pMain, Text(ui, "SYS_05BTN_ING_021") + ": " + std::to_string(match::TrickRequired(static_cast<match::Trick>(iCard))), U(720),
                     U(flTop + 212), Align::CENTRE, {1, 1, 1, v});
}

void DrawCards(const Ui &ui, float v)
{
    const Shown &s = g_Shown;
    DrawEventPicture(s.m_Board, 0, 0, 1440, 1080, v);
    if (s.m_Frame.m_Texture != 0)
        DrawScreenFrame(s.m_Frame.m_Texture, v);
    DrawEventPicture(s.m_Head, 720 - 883 / 2.0f, 0, 883, 226, v);
    if (const UiFont *pH38 = FindFont(ui, "heading38"))
        DrawText(*pH38, Text(ui, "SYS_05BTN_ING_020"), U(720), U(28) + pH38->m_flAscent, Align::CENTRE, {0x2C / 255.0f, 0xCD / 255.0f, 0x84 / 255.0f, v});
    // CardArea: two rows of five WB_TrickList_Card (212 x 321, the picture 170 x 301), 20 between the rows. [INF: five to a row]
    for (int i = 0; i < CARDS; i++) {
        float x = 720 - 530 + 212.0f * static_cast<float>(i % 5), y = 200 + 341.0f * static_cast<float>(i / 5);
        DrawEventPicture(CardUnlocked(i) ? s.m_aCards[i] : s.m_CardBack, x + 21, y + 10, 170, 301, v);
        if (s.m_iFocus == i) {  // the 4-unit #45FFAE outline
            Colour c = {0x45 / 255.0f, 1, 0xAE / 255.0f, v};
            DrawRectangle(U(x + 17), U(y + 6), U(178), U(4), c);
            DrawRectangle(U(x + 17), U(y + 311), U(178), U(4), c);
            DrawRectangle(U(x + 17), U(y + 6), U(4), U(309), c);
            DrawRectangle(U(x + 191), U(y + 6), U(4), U(309), c);
        }
        if (s.m_aAffected[i])
            if (const UiFont *pBadge = FindFont(ui, "main22"))
                DrawText(*pBadge, "NEW", U(x + 106), std::round(U(y + 30) + HalfHeight(*pBadge)), Align::CENTRE, {1, 0x26 / 255.0f, 0x76 / 255.0f, v});  // MNU_030
    }
    OkButton(ui, 898, s.m_iFocus == CARDS, v);
    if (const UiFont *pBack = FindFont(ui, "main28")) {  // BackButton: "Back" with B's glyph, bottom right
        const std::string &text = Text(ui, "SYS_05BTN_MNU_014");
        float flRight = U(1440 - 130 - 12), flBaseline = U(1080 - 150 - 4 - 14);
        float w = MeasureText(*pBack, text);
        DrawText(*pBack, text, flRight, flBaseline, Align::RIGHT, {0.91f, 0.91f, 0.91f, v});
        const UiFont *pGlyphs = FindFont(ui, "glyph28");
        float g = pGlyphs != nullptr ? MeasureText(*pGlyphs, "\u21d2") : 0;
        DrawButtonGlyph(ui, "glyph28", SDL_GAMEPAD_BUTTON_EAST, flRight - w - U(10) - g, flBaseline, v);
    }
    if (s.m_bHelp) {
        // WB_SoulTrickHelpDialog: 0.75 black, the rank panel centred, OK under it (20 below).
        float d = Smooth((s.m_flT - s.m_flHelpAt) / 0.2f) * v;
        DrawRectangle(0, 0, 640, 480, {0, 0, 0, 0.75f * d});
        DrawRankPanel(ui, std::clamp(s.m_iFocus, 0, CARDS - 1), 540 - (234 + 20 + 56) / 2.0f, d);
        OkButton(ui, 540 - (234 + 20 + 56) / 2.0f + 234 + 20 + 28, true, d);
    }
}

}  // namespace

void Init(const EventPack &eventPack, const std::string &soulFile, const std::string &battleFile)
{
    g_pEvents = &eventPack;
    g_SoulPath = soulFile;
    g_BattlePath = battleFile;
    OpenPack(g_SoulPack, g_bSoulOpened, g_SoulPath);  // (the aura's sheet is read at the first draw: there is no GL context yet)
}

bool Active() { return g_Shown.m_Screen != Screen::NONE; }

bool Begin(int iSoul)
{
    const souls::Def &def = souls::Get(iSoul);
    if (def.m_Kind == souls::Kind::KEY || iSoul <= 0 || iSoul >= souls::Count())
        return false;
    g_Shown = Shown{};
    g_Shown.m_iSoul = iSoul;
    if (def.m_Kind == souls::Kind::UNLOCK || def.m_Kind == souls::Kind::RANK_UP) {
        // (A guess:) a soul that unlocks or ranks up a card shows the trick list with that card marked NEW, its rank panel open first.
        g_Shown.m_Screen = Screen::CARDS;
        if (def.m_i8Card == -2)
            for (int i = 0; i < 3; i++)
                g_Shown.m_aAffected[i] = true;
        else if (def.m_i8Card >= 0 && def.m_i8Card < CARDS)
            g_Shown.m_aAffected[def.m_i8Card] = true;
        g_Shown.m_iFocus = def.m_i8Card >= 0 && def.m_i8Card < CARDS ? def.m_i8Card : 0;
        g_Shown.m_bHelp = true;
    } else {
        // (A guess:) the others show the status list (what the souls give) with the souls they listed: the next-round souls waiting, or
        // the one swallowed.
        g_Shown.m_Screen = Screen::STATUS;
        if (def.m_Kind == souls::Kind::NEXT_ROUND)
            for (int i = 0; i < souls::Owned().m_iPendingCount; i++)
                g_Shown.m_List.push_back(souls::Owned().m_Pending[static_cast<size_t>(i)]);
        if (g_Shown.m_List.empty())
            g_Shown.m_List.push_back(iSoul);
        g_Shown.m_iFocus = static_cast<int>(g_Shown.m_List.size()) - 1;  // the newest
        for (int iId : g_Shown.m_List)
            g_Shown.m_aIconWanted[IconOf(iId)] = true;
    }
    return true;
}

bool Update(float flSeconds, bool a, bool b, bool bLeft, bool bRight, bool bUp, bool bDown)
{
    Shown &s = g_Shown;
    if (s.m_Screen == Screen::NONE)
        return true;
    s.m_flT += flSeconds;
    s.m_iFrames++;
    if (!s.m_bLoaded && s.m_iFrames >= 2)  // after main gave the soul's pictures back
        LoadAll();
    if (s.m_flClosingAt >= 0) {
        if (s.m_flT - s.m_flClosingAt >= FADE) {
            FreeAll();
            return true;
        }
        return false;
    }
    if (!s.m_bLoaded || s.m_flT < FADE)
        return false;
    auto close = [&](const char *pszSound) {
        audio::PlaySound(pszSound);
        s.m_flClosingAt = s.m_flT;
    };
    if (s.m_Screen == Screen::STATUS) {
        int iCount = static_cast<int>(s.m_List.size());
        if (s.m_iFocus < iCount && (bLeft || bRight)) {
            int iTo = std::clamp(s.m_iFocus + (bRight ? 1 : -1), 0, iCount - 1);
            if (iTo != s.m_iFocus)
                audio::PlaySound("FocusButton");
            s.m_iFocus = iTo;
        } else if (s.m_iFocus < iCount && bDown) {
            s.m_iFocus = iCount;
            audio::PlaySound("FocusButton");
        } else if (s.m_iFocus == iCount && bUp) {
            s.m_iFocus = iCount - 1;
            audio::PlaySound("FocusButton");
        }
        if (b)
            close("CancelSelected");
        else if (a && s.m_iFocus == iCount)
            close("ClickButton");
        else if (a)
            s.m_iFocus = iCount;
        return false;
    }
    // WB_SoulTrickResult
    if (s.m_bHelp) {
        if (a || b) {
            audio::PlaySound(a ? "ClickButton" : "CancelSelected");
            s.m_bHelp = false;
        }
        return false;
    }
    int iTo = s.m_iFocus;
    if (s.m_iFocus < CARDS) {
        if (bLeft)
            iTo = s.m_iFocus % 5 > 0 ? s.m_iFocus - 1 : s.m_iFocus;
        else if (bRight)
            iTo = s.m_iFocus % 5 < 4 ? s.m_iFocus + 1 : s.m_iFocus;
        else if (bUp)
            iTo = s.m_iFocus >= 5 ? s.m_iFocus - 5 : s.m_iFocus;
        else if (bDown)
            iTo = s.m_iFocus < 5 ? s.m_iFocus + 5 : CARDS;
    } else if (bUp) {
        iTo = 5 + 2;
    }
    if (iTo != s.m_iFocus) {
        audio::PlaySound("FocusButton");
        s.m_iFocus = iTo;
    }
    if (b)
        close("CancelSelected");
    else if (a && s.m_iFocus == CARDS)
        close("ClickButton");
    else if (a) {
        audio::PlaySound("ClickButton");
        s.m_bHelp = true;
        s.m_flHelpAt = s.m_flT;
    }
    return false;
}

void Draw(const Ui &ui)
{
    const Shown &s = g_Shown;
    if (s.m_Screen == Screen::NONE)
        return;
    float v = Smooth(s.m_flT / FADE);
    if (s.m_flClosingAt >= 0)
        v = 1 - Smooth((s.m_flT - s.m_flClosingAt) / FADE);
    // Both widgets dim the bar behind them (WB_SoulResult's Dim: black 0.8; WB_SoulTrickResult's: 0.5).
    DrawRectangle(0, 0, 640, 480, {0, 0, 0, (s.m_Screen == Screen::STATUS ? 0.8f : 0.5f) * v});
    if (!s.m_bLoaded)
        return;
    if (s.m_Screen == Screen::STATUS)
        DrawStatus(ui, v);
    else
        DrawCards(ui, v);
}

void FreeAura()
{
    EventPack::Free(g_Aura);
    g_bAuraTried = false;
}

void DrawAura(const float *pflViewProjection, const float flEye[3], const float flLow[3], const float flHigh[3], int iSeed, double dblSeconds)
{
    if (g_Aura.m_Texture == 0 && !g_bAuraTried && g_bSoulOpened) {
        g_bAuraTried = true;
        g_SoulPack.Load("aura", g_Aura);
    }
    if (g_Aura.m_Texture == 0)
        return;
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(pflViewProjection);
    glActiveTexture(GL_TEXTURE1);
    glDisable(GL_TEXTURE_2D);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glActiveTexture(GL_TEXTURE0);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindTexture(GL_TEXTURE_2D, g_Aura.m_Texture);
    // NS_AnimeAura_Noise_Hard_Blue is a GPU simulation of 256 x 500 cm sprites at scale 0.1 (25 x 50 cm), rising on a Flow of
    // (0, 0, 100); here a few tongues of that size, each born somewhere over the box's footing, rising 25 cm over 2.6 s.
    constexpr int TONGUES = 5;
    constexpr float LIFE = 2.6f, RISE = 0.25f, WIDTH = 0.20f, HEIGHT = 0.32f;
    float flCx = (flLow[0] + flHigh[0]) / 2, flCz = (flLow[2] + flHigh[2]) / 2;
    float flHx = std::min(0.45f, (flHigh[0] - flLow[0]) * 0.3f), flHz = std::min(0.45f, (flHigh[2] - flLow[2]) * 0.3f);
    float flBase = flLow[1] + (flHigh[1] - flLow[1]) * 0.15f;
    glBegin(GL_QUADS);
    for (int i = 0; i < TONGUES; i++) {
        double dblCycles = dblSeconds / LIFE + static_cast<double>(i) / TONGUES;
        double dblWhole = std::floor(dblCycles);
        float flPhase = static_cast<float>(dblCycles - dblWhole);
        uint32_t h = (static_cast<uint32_t>(iSeed) * 7919u + static_cast<uint32_t>(i) * 104729u) ^ static_cast<uint32_t>(static_cast<int64_t>(dblWhole) * 2654435761u);
        h ^= h >> 15;
        h *= 2246822519u;
        h ^= h >> 13;
        float flRx = static_cast<float>(h & 255) / 255.0f - 0.5f, flRz = static_cast<float>((h >> 8) & 255) / 255.0f - 0.5f;
        float x = flCx + flRx * 2 * flHx, z = flCz + flRz * 2 * flHz, flFoot = flBase + flPhase * RISE;
        {  // a hand's breadth toward the eye, off the prop's own surface (a painting's box is as thin as its glow)
            float flEx = flEye[0] - x, flEz = flEye[2] - z, flEl = std::sqrt(flEx * flEx + flEz * flEz);
            if (flEl > 0.2f) {
                x += flEx / flEl * 0.08f;
                z += flEz / flEl * 0.08f;
            }
        }
        float flAlpha = std::min(flPhase / 0.15f, 1.0f) * std::min((1 - flPhase) / 0.45f, 1.0f);
        if (flAlpha <= 0)
            continue;
        float flAx = flEye[0] - x, flAz = flEye[2] - z, flLength = std::sqrt(flAx * flAx + flAz * flAz);
        if (flLength < 1e-4f)
            continue;
        float flAcross = WIDTH / 2 * (1 - 0.25f * flPhase), flUp = HEIGHT * (1 - 0.15f * flPhase);
        float flDx = flAz / flLength * flAcross, flDz = -flAx / flLength * flAcross;
        int iFrame = (static_cast<int>(dblSeconds * 8) + i) % g_Aura.m_iColumns;
        float flU0 = static_cast<float>(iFrame) / static_cast<float>(g_Aura.m_iColumns), flU1 = flU0 + 1.0f / static_cast<float>(g_Aura.m_iColumns);
        glColor4f(1, 1, 1, flAlpha);
        glTexCoord2f(flU0, 0);
        glVertex3f(x - flDx, flFoot + flUp, z - flDz);
        glTexCoord2f(flU1, 0);
        glVertex3f(x + flDx, flFoot + flUp, z + flDz);
        glTexCoord2f(flU1, 1);
        glVertex3f(x + flDx, flFoot, z + flDz);
        glTexCoord2f(flU0, 1);
        glVertex3f(x - flDx, flFoot, z - flDz);
    }
    glEnd();
    glColor4f(1, 1, 1, 1);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
}

}  // namespace soulresult
