// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "menus/menu.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#include "game/match.hpp"
#include "game/souls.hpp"
#include "game/tutorial.hpp"
#include "menus/intro.hpp"
#include "menus/soul_result.hpp"
#include "system/audio.hpp"

// Places are WB_GameMenu's and WB_TrickList's own, in UMG units. The PC's content panel is 1660 wide: on a wide screen it is where the
// PC has it, on 4:3 (1440 units across) its left part and its buttons are moved together.

namespace menu {
namespace {

constexpr int CARDS = match::CARD_KINDS;
constexpr int RANKS = 4;
constexpr int BUTTONS = 5;
enum Button { TRICKS, SETTINGS, TUTORIAL, TITLE_SCREEN, QUIT_GAME };  // (the PC has no Tutorial)
constexpr const char *BUTTON_KEYS[BUTTONS] = {"SYS_05BTN_MNU_010", "SYS_05BTN_MNU_011", "TUTORIAL_OFF", "SYS_05BTN_MNU_012", "SYS_05BTN_MNU_013"};
constexpr const char *GREETINGS[] = {"SYS_POSE_000", "SYS_POSE_010", "SYS_POSE_020", "SYS_POSE_030", "SYS_POSE_040"};  // CS_Battle_Pose
constexpr const char *GOODBYES[] = {"SYS_EXIT_000", "SYS_EXIT_010", "SYS_EXIT_020"};
constexpr Colour GREEN = {0x45 / 255.0f, 1, 0xAE / 255.0f, 1}, PINK = {1, 0x26 / 255.0f, 0x76 / 255.0f, 1}, DARK = {0x19 / 255.0f, 0x19 / 255.0f, 0x19 / 255.0f, 1};

// The times of the PC's animations: In (the panel's scale 1.05 to 1 in 0.7 s; each part slides in over 0.45 s), Out, and CS_Menu_Exit.
constexpr float FADE_IN = 0.375f, IN_SCALE = 0.7f, PART_IN = 0.45f, OUT = 0.3f, LIST_FADE = 0.25f, DETAIL_FADE = 0.2f;
constexpr float GOODBYE_FADE = 3.0f, GOODBYE_HOLD = 1.25f;

const EventPack *g_pEvents = nullptr;
EventPack g_SoulPack, g_BattlePack;
std::string g_SoulPath, g_BattlePath;
bool g_bSoulOpened = false, g_bBattleOpened = false;

enum class Page { CLOSED, MENU, QUESTION, SETTINGS, LIST, DETAIL, GOODBYE };

// The menu's own pictures, out of event.pkl.
struct Pictures {
    EventPicture m_Frame;
    EventPicture m_Board;
    EventPicture m_Heading;
    EventPicture m_CoinBand;
    EventPicture m_Strip;
    EventPicture m_Box;
    EventPicture m_Line;
    EventPicture m_Glass;
    EventPicture m_GaugeBase;
    EventPicture m_GaugeFill;
};

struct PictureName {
    const char *m_pszName;
    EventPicture Pictures::*m_Picture;
};
constexpr PictureName PICTURES[] = {
    {"frame", &Pictures::m_Frame},
    {"notesbg", &Pictures::m_Board},
    {"noteshead", &Pictures::m_Heading},
    {"moneyobi", &Pictures::m_CoinBand},
    {"soulobi", &Pictures::m_Strip},
    {"soulbox", &Pictures::m_Box},
    {"soulline", &Pictures::m_Line},
    {"expglass", &Pictures::m_Glass},
    {"expbase", &Pictures::m_GaugeBase},
    {"expfill", &Pictures::m_GaugeFill},
};

// The souls swallowed last, in a row under the status.
struct SoulRow {
    std::vector<int> m_Ids;
    std::optional<int> m_Focused;  // none: the buttons have the focus
    EventPicture m_aIcons[soulresult::ICON_KINDS];
};

// "Are you sure?", after Title Screen or Quit Game.
struct Question {
    bool m_bQuitsGame = false;  // otherwise it goes to the title screen
    Answer m_Answer = NO;
};

// Drunken Deception: the ten cards.
struct CardList {
    bool m_bLoaded = false;
    int m_iSelected = 0;
    float m_flOpenedAt = 0;
    std::optional<float> m_ClosedAt;  // it fades out from then on
    EventPicture m_CardBack;
    EventPicture m_aCards[CARDS];
};

// The selected card, large, with its ranks.
struct CardDetail {
    float m_flOpenedAt = 0;
    bool m_aRankWasNew[RANKS] = {};  // as the card was opened: looking at it makes them old
};

// Femme's last words after Quit Game.
struct Goodbye {
    const char *m_pszLine = nullptr;
    float m_flStartedAt = 0;
    std::optional<float> m_SpokenAt;  // typed out and said to the end
};

// Every time is in seconds since the menu's pictures were there.
struct State {
    Page m_Page = Page::CLOSED;
    Facts m_Facts;

