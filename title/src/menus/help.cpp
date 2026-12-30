// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "menus/help.hpp"

#include <GL/gl.h>

#include <algorithm>
#include <cmath>

#include "graphics/res.hpp"
#include "system/audio.hpp"
#include "menus/intro.hpp"

namespace help {
namespace {
constexpr float FADE = 0.2f;
constexpr int KINDS = 8;
constexpr const char *KEYS[KINDS][2] = {
    {"HELP_000_TITLE", "HELP_000_TEXT"}, {"HELP_060_TITLE", "HELP_060_TEXT"}, {"SYS_DIALOGUE_99inHELL_TITLE", "SYS_DIALOGUE_99inHELL_TEXT"},
    {"HELP_010_TITLE", "HELP_010_TEXT"}, {"HELP_020_TITLE", "HELP_020_TEXT"}, {"HELP_030_TITLE", "HELP_030_TEXT"},
    {"HELP_040_TITLE", "HELP_040_TEXT"}, {"HELP_050_TITLE", "HELP_050_TEXT"}};

bool g_aSeenKinds[KINDS] = {}, g_bShowing = false;
std::vector<Page> g_Shown;
size_t g_nPage = 0;
float g_flClock = 0, g_flClosedAt = -1;
EventPicture g_NoteBoard;

constexpr char NOTE_RES[] = {
#embed "../../resource/ui/note.res"
    , 0};
res::File g_NoteLayout("note.res", NOTE_RES);
} // namespace

bool Seen(Kind kind) { return g_aSeenKinds[static_cast<int>(kind)]; }
void SetSeen(Kind kind, bool bSeen) { g_aSeenKinds[static_cast<int>(kind)] = bSeen; }
bool Showing() { return g_bShowing; }
float Age() { return g_flClock; }

Page PageOf(const Ui &ui, Kind kind)
{
    const char *const *pszKeys = KEYS[static_cast<int>(kind)];
    return {Text(ui, pszKeys[0]), Text(ui, pszKeys[1])};
}

namespace {
// The line of what to press, its middle at x: words in the text's font, buttons in the pad's.
void DrawPress(const Ui &ui, const std::string &press, float x, float flBaseline, float flOpacity)
{
    const UiFont *pWords = FindFont(ui, "main22"), *pGlyphs = FindFont(ui, "glyph28");
    if (pWords == nullptr || pGlyphs == nullptr)
        return;
    struct Button {
        const char *m_pszName, *m_pszGlyph;
        SDL_GamepadButton m_Button;
    };
    static constexpr Button BUTTONS[] = {
        {"{A}", "⇓", SDL_GAMEPAD_BUTTON_SOUTH}, {"{B}", "⇒", SDL_GAMEPAD_BUTTON_EAST}, {"{X}", "⇐", SDL_GAMEPAD_BUTTON_WEST},
        {"{Y}", "⇑", SDL_GAMEPAD_BUTTON_NORTH}, {"{LEFT} {RIGHT}", "⇎", SDL_GAMEPAD_BUTTON_INVALID}, {"{LEFT}", "⇎", SDL_GAMEPAD_BUTTON_INVALID},
        {"{RIGHT}", "⇎", SDL_GAMEPAD_BUTTON_INVALID}, {"{LSTICK}", "⇋", SDL_GAMEPAD_BUTTON_INVALID}, {"{RSTICK}", "⇌", SDL_GAMEPAD_BUTTON_INVALID}};
    auto pass = [&](float flAt, bool bDraw) {
        const float flFrom = flAt;
        for (size_t i = 0; i < press.size();) {
            const Button *pFound = nullptr;
            for (const Button &button : BUTTONS)
                if (pFound == nullptr && press.compare(i, std::string(button.m_pszName).size(), button.m_pszName) == 0)
                    pFound = &button;
            if (pFound != nullptr) {
                const float flFoot = flBaseline - HalfHeight(*pWords) + HalfHeight(*pGlyphs);
                if (bDraw && pFound->m_Button != SDL_GAMEPAD_BUTTON_INVALID)
                    DrawButtonGlyph(ui, "glyph28", pFound->m_Button, std::round(flAt), std::round(flFoot), flOpacity);
                else if (bDraw)
                    DrawText(*pGlyphs, pFound->m_pszGlyph, std::round(flAt), std::round(flFoot), Align::LEFT, {1, 1, 1, flOpacity});
                flAt += MeasureText(*pGlyphs, pFound->m_pszGlyph);
                i += std::string(pFound->m_pszName).size();
                continue;
            }
            size_t nEnd = press.find('{', i);
            std::string word = press.substr(i, nEnd == std::string::npos ? std::string::npos : nEnd - i);
            if (bDraw)
                DrawText(*pWords, word, std::round(flAt), std::round(flBaseline), Align::LEFT, {0x2C / 255.0f, 0xCD / 255.0f, 0x84 / 255.0f, flOpacity});
            flAt += MeasureText(*pWords, word);
            i += word.size();
        }
        return flAt - flFrom;
    };
    pass(x - pass(0, false) / 2, true);
}
} // namespace

void Open(Kind kind, const Ui &ui, const EventPack &events)
{
    SetSeen(kind, true);
    Open({PageOf(ui, kind)}, events);
}

void Open(std::vector<Page> pages, const EventPack &events)
{
    if (pages.empty())
        return;
    g_Shown = std::move(pages);
    g_nPage = 0;
    g_bShowing = true;
    g_flClock = 0;
    g_flClosedAt = -1;
    audio::LockDisc();
    events.Load("notesbg", g_NoteBoard);
    audio::UnlockDisc();
    audio::PlaySound("Opendialog");
}

void Update(bool bNext, bool bClose, float flSeconds, int iTurn)
{
    g_flClock += flSeconds;
    if (bNext && g_flClock > FADE) {
        if (g_nPage + 1 < g_Shown.size())
            iTurn = 1;
        else
            bClose = true;
    }
    if (g_flClosedAt < 0 && (iTurn > 0 ? g_nPage + 1 < g_Shown.size() : iTurn < 0 && g_nPage > 0)) {
        g_nPage += iTurn > 0 ? 1 : -1;
        audio::PlaySound("FocusButton");
    }
#ifdef TITLE_TEST
    bClose = bClose || g_flClock > 3;  // unattended
#endif
    if (bClose && g_flClosedAt < 0 && g_flClock > FADE) {
        g_flClosedAt = g_flClock;
        audio::PlaySound("ClickButton");
    }
    if (g_flClosedAt >= 0 && g_flClock - g_flClosedAt >= FADE) {
        g_bShowing = false;
        glFinish();  // the GPU done with it before it goes
        EventPack::Free(g_NoteBoard);
    }
}

void Draw(const Ui &ui)
{
    if (!g_bShowing)
        return;
    float v = Smooth(g_flClosedAt >= 0 ? 1 - (g_flClock - g_flClosedAt) / FADE : g_flClock / FADE);
    DrawNote(ui, g_NoteBoard, g_Shown[g_nPage], v, g_nPage + 1 < g_Shown.size() ? "HELP_NEXT" : "SYS_05BTN_MNU_060");
    if (g_Shown.size() > 1)
        DrawPress(ui, "{LEFT} {RIGHT} Page " + std::to_string(g_nPage + 1) + " / " + std::to_string(g_Shown.size()) + "      {B} Close", U(720), U(860), v);
}

void DrawMark(const Ui &ui, float flCx, float flCy, float flSize, bool bKeyed, float flOpacity)
{
    DrawImage(ui, "HELP_ICON", U(flCx - flSize / 2), U(flCy - flSize / 2), U(flSize), U(flSize), {1, 1, 1, flOpacity});
    if (const UiFont *pGlyphs = FindFont(ui, "glyph28"); pGlyphs != nullptr && bKeyed)
        DrawButtonGlyph(ui, "glyph28", SDL_GAMEPAD_BUTTON_NORTH, std::round(U(flCx - flSize * 0.24f)) - 17, std::round(U(flCy) + HalfHeight(*pGlyphs)), flOpacity);
}

void DrawNote(const Ui &ui, const EventPicture &board, const Page &page, float flShown, const char *pszButton)
{
    DrawRectangle(0, 0, 640, 480, {0, 0, 0, page.m_flDim * flShown});
    res::Values values;
    values.m_Texts = {{"title", page.m_Title}, {"text", page.m_Text}, {"button", pszButton}};
    values.m_Pictures = {{"board", board.m_Texture}};
    values.m_CentreY = page.m_flCentre;
    if (!page.m_Press.empty())
        values.m_Drawers["Press"] = [&](const res::Rect &r, const UiFont *pFont) { DrawPress(ui, page.m_Press, U(r.x + r.w / 2), U(r.y) + pFont->m_flAscent, flShown); };
    g_NoteLayout.Draw(ui, values, flShown);
}

} // namespace help
