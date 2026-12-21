// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "menus/intro.hpp"
#include "graphics/screen.hpp"

#include <GL/gl.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "system/audio.hpp"
#include "system/movie.hpp"

namespace movie = pukey::video;

namespace {

// WB_Boot's Start animation (60000 ticks a second): the request and Femme fade in over 0.5 s, stay, and fade out from
// 5 s to 5.5 s, cubic with flat tangents.
constexpr float FADE_IN_END = 0.5f, FADE_OUT_START = 5.0f, NOTICE_END = 5.5f;
constexpr float FINAL_FADE = 0.5f;  // to black after the movie (OnFinishFadeOut)

// The request: WB_Boot's Attention box, anchored at the centre, its left edge 650 units left of it, 800 units tall
// about the middle. Its text wraps at 1150 units on the PC; on a 4:3 screen that would run under Femme, so it wraps at
// 940 there.
constexpr float ATTENTION_LEFT = 720 - 650, ATTENTION_TOP = 540 - 400, ATTENTION_HEIGHT = 800;
constexpr Colour HEADING = {0xD0 / 255.0f, 0x19 / 255.0f, 0x61 / 255.0f, 1};

float NoticeOpacity(float t)
{
    if (t < FADE_IN_END)
        return Smooth(t / FADE_IN_END);
    if (t < FADE_OUT_START)
        return 1;
    return 1 - Smooth((t - FADE_OUT_START) / (NOTICE_END - FADE_OUT_START));
}

void DrawNotice(const Ui &ui, float flOpacity, float flSeconds)
{
    const UiFont *pHeading = FindFont(ui, "main36plain");
    const UiFont *pBody = FindFont(ui, "main24plain");
    if (pHeading == nullptr || pBody == nullptr)
        return;
    const float flAttentionWidth = IsWidescreen() ? 1150 : 940;
    std::vector<std::string> headingLines = WrapText(*pHeading, Text(ui, "SYS_ATTENTION_010"), U(flAttentionWidth));
    std::vector<std::string> bodyLines = WrapText(*pBody, Text(ui, "SYS_ATTENTION_020"), U(flAttentionWidth));
    float flHeadingHeight = pHeading->m_flLineHeight * static_cast<float>(headingLines.size());
    float flBodyHeight = pBody->m_flLineHeight * static_cast<float>(bodyLines.size());
    float flTotal = flHeadingHeight + U(36) + flBodyHeight;
    float y = U(ATTENTION_TOP) + (U(ATTENTION_HEIGHT) - flTotal) / 2;  // the spacers above and below share what is left
    float x = U(ATTENTION_LEFT);
    for (const std::string &line : headingLines) {
        DrawText(*pHeading, line, x, y + pHeading->m_flAscent, Align::LEFT, {HEADING.m_flR, HEADING.m_flG, HEADING.m_flB, flOpacity});
        y += pHeading->m_flLineHeight;
    }
    y += U(36);
    for (const std::string &line : bodyLines) {
        if (!line.empty())
            DrawText(*pBody, line, x, y + pBody->m_flAscent, Align::LEFT, {1, 1, 1, flOpacity});
        y += pBody->m_flLineHeight;
    }

    // Femme: the movie's whole frame is drawn 960 x 540 units, its top left 644 units left of the right edge and 548
    // up from the bottom (most of it off the screen); her drawings cover the crop of it.
    Pinned right(Side::RIGHT);
    float flFrameX = 1440 - 644, flFrameY = 1080 - 548;
    // As she fades out she is sucked away: the Start animation turns her widget 90 degrees and shrinks it to nothing
    // about its middle (the 960 x 540 box's centre), cubic, over the fade (5 s to 5.5 s).
    float flGone = Smooth((flSeconds - FADE_OUT_START) / (NOTICE_END - FADE_OUT_START));
    float flPivotX = U(flFrameX + 480), flPivotY = U(flFrameY + 270);
    glTranslatef(flPivotX, flPivotY, 0);
    glRotatef(90 * flGone, 0, 0, 1);  // y down: clockwise on the screen, as UMG's angle
    glScalef(1 - flGone, 1 - flGone, 1);
    glTranslatef(-flPivotX, -flPivotY, 0);
    DrawBootFemme(ui, flSeconds, flFrameX, flFrameY, flOpacity);
}

// The whole 16:9 picture across the screen: on 4:3 with black above and below.
void DrawMovie(const movie::Movie &opening)
{
    if (opening.m_uTexture == 0)
        return;
    float flAspect = movie::PictureAspect(opening);
    float flHeight = (640 + 2 * g_flSideRoom) / (flAspect > 0 ? flAspect : 16.0f / 9.0f);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    DrawTexture(opening.m_uTexture, 0, (480 - flHeight) / 2, 640, flHeight, 1, 1);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
}

enum class Phase { NOTICE, MOVIE, FADE };

} // namespace