    bool m_bLoaded = false;
    int m_iFramesShown = 0;  // before loading
    float m_flTime = 0;
    std::optional<float> m_ClosedAt;  // it fades out from then on

    int m_iFocusedButton = TRICKS;
    SoulRow m_SoulRow;
    Question m_Question;
    CardList m_List;
    CardDetail m_Detail;
    Goodbye m_Goodbye;
    Pictures m_Pictures;
} g_State;

Colour Faded(Colour colour, float flOpacity) { return {colour.m_flR, colour.m_flG, colour.m_flB, colour.m_flA * flOpacity}; }

// A line with the PC's drop shadow (1, 2 units, black 0.8), its middle at y, in a font at another size than it was baked at.
void Write(const Ui &ui, const char *pszFontName, const std::string &text, float x, float y, Align align, Colour colour, float flScale = 1, bool bShadow = true)
{
    const UiFont *pFont = FindFont(ui, pszFontName);
    if (pFont == nullptr)
        return;
    auto draw = [&](float flPx, float flPy, Colour c) {
        if (flScale == 1) {
            DrawText(*pFont, text, flPx, std::round(flPy + HalfHeight(*pFont)), align, c);
            return;
        }
        glPushMatrix();
        glTranslatef(flPx, flPy + HalfHeight(*pFont) * flScale, 0);
        glScalef(flScale, flScale, 1);
        DrawText(*pFont, text, 0, 0, align, c);
        glPopMatrix();
    };
    if (bShadow)
        draw(U(x) + 1, U(y) + 1, {0, 0, 0, 0.8f * colour.m_flA});
    draw(U(x), U(y), colour);
}

bool OpenPack(EventPack &pack, bool &bOpened, const std::string &path)
{
    if (!bOpened) {
        audio::LockDisc();
        bOpened = !path.empty() && pack.Open(path);
        audio::UnlockDisc();
    }
    return bOpened;
}

// Pictures are read under the disc's lock, one at a time: a voice or the music may be reading too.
void Read(const EventPack &pack, const char *pszName, EventPicture &picture)
{
    audio::LockDisc();
    pack.Load(pszName, picture);
    audio::UnlockDisc();
}

void LoadMenu()
{
    State &s = g_State;
    if (g_pEvents != nullptr)
        for (const PictureName &one : PICTURES)
            Read(*g_pEvents, one.m_pszName, s.m_Pictures.*one.m_Picture);
    if (!s.m_SoulRow.m_Ids.empty() && OpenPack(g_SoulPack, g_bSoulOpened, g_SoulPath))
        for (int iId : s.m_SoulRow.m_Ids) {
            int iIcon = soulresult::IconOf(iId);
            if (s.m_SoulRow.m_aIcons[iIcon].m_Texture == 0)
                Read(g_SoulPack, ("icon" + std::to_string(iIcon)).c_str(), s.m_SoulRow.m_aIcons[iIcon]);
        }
    s.m_bLoaded = true;
}

void LoadList()
{
    State &s = g_State;
    s.m_List.m_bLoaded = true;
    if (!OpenPack(g_BattlePack, g_bBattleOpened, g_BattlePath))
        return;
    Read(g_BattlePack, "cardback", s.m_List.m_CardBack);
    for (int i = 0; i < CARDS; i++)
        if (souls::CardUnlocked(i))
            Read(g_BattlePack, ("c" + std::to_string(i + 1) + "r" + std::to_string(std::clamp(souls::CardRank(i), 0, RANKS - 1))).c_str(), s.m_List.m_aCards[i]);
}

void FreeList()
{
    glFinish();  // the GPU done with them before they go
    EventPack::Free(g_State.m_List.m_CardBack);
    for (EventPicture &picture : g_State.m_List.m_aCards)
        EventPack::Free(picture);
    g_State.m_List.m_bLoaded = false;
}

void FreeAll()
{
    FreeList();
    State &s = g_State;
    for (const PictureName &one : PICTURES)
        EventPack::Free(s.m_Pictures.*one.m_Picture);
    for (EventPicture &picture : s.m_SoulRow.m_aIcons)
        EventPack::Free(picture);
    s = State{};
}

bool AnyNew()
{
    for (int i = 0; i < CARDS; i++)
        if (souls::CardIsNew(i))
            return true;
    return false;
}

// ---- Drawing ----

// WB_UINavButton_Text: the plate, red with white text when it has the focus.
void DrawButton(const Ui &ui, const char *pszKey, float x, float y, float w, float h, bool bFocused, float v)
{
    DrawImage(ui, bFocused ? "Base_Button_Hovered_" : "Base_Button_Normal_", U(x), U(y), U(w), U(h), {1, 1, 1, v});
    Write(ui, "main24plain", Text(ui, pszKey), x + w / 2, y + h / 2 - 2, Align::CENTRE,
          bFocused ? Colour{1, 1, 1, v} : Colour{0x3F / 255.0f, 0x3F / 255.0f, 0x45 / 255.0f, v}, 1, false);
}

// WB_Common_Frame with its heading, the board behind it.
void DrawPanel(const Ui &ui, const char *pszHeading, float v)
{
    const State &s = g_State;
    const bool bWide = IsWidescreen();
    DrawEventPicture(s.m_Pictures.m_Board, bWide ? -175.0f : 0.0f, 295, bWide ? 1790.0f : 1440.0f, 530, v);
    if (s.m_Pictures.m_Frame.m_Texture != 0)
        DrawScreenFrame(s.m_Pictures.m_Frame.m_Texture, v);
    DrawEventPicture(s.m_Pictures.m_Heading, 720 - 883 / 2.0f, 0, 883, 226, v);
    if (const UiFont *pH38 = FindFont(ui, "heading38"))
        DrawText(*pH38, Text(ui, pszHeading), U(720), U(28) + pH38->m_flAscent, Align::CENTRE, {0x2C / 255.0f, 0xCD / 255.0f, 0x84 / 255.0f, v});
}

// Where the content panel's left and right edges are.
float ContentLeft() { return IsWidescreen() ? -110.0f : 60.0f; }
float ContentRight() { return IsWidescreen() ? 1550.0f : 1380.0f; }
constexpr float CONTENT_TOP = 150, CONTENT_BOTTOM = 930;

// The Back button at the content's bottom right, B's glyph on it.
void DrawBack(const Ui &ui, float v)
{
    float x = ContentRight() - 12 - 310, y = CONTENT_BOTTOM - 4 - 56;
    DrawButton(ui, "SYS_05BTN_MNU_014", x, y, 310, 56, false, v);
    if (const UiFont *pGlyphs = FindFont(ui, "glyph28"))
        DrawButtonGlyph(ui, "glyph28", SDL_GAMEPAD_BUTTON_EAST, U(x + 34), std::round(U(y + 26) + HalfHeight(*pGlyphs)), v);
}

// How far a part is in (the In animation: each slides a few units and fades, one after the other).
struct Part {
    float m_flOpacity, m_flSlide;
};
Part PartAt(float flStart, float flFrom)
{
    float k = Smooth((g_State.m_flTime - flStart) / PART_IN);
    return {k, flFrom * (1 - k)};
}

void DrawStatus(const Ui &ui, float v)
{
    const State &s = g_State;
    const float flLeft = ContentLeft(), flTop = CONTENT_TOP;
    {
        Part p = PartAt(0.45f, -40);
        DrawEventPicture(s.m_Pictures.m_CoinBand, flLeft - 20 + p.m_flSlide, flTop + 20, 360, 85, v * p.m_flOpacity);
        Write(ui, "score", std::to_string(s.m_Facts.m_iCoins), flLeft - 20 + 100 + p.m_flSlide, flTop + 20 + 45, Align::LEFT, {1, 1, 1, v * p.m_flOpacity}, 42 / 67.5f);
    }
    {
        Part p = PartAt(0.45f, 40);
        float flRight = (IsWidescreen() ? ContentRight() - 60 : ContentRight() - 12) + p.m_flSlide, o = v * p.m_flOpacity;
        DrawEventPicture(s.m_Pictures.m_Strip, flRight - 520, flTop + 30, 520, 40, o);
        char szRound[64];
        std::snprintf(szRound, sizeof(szRound), "LEVEL%d  Round %d", s.m_Facts.m_iLevel, s.m_Facts.m_iRound);
        Write(ui, "main22", szRound, flRight - 260, flTop + 50, Align::CENTRE, Faded(DARK, o), 1, false);
        if (s.m_Facts.m_iTurn > 0)
            Write(ui, "main28", Text(ui, "SYS_05BTN_TURN_020") + " " + std::to_string(s.m_Facts.m_iTurn), flRight - 260, flTop + 96, Align::CENTRE, {1, 1, 1, o});
    }
    {
        // The LEVEL: the glass, the word, the number and the most there is, their feet together, the experience under them.
        Part p = PartAt(0.65f, -32);
        float o = v * p.m_flOpacity, x = flLeft + p.m_flSlide;
        int iLevel = match::PlayerLevel();
        const match::PlayerStatus &status = match::StatusAt(iLevel);
        int into = iLevel == match::PLAYER_LEVELS ? status.m_iToNext : s.m_Facts.m_iExperience - match::ExperienceFor(iLevel);
        float flPart = status.m_iToNext > 0 ? std::clamp(static_cast<float>(into) / static_cast<float>(status.m_iToNext), 0.0f, 1.0f) : 1;
        DrawEventPicture(s.m_Pictures.m_GaugeBase, x + 210, flTop + 262, 530, 30, o);
        if (s.m_Pictures.m_GaugeFill.m_Texture != 0 && flPart > 0)
            DrawTexture(s.m_Pictures.m_GaugeFill.m_Texture, U(x + 210), U(flTop + 262), U(530) * flPart, U(30), flPart, 1, {0, 0xBC / 255.0f, 1, o});
        Write(ui, "small", std::to_string(into) + "/" + std::to_string(status.m_iToNext), x + 210 + 265, flTop + 277, Align::CENTRE, {0, 0, 0, o}, 1, false);
        DrawEventPicture(s.m_Pictures.m_Glass, x + 60, flTop + 120, 220, 220, o);
        const UiFont *pWord = FindFont(ui, "main36plain"), *pNumber = FindFont(ui, "score");
        if (pWord != nullptr && pNumber != nullptr) {
            constexpr float WORD = 34.0f / 36, NUMBER = 75 / 67.5f, MOST = 34 / 67.5f;
            std::string now = std::to_string(iLevel);
            float flFoot = U(flTop + 250), flAt = U(x + 300);
            auto put = [&](const UiFont &font, const std::string &text, float flScale, Colour colour) {
                for (int iShadow = 1; iShadow >= 0; iShadow--) {
                    glPushMatrix();
                    glTranslatef(flAt + static_cast<float>(iShadow), flFoot + static_cast<float>(iShadow), 0);
                    glScalef(flScale, flScale, 1);
                    DrawText(font, text, 0, 0, Align::LEFT, iShadow != 0 ? Colour{0, 0, 0, 0.8f * o} : colour);
                    glPopMatrix();
                }
                flAt += MeasureText(font, text) * flScale + U(6);
            };
            put(*pWord, Text(ui, "SYS_05BTN_MNU_015"), WORD, {1, 1, 1, o});
            put(*pNumber, now, NUMBER, Faded(GREEN, o));
            put(*pNumber, "/" + std::to_string(match::PLAYER_LEVELS), MOST, {1, 1, 1, o});
        }
        // What the LEVEL gives, and in brackets what the souls add to it.
        const struct { const char *m_pszKey; int m_iValue, m_iBonus; } aRows[4] = {{"SYS_05BTN_MNU_020", status.m_iAlcoholMax, souls::MaxBonus()},
                                                                       {"SYS_05BTN_MNU_021", match::Lives(), 0},
                                                                       {"SYS_05BTN_MNU_022", status.m_iStartTricks, 0},
                                                                       {"SYS_05BTN_MNU_023", status.m_iHandLimit, souls::HandBonus()}};
        for (int i = 0; i < 4; i++) {
            Part r = PartAt(0.75f + 0.1f * static_cast<float>(i), -24);
            float y = flTop + 312 + 48 * static_cast<float>(i), flRx = flLeft + 150 + r.m_flSlide, flRo = v * r.m_flOpacity;
            Write(ui, "main24plain", Text(ui, aRows[i].m_pszKey), flRx, y + 22, Align::LEFT, {1, 1, 1, flRo});
            Write(ui, "main24plain", std::to_string(aRows[i].m_iValue), flRx + 482, y + 22, Align::RIGHT, {1, 1, 1, flRo});
            if (aRows[i].m_iBonus > 0)
                Write(ui, "main24plain", "(+" + std::to_string(aRows[i].m_iBonus) + ")", flRx + 500, y + 22, Align::LEFT, {1, 1, 1, flRo});
            DrawEventPicture(s.m_Pictures.m_Line, flRx, y + 44, 600, 2, 0.5f * flRo);
        }
    }
    // The souls swallowed last (RecentAcquiredSoulIDs: five at most, the newest at the right).
    Part p = PartAt(1.25f, 24);
    float o = v * p.m_flOpacity;
    Write(ui, "main24plain", Text(ui, "SYS_05BTN_MNU_024"), flLeft + 154, flTop + 540 + 20 + p.m_flSlide, Align::LEFT, {1, 1, 1, o});
    for (int i = 0; i < static_cast<int>(s.m_SoulRow.m_Ids.size()); i++) {
        float x = flLeft + 140 + 112 * static_cast<float>(i), y = flTop + 605 + p.m_flSlide;
        if (s.m_SoulRow.m_Focused == i)
            DrawRectangle(U(x), U(y), U(112), U(112), {1, 1, 1, 0.14f * o});
        DrawEventPicture(s.m_SoulRow.m_aIcons[soulresult::IconOf(s.m_SoulRow.m_Ids[static_cast<size_t>(i)])], x + 8, y + 2, 96, 108, o);
    }
}

// SoulPopup over the status rows: the name on its strip and what the soul does.
void DrawSoul(const Ui &ui, float v)
{
    const State &s = g_State;
    if (!s.m_SoulRow.m_Focused || *s.m_SoulRow.m_Focused >= static_cast<int>(s.m_SoulRow.m_Ids.size()))
        return;
    float x = ContentLeft() + 55, y = CONTENT_TOP + 380;
    DrawRectangle(U(x + 8), U(y + 8), U(838), U(184), {0x1C / 255.0f, 0x19 / 255.0f, 0x1F / 255.0f, 0.97f * v});
    DrawEventPicture(s.m_Pictures.m_Box, x, y, 854, 200, v);
    DrawEventPicture(s.m_Pictures.m_Strip, x + 427 - 260, y + 22, 520, 36, v);
    std::string key = souls::Get(s.m_SoulRow.m_Ids[static_cast<size_t>(*s.m_SoulRow.m_Focused)]).m_pszKey;
    Write(ui, "main22", Text(ui, (key + "_NAME").c_str()), x + 427, y + 40, Align::CENTRE, Faded(DARK, v), 1, false);
    if (const UiFont *pSmall = FindFont(ui, "small")) {
        float flLine = U(y + 22 + 36 + 14);
        for (const std::string &text : WrapText(*pSmall, Text(ui, (key + "_TEXT").c_str()), U(734))) {
            DrawText(*pSmall, text, U(x + 60) + 1, std::round(flLine + pSmall->m_flAscent) + 1, Align::LEFT, {0, 0, 0, 0.8f * v});
            DrawText(*pSmall, text, U(x + 60), std::round(flLine + pSmall->m_flAscent), Align::LEFT, Faded(GREEN, v));
            flLine += pSmall->m_flLineHeight;
        }
    }
}

void DrawMenu(const Ui &ui, float v)
{
    const State &s = g_State;
    float flGrown = 1.05f - 0.05f * Smooth(s.m_flTime / IN_SCALE);
    glPushMatrix();
    glTranslatef(320, 240, 0);
    glScalef(flGrown, flGrown, 1);
    glTranslatef(-320, -240, 0);
    DrawPanel(ui, "SYS_05BTN_MNU_000", v);
    DrawStatus(ui, v);
    float x = IsWidescreen() ? ContentLeft() + 910 : ContentRight() - 12 - 480;
    for (int i = 0; i < BUTTONS; i++) {
        Part p = PartAt(0.65f + 0.12f * static_cast<float>(i), 40);
        DrawButton(ui, i == TUTORIAL && tutorial::On() ? "TUTORIAL_ON" : BUTTON_KEYS[i], x + p.m_flSlide, CONTENT_TOP + 220 + 98 * static_cast<float>(i), 480, 72, !s.m_SoulRow.m_Focused && s.m_iFocusedButton == i, v * p.m_flOpacity);
    }
    if (AnyNew())  // the badge by Drunken Deception: a card not looked at since it was won or rose
        Write(ui, "main22", Text(ui, "SYS_05BTN_MNU_030"), x + 2, CONTENT_TOP + 220 - 16, Align::LEFT, Faded(PINK, v * PartAt(0.65f, 0).m_flOpacity));
    DrawBack(ui, v * PartAt(1.2f, 0).m_flOpacity);
    DrawSoul(ui, v);
    glPopMatrix();
}

std::string CardName(const Ui &ui, int iCard, int iRank)
{
    char szKey[32];
    std::snprintf(szKey, sizeof(szKey), "SYS_00TRK_%02d_00", iCard + 1);
    return Text(ui, szKey) + " " + Text(ui, ("SYS_00TRK_00_0" + std::to_string(iRank + 1)).c_str());
}

// WB_TrickList: the ten cards five to a row, one unknown by its back; the one open large at the left with a panel for each of its ranks.
void DrawList(const Ui &ui, float v)
{
    const State &s = g_State;
    DrawRectangle(0, 0, 640, 480, {0, 0, 0, 0.5f * v});
    DrawPanel(ui, "SYS_05BTN_MNU_010", v);
    for (int i = 0; i < CARDS; i++) {
        float x = 720 - 530 + 212 * static_cast<float>(i % 5), y = CONTENT_TOP + 15 + 341 * static_cast<float>(i / 5);
        bool bKnown = souls::CardUnlocked(i);
        DrawEventPicture(bKnown ? s.m_List.m_aCards[i] : s.m_List.m_CardBack, x + 16, y + 5, 180, 311, v);
        if (s.m_List.m_iSelected == i) {
            Colour c = Faded(GREEN, v);
            DrawRectangle(U(x + 14), U(y + 3), U(184), U(4), c);
            DrawRectangle(U(x + 14), U(y + 314), U(184), U(4), c);
            DrawRectangle(U(x + 14), U(y + 3), U(4), U(315), c);
            DrawRectangle(U(x + 194), U(y + 3), U(4), U(315), c);
        }
        if (bKnown && souls::CardIsNew(i))
            Write(ui, "main22", Text(ui, "SYS_05BTN_MNU_030"), x + 106, y + 16, Align::CENTRE, Faded(PINK, v));
    }
    DrawBack(ui, v);
    if (s.m_Page != Page::DETAIL)
        return;
    float d = v * Smooth((s.m_flTime - s.m_Detail.m_flOpenedAt) / DETAIL_FADE);
    DrawRectangle(0, 0, 640, 480, {0, 0, 0, 0.75f * d});
    bool bKnown = souls::CardUnlocked(s.m_List.m_iSelected);
    int iRank = std::clamp(souls::CardRank(s.m_List.m_iSelected), 0, RANKS - 1);
    // The PC has the card 652 left of the middle and the panels (789 x 197 at 1.25) on it; on 4:3 both are closer and the panels narrower.
    const bool bWide = IsWidescreen();
    float flCardX = bWide ? 68.0f : 170.0f, flPanelX = bWide ? 227.0f : 330.0f, flPanelW = bWide ? 986.0f : 940.0f;
    DrawEventPicture(bKnown ? s.m_List.m_aCards[s.m_List.m_iSelected] : s.m_List.m_CardBack, flCardX - 112.5f, 572 - 200, 225, 400, d);
    constexpr float H = 190;
    for (int r = 0; r < RANKS; r++) {
        // A rank not reached yet keeps its secret: "???". (A guess: the PC's panel has the text, but not when it shows.)
        bool bReached = bKnown && r <= iRank;
        float y = 160 + (H + 4) * static_cast<float>(r), flMiddle = flPanelX + flPanelW / 2;
        DrawRectangle(U(flPanelX + 7), U(y + 7), U(flPanelW - 14), U(H - 14), {0x1C / 255.0f, 0x19 / 255.0f, 0x1F / 255.0f, 0.8f * d});
        DrawEventPicture(s.m_Pictures.m_Box, flPanelX, y, flPanelW, H, d);
        DrawEventPicture(s.m_Pictures.m_Strip, flMiddle - 350, y + 16, 700, 38, d);
        Write(ui, "main22", bReached ? CardName(ui, s.m_List.m_iSelected, r) : Text(ui, "SYS_05BTN_MNU_050"), flMiddle, y + 35, Align::CENTRE, {0, 0, 0, d}, 1, false);
        if (s.m_Detail.m_aRankWasNew[r])
            Write(ui, "main22", Text(ui, "SYS_05BTN_MNU_030"), flPanelX + 62, y + 35, Align::LEFT, Faded(PINK, d));
        if (!bReached)
            continue;
        char szKey[32];
        std::snprintf(szKey, sizeof(szKey), "SYS_00TRK_%02d_0%d", s.m_List.m_iSelected + 1, r + 1);
        if (const UiFont *pSmall = FindFont(ui, "small")) {
            std::vector<std::string> lines = WrapText(*pSmall, Text(ui, szKey), U(flPanelW - 90));
            float flStep = std::min(pSmall->m_flLineHeight, U(78) / static_cast<float>(lines.size()));
            float flLine = U(y + 97) - flStep * static_cast<float>(lines.size() - 1) / 2;
            for (const std::string &text : lines) {
                DrawText(*pSmall, text, U(flMiddle), std::round(flLine + HalfHeight(*pSmall)), Align::CENTRE, {0, 0xEC / 255.0f, 0x8B / 255.0f, d});
                flLine += flStep;
            }
        }
        DrawEventPicture(s.m_Pictures.m_Line, flPanelX + 60, y + 142, flPanelW - 120, 3, 0.8f * d);
        std::string need = Text(ui, "SYS_05BTN_MNU_051");
        if (size_t nAt = need.find("{0}"); nAt != std::string::npos)
            need.replace(nAt, 3, std::to_string(match::TrickRequiredAt(static_cast<match::Trick>(s.m_List.m_iSelected), r)));
        Write(ui, "small", need, flMiddle, y + 162, Align::CENTRE, {1, 1, 1, d}, 1, false);
    }
    DrawBack(ui, d);
}

void Close()
{
    g_State.m_Page = Page::MENU;
    g_State.m_ClosedAt = g_State.m_flTime;
}

} // namespace

void Init(const EventPack &eventPack, const std::string &soulFile, const std::string &battleFile)
{
    g_pEvents = &eventPack;
    g_SoulPath = soulFile;
    g_BattlePath = battleFile;
}

void Open(const Facts &facts)
{
    if (IsOpen())
        return;
    g_State = State{};
    g_State.m_Page = Page::MENU;
    g_State.m_Facts = facts;
    const souls::State &owned = souls::Owned();
    for (int i = 0; i < owned.m_iRecentCount; i++)
        g_State.m_SoulRow.m_Ids.push_back(owned.m_Recent[static_cast<size_t>(i)]);
    // WB_GameMenu's Construct: CS_Battle_Pose (the line there is goes, one of five of hers comes), then the sound OpenMenu.
    std::string line;
    if (audio::Speaking(line) >= 0)
        audio::StopSound(line.c_str());
    audio::PlaySound(GREETINGS[SDL_GetTicks() % std::size(GREETINGS)]);
    audio::PlaySound("OpenMenu");
}

bool IsOpen() { return g_State.m_Page != Page::CLOSED; }

bool Covers() { return IsOpen() && g_State.m_bLoaded && !g_State.m_ClosedAt && g_State.m_flTime >= FADE_IN; }

void Reset()
{
    if (IsOpen())
        FreeAll();
}

Asked Update(const Ui &ui, const settings::Input &input, float flSeconds)
{
    State &s = g_State;
    if (s.m_Page == Page::CLOSED)
        return Asked::NOTHING;
    if (!s.m_bLoaded) {  // after a frame has shown the dim: the pictures take a moment of disc time
        if (++s.m_iFramesShown >= 2)
            LoadMenu();
        return Asked::NOTHING;
    }
    s.m_flTime += flSeconds;
    if (s.m_ClosedAt) {
        if (s.m_flTime - *s.m_ClosedAt < OUT)
            return Asked::NOTHING;
        FreeAll();
        return Asked::CLOSED;
    }
    auto focusSound = [] { audio::PlaySound("FocusButton"); };
    switch (s.m_Page) {
    case Page::CLOSED:
        break;
    case Page::MENU: {
        int iSouls = static_cast<int>(s.m_SoulRow.m_Ids.size());
        if (input.m_bB) {
            audio::PlaySound("CancelSelected");
            Close();
        } else if (s.m_SoulRow.m_Focused) {  // in the soul row: its ends lead back to the buttons
            const int iFocused = *s.m_SoulRow.m_Focused;
            if (input.m_bLeft && iFocused > 0) {
                s.m_SoulRow.m_Focused = iFocused - 1;
                focusSound();
            } else if (input.m_bRight || input.m_bUp) {
                if (input.m_bRight && iFocused + 1 < iSouls)
                    s.m_SoulRow.m_Focused = iFocused + 1;
                else
                    s.m_SoulRow.m_Focused.reset();
                focusSound();
            }
        } else if (input.m_bUp || input.m_bDown) {
            s.m_iFocusedButton = (s.m_iFocusedButton + (input.m_bDown ? 1 : BUTTONS - 1)) % BUTTONS;
            focusSound();
        } else if (input.m_bLeft && iSouls > 0) {
            s.m_SoulRow.m_Focused = iSouls - 1;
            focusSound();
        } else if (input.m_bA) {
            audio::PlaySound("ClickButton");
            if (s.m_iFocusedButton == TRICKS) {
                s.m_Page = Page::LIST;
                s.m_List.m_flOpenedAt = s.m_flTime;
                s.m_List.m_ClosedAt.reset();
                LoadList();
            } else if (s.m_iFocusedButton == SETTINGS) {
                s.m_Page = Page::SETTINGS;
                settings::Open(false);
            } else if (s.m_iFocusedButton == TUTORIAL) {
                tutorial::Turn(!tutorial::On());  // on: every tip again
            } else {
                audio::PlaySound("Opendialog");
                s.m_Page = Page::QUESTION;
                s.m_Question = {.m_bQuitsGame = s.m_iFocusedButton == QUIT_GAME};
            }
        }
        break;
    }
    case Page::QUESTION:
        if (input.m_bUp || input.m_bDown) {
            s.m_Question.m_Answer = s.m_Question.m_Answer == YES ? NO : YES;
            focusSound();
        }
        if (input.m_bB || (input.m_bA && s.m_Question.m_Answer == NO)) {
            audio::PlaySound("CancelSelected");
            s.m_Page = Page::MENU;
        } else if (input.m_bA) {
            audio::PlaySound("ClickButton");
            if (!s.m_Question.m_bQuitsGame)
                return Asked::TITLE;
            // CS_Menu_Exit: the jingle over the song going down, 3 s to black, one of her goodbyes by itself.
            audio::SetMusicVolume(0, 0.3f);
            audio::PlaySound("me007");
            s.m_Page = Page::GOODBYE;
            s.m_Goodbye.m_flStartedAt = s.m_flTime;
            s.m_Goodbye.m_pszLine = GOODBYES[SDL_GetTicks() % std::size(GOODBYES)];
#ifdef MENU_TEST
            s.m_Goodbye.m_pszLine = GOODBYES[1];  // the longest
#endif
            audio::PlaySound(s.m_Goodbye.m_pszLine);
        }
        break;
    case Page::SETTINGS:
        if (!settings::Update(input, flSeconds))
            s.m_Page = Page::MENU;
        break;
    case Page::LIST: {
        if (s.m_List.m_ClosedAt) {
            if (s.m_flTime - *s.m_List.m_ClosedAt >= LIST_FADE) {
                FreeList();
                s.m_Page = Page::MENU;
            }
            break;
        }
        if (input.m_bB) {
            audio::PlaySound("CancelSelected");
            s.m_List.m_ClosedAt = s.m_flTime;
            break;
        }
        int iTo = s.m_List.m_iSelected;
        if (input.m_bLeft && iTo % 5 > 0)
            iTo--;
        else if (input.m_bRight && iTo % 5 < 4)
            iTo++;
        else if (input.m_bUp && iTo >= 5)
            iTo -= 5;
        else if (input.m_bDown && iTo < 5)
            iTo += 5;
        if (iTo != s.m_List.m_iSelected) {
            s.m_List.m_iSelected = iTo;
            focusSound();
        }
        if (input.m_bA && souls::CardUnlocked(s.m_List.m_iSelected)) {
            audio::PlaySound("ClickButton");
            s.m_Page = Page::DETAIL;
            s.m_Detail.m_flOpenedAt = s.m_flTime;
            int iSeen = souls::Owned().m_SeenRank[static_cast<size_t>(s.m_List.m_iSelected)], iRank = std::clamp(souls::CardRank(s.m_List.m_iSelected), 0, RANKS - 1);
            for (int r = 0; r < RANKS; r++)
                s.m_Detail.m_aRankWasNew[r] = r >= iSeen && r <= iRank;
            souls::SeeCard(s.m_List.m_iSelected);
        } else if (input.m_bA) {
            audio::PlaySound("CancelSelected");  // (nothing to tell of a card not won yet)
        }
        break;
    }
    case Page::DETAIL:
        if (input.m_bA || input.m_bB) {
            audio::PlaySound("CancelSelected");
            s.m_Page = Page::LIST;
        }
        break;
    case Page::GOODBYE:
        // @Dialogue Auto: on once it is typed and spoken; then @Wait 1.25.
        if (float flTyping = static_cast<float>(CountCharacters(Text(ui, s.m_Goodbye.m_pszLine))) / settings::CharactersPerSecond();
            !s.m_Goodbye.m_SpokenAt && s.m_flTime - s.m_Goodbye.m_flStartedAt > std::max(GOODBYE_FADE, flTyping) && !audio::SoundPlaying(s.m_Goodbye.m_pszLine))
            s.m_Goodbye.m_SpokenAt = s.m_flTime;
        if (s.m_Goodbye.m_SpokenAt && s.m_flTime - *s.m_Goodbye.m_SpokenAt >= GOODBYE_HOLD)
            return Asked::QUIT;
        break;
    }
    return Asked::NOTHING;
}

void Draw(const Ui &ui)
{
    const State &s = g_State;
    if (s.m_Page == Page::CLOSED)
        return;
    float v = s.m_ClosedAt ? 1 - Smooth((s.m_flTime - *s.m_ClosedAt) / OUT) : Smooth(s.m_flTime / FADE_IN);
    DrawRectangle(0, 0, 640, 480, {0, 0, 0, 0.8f * (s.m_bLoaded ? std::max(v, s.m_ClosedAt ? 0.0f : 0.3f) : 0.3f)});
    if (!s.m_bLoaded)
        return;
    if (s.m_Page == Page::LIST || s.m_Page == Page::DETAIL) {
        DrawList(ui, s.m_List.m_ClosedAt ? 1 - Smooth((s.m_flTime - *s.m_List.m_ClosedAt) / LIST_FADE) : Smooth((s.m_flTime - s.m_List.m_flOpenedAt) / LIST_FADE));
        return;
    }
    if (s.m_Page == Page::SETTINGS) {
        settings::Draw(ui);
        return;
    }
    DrawMenu(ui, v);
    if (s.m_Page == Page::QUESTION)
        DrawQuestion(ui, s.m_Question.m_bQuitsGame ? "SYS_05BTN_MNU_041" : "SYS_05BTN_MNU_040", s.m_Question.m_Answer);
    if (s.m_Page == Page::GOODBYE) {
        float flSince = s.m_flTime - s.m_Goodbye.m_flStartedAt;
        DrawRectangle(0, 0, 640, 480, {0, 0, 0, std::clamp(flSince / GOODBYE_FADE, 0.0f, 1.0f)});
        if (const UiFont *pMain24 = FindFont(ui, "main24"))
            DrawText(*pMain24, Text(ui, s.m_Goodbye.m_pszLine), 320, U(25) + pMain24->m_flAscent, Align::CENTRE, {1, 1, 1, 1}, {0, 0, 0, 0.8f},
                     static_cast<int>(1 + flSince * settings::CharactersPerSecond()), SPOKEN_SLANT);
    }
}

} // namespace menu
