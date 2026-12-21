// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The left stick as a d-pad, for the menus and choices: one press each time it is pushed over, up, down, left or right.
#pragma once

#include <SDL3/SDL.h>
#include <cmath>

struct StickPresses {
    // Held from the start: a stick already over when a screen opens (walking up to it) presses nothing until let go.
    bool m_bOverX = true, m_bOverY = true;

    // Adds this frame's presses to the d-pad's.
    void Read(SDL_Gamepad *pPad, bool &bLeft, bool &bRight, bool &bUp, bool &bDown)
    {
        if (pPad == nullptr)
            return;
        float x = SDL_GetGamepadAxis(pPad, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f, y = SDL_GetGamepadAxis(pPad, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
        // Over at 0.6, let go under 0.35; pushed at an angle, the way it is pushed most counts.
        bool bNowX = std::fabs(x) > (m_bOverX ? 0.35f : 0.6f), bNowY = std::fabs(y) > (m_bOverY ? 0.35f : 0.6f);
        if (bNowX && !m_bOverX && std::fabs(x) >= std::fabs(y)) {
            bLeft = bLeft || x < 0;
            bRight = bRight || x > 0;
        }
        if (bNowY && !m_bOverY && std::fabs(y) > std::fabs(x)) {
            bUp = bUp || y < 0;
            bDown = bDown || y > 0;
        }
        m_bOverX = bNowX;
        m_bOverY = bNowY;
    }
};
