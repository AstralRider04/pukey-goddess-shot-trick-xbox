// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The player's settings (the PC's WB_Settings) and their screen. They are kept in E:\UDATA\<title ID>\settings.ini, beside the save's folder
// and never in it: a new game or a lost save leaves them as they are.
// Not here, because the console has none of it: the picture's quality, window, size and frame rate, the keyboard's layout, the language.
#pragma once

#include "graphics/ui.hpp"

namespace settings {

struct Values {
    int m_iTextSpeed = 1;    // Slow, Normal, Fast, MAX
    int m_iSensitivity = 3;  // 1 to 10, shown as 10 to 100
    int m_iInvert = 0;
    int m_iEffects = 1;   // "Special Effects": the strong drink's negative pulse
    int m_iFov = 90;      // while walking, 70 to 110 (the PC's own first value is 80)
    int m_iWalk = 100;    // per cent, 50 to 130
    int m_iGamma = 100;   // per cent, 70 to 200: above 100 the dark parts are brighter (ours: the PC's game has no such setting)
    int m_iMaster = 100, m_iMusic = 100, m_iSound = 100, m_iVoice = 100;
    bool operator==(const Values &) const = default;
};

const Values &Now();
void Load();  // once, at the start; what is missing or out of range is as above

// What the settings come to.
float CharactersPerSecond();
float TurnScale();   // of the camera's speed; 1 at the first value
float PitchSign();   // -1: inverted
float WalkFov();     // degrees across on 4:3 and on a wide screen alike, as main.cpp's
float WalkScale();
void SetGamma();     // the display's ramp as the setting says: after the video mode is set, which makes it straight again
float MusicGain();
bool IsVoice(const char *pszName);      // a voice line, not a sound effect, by its name
float SoundGain(const char *pszName);  // a voice line or a sound effect, by its name

// The screen, over whatever is drawn: Open, then each frame Update until it is false, and Draw.
struct Input {
    bool m_bA = false, m_bB = false, m_bUp = false, m_bDown = false, m_bLeft = false, m_bRight = false, m_bPreviousTab = false, m_bNextTab = false;
};
void Open(bool bFemmeSpeaks);  // her line at the top, with her voice, from the title
bool Update(const Input &input, float flSeconds);
void Draw(const Ui &ui);

} // namespace settings
