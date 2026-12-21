// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// Widget times that more than one screen uses (battle.cpp, event.cpp, search.cpp).
#pragma once

namespace ui_timing {

constexpr float LINE_FADE = 0.2f;  // WB_MainGame_DialogueText's FadeIn (12000 ticks at 60000 a second)

// The hand choice (WB_Choise): the hands slide in, can be chosen once in, the focused one rises, both fade out.
constexpr float HANDS_IN = 0.5f, HANDS_READY = 0.5f, HAND_RISE = 0.25f, HANDS_OUT = 0.3f;
// WB_PlayerAnimation (24 pictures a second): the No hand's 32 frames; the Yes hand's 15, then OnPressedRight 0.15 s later.
constexpr float HAND_NO_DONE = 33 / 24.0f, HAND_YES_DONE = 16 / 24.0f + 0.15f;

}  // namespace ui_timing