float DrawButtonGlyph(const Ui &ui, const char *pszFontName, SDL_GamepadButton button, float x, float flBaseline, float flOpacity)
{
    const UiFont *pFont = FindFont(ui, pszFontName);
    if (pFont == nullptr)
        return 0;
    const char *pszGlyph = "";
    Colour colour = {1, 1, 1, flOpacity};
    switch (button) {  // the XBox pad's colours: a minor change from the PC's white glyphs, to read as the pad's buttons
    case SDL_GAMEPAD_BUTTON_SOUTH: pszGlyph = "⇓"; colour = {0.42f, 0.78f, 0.25f, flOpacity}; break;
    case SDL_GAMEPAD_BUTTON_EAST: pszGlyph = "⇒"; colour = {0.90f, 0.22f, 0.20f, flOpacity}; break;
    case SDL_GAMEPAD_BUTTON_WEST: pszGlyph = "⇐"; colour = {0.20f, 0.50f, 0.95f, flOpacity}; break;
    case SDL_GAMEPAD_BUTTON_NORTH: pszGlyph = "⇑"; colour = {0.98f, 0.80f, 0.15f, flOpacity}; break;
    case SDL_GAMEPAD_BUTTON_START: pszGlyph = "⇸"; break;
    case SDL_GAMEPAD_BUTTON_BACK: pszGlyph = "⇷"; break;
    case SDL_GAMEPAD_BUTTON_LEFT_STICK: pszGlyph = "\u21f1"; break;  // the left stick moved (the PC's WASD for "Move")
    default: break;
    }
    DrawText(*pFont, pszGlyph, x, flBaseline, Align::LEFT, colour);
    return MeasureText(*pFont, pszGlyph);
}

void DrawMenuButton(const Ui &ui)
{
    DrawImage(ui, "POSEMENU", U(60) - g_flSideRoom, U(35), U(98), U(59));
    DrawButtonGlyph(ui, "glyph28", SDL_GAMEPAD_BUTTON_START, U(60 - 20) + 2 - g_flSideRoom, U(35 + 59 + 10), 1);
}

void DrawSkipButton(const Ui &ui, float flOpacity, float flRight, float flBottom, SDL_GamepadButton button)
{
    // WB_Common_SkipButton: a 220 x 60 box 54 units in from the right and 24 up from the bottom, black at 85% with a
    // 2-unit white outline at 60%, "Skip" in Font_Main 22 (#EEEEEE) in the middle. The A glyph before the word is the
    // console's: on the PC the button is clicked.
    Pinned pinned(Side::RIGHT);
    float x = U(1440 - flRight - 220), y = U(1080 - flBottom - 60), w = U(220), h = U(60), flLine = std::max(1.0f, std::round(U(2)));
    x = std::round(x);
    y = std::round(y);
    w = std::round(w);
    h = std::round(h);
    DrawRectangle(x, y, w, h, {0, 0, 0, 0.85f * flOpacity});
    Colour edge = {1, 1, 1, 0.6f * flOpacity};
    DrawRectangle(x, y, w, flLine, edge);
    DrawRectangle(x, y + h - flLine, w, flLine, edge);
    DrawRectangle(x, y + flLine, flLine, h - 2 * flLine, edge);
    DrawRectangle(x + w - flLine, y + flLine, flLine, h - 2 * flLine, edge);
    const UiFont *pLabel = FindFont(ui, "main22");
    const UiFont *pGlyphs = FindFont(ui, "glyph28");
    if (pLabel == nullptr || pGlyphs == nullptr)
        return;
    const std::string &word = Text(ui, "SYS_05BTN_EVT_000");
    float flGlyphWidth = MeasureText(*pGlyphs, "⇓"), flGap = U(10);
    float flTotal = flGlyphWidth + flGap + MeasureText(*pLabel, word);
    float flLeft = x + (w - flTotal) / 2;
    float flBaseline = std::round(y + h / 2 + (pLabel->m_flAscent - pLabel->m_flDescent) / 2 - 1);
    DrawButtonGlyph(ui, "glyph28", button, flLeft, flBaseline + 1, flOpacity);
    DrawText(*pLabel, word, flLeft + flGlyphWidth + flGap, flBaseline, Align::LEFT, {0.933f, 0.933f, 0.933f, flOpacity});
}

