// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// What the game shows when it starts (the Boot map's WB_Boot): the request from Hell's Bar to drink responsibly, with
// Femme bouncing in the corner, then the opening movie (T_PRERENDER_OP_EN), each skippable, then a fade to black.
#pragma once

#include <SDL3/SDL.h>

#include "graphics/ui.hpp"

// Runs the intro to its end on the window (the UI loaded, the audio started). pPad is the controller in use, opened
// here when one is plugged in during the intro. False when the title was asked to quit.
bool RunIntro(SDL_Window *pWindow, Ui &ui, SDL_Gamepad *&pPad);

// The Skip button (WB_Common_SkipButton) in the bottom right corner, at opacity.
// flRight and flBottom: the box's insets from the screen's edges (UMG units; the boot screen's by default, the comic's
// 190 and 170); button: the glyph before "Skip".
void DrawSkipButton(const Ui &ui, float flOpacity, float flRight = 54, float flBottom = 24,
                    SDL_GamepadButton button = SDL_GAMEPAD_BUTTON_SOUTH);
// A controller button's glyph (PromptFont), in the button's colour on the XBox pad, its left edge at x on the baseline.
// Returns its width.
float DrawButtonGlyph(const Ui &ui, const char *pszFontName, SDL_GamepadButton button, float x, float flBaseline, float flOpacity);
// WB_GameMenu_OpenButton at the top left, while START opens the menu (ESC on the PC's keyboard). Inside Begin2D / End2D.
void DrawMenuButton(const Ui &ui);