bool RunIntro(SDL_Window *pWindow, Ui &ui, SDL_Gamepad *&pPad)
{
    std::string path = DataPath("movies\\opening.mpg");
    movie::Movie opening;
    bool bOpenFailed = false;
    Phase phase = Phase::NOTICE;
    Uint64 phaseStart = SDL_GetTicksNS();
    bool bSkipPressed = false;
#ifdef INTRO_TEST
    // No controller in xemu: press Skip by itself during the movie, to see it work.
    constexpr float TEST_SKIP_AT = 12.0f;
#endif
    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                movie::CloseMovie(opening);
                return false;
            }
            if (event.type == SDL_EVENT_GAMEPAD_ADDED && pPad == nullptr)
                pPad = SDL_OpenGamepad(event.gdevice.which);
            if (event.type == SDL_EVENT_GAMEPAD_REMOVED && pPad != nullptr && SDL_GetGamepadID(pPad) == event.gdevice.which) {
                SDL_CloseGamepad(pPad);
                pPad = nullptr;
            }
            if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN &&
                (event.gbutton.button == SDL_GAMEPAD_BUTTON_SOUTH || event.gbutton.button == SDL_GAMEPAD_BUTTON_START))
                bSkipPressed = true;
        }
        float flSeconds = static_cast<float>(SDL_GetTicksNS() - phaseStart) / 1e9f;

        // The movie opens a step a frame while the request shows, so it starts the moment the request is gone.
        if (opening.m_Step != movie::OpenStep::READY && !bOpenFailed) {
            auto result = movie::OpenMovieStep(path.c_str(), opening);
            if (result != xodk::media::video::OpenResult::SUCCESS) {
                std::printf("intro: %s did not open: %s\n", path.c_str(), xodk::media::video::DescribeOpenResult(result));
                bOpenFailed = true;
            }
        }

        if (phase == Phase::NOTICE) {
            if (bSkipPressed && flSeconds < FADE_OUT_START) {
                audio::PlaySound("ClickButton");
                bSkipPressed = false;
                phaseStart = SDL_GetTicksNS() - static_cast<Uint64>(FADE_OUT_START * 1e9f);  // fade the request out now
                flSeconds = FADE_OUT_START;
            }
            if (flSeconds >= NOTICE_END && (opening.m_Step == movie::OpenStep::READY || bOpenFailed)) {
                FreeBootFemme(ui);
                phase = bOpenFailed ? Phase::FADE : Phase::MOVIE;
                phaseStart = SDL_GetTicksNS();
                if (!bOpenFailed)
                    movie::StartMovie(opening);
                continue;
            }
        } else if (phase == Phase::MOVIE) {
#ifdef INTRO_TEST
            if (flSeconds >= TEST_SKIP_AT && flSeconds < TEST_SKIP_AT + 0.1f)
                bSkipPressed = true;
#endif
            bool bEnded = movie::AdvanceMovie(opening);
            if (bSkipPressed || bEnded) {
                if (bSkipPressed)
                    audio::PlaySound("ClickButton");
                bSkipPressed = false;
                phase = Phase::FADE;
                phaseStart = SDL_GetTicksNS();
                continue;
            }
        } else {
            bSkipPressed = false;
            if (flSeconds >= FINAL_FADE) {
                movie::CloseMovie(opening);
                FreeBootFemme(ui);
                return true;
            }
        }

        glViewport(0, 0, screen::WIDE, screen::TALL);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        Begin2D();
        if (phase == Phase::NOTICE) {
            DrawNotice(ui, NoticeOpacity(flSeconds), flSeconds);
            DrawSkipButton(ui, 1);
        } else if (phase == Phase::MOVIE) {
            DrawMovie(opening);
            DrawSkipButton(ui, 1);
        } else {
            DrawMovie(opening);
            DrawRectangle(0, 0, 640, 480, {0, 0, 0, Smooth(flSeconds / FINAL_FADE)});
        }
        End2D();
        if (g_fnMemoryOverlay != nullptr)
            g_fnMemoryOverlay();
        SDL_GL_SwapWindow(pWindow);
    }
}
