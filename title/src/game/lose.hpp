// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// Losing a match with a life left (the PC's LP, the candles): LS_PukePlayer, the area the player walks in after it, and
// CS_Search_DoorToBar's movie. main.cpp runs the flow; the camera, fade and sounds of the sequence are here.
// Sources: assets/ui_json/lose/LS_PukePlayer.json (24000 ticks a second), Search_CS_Search_StartFromLose.chobi,
// Search_CS_Search_DoorToBar.chobi, Battle_CS_Battle_Lose.chobi.
#pragma once

#include <SDL3/SDL.h>

namespace lose {

// Its place in main's AREAS (restroom.pkl).
constexpr int RESTROOM_AREA = 3;

// LS_PukePlayer: PlaybackRange 0 to 240000 ticks (10 s).
constexpr float PUKE_SECONDS = 10.0f;
// The event key at 152400 ticks: ExtinguishLife and every candle whose LPLine is above GetLP() goes out.
constexpr float PUKE_EXTINGUISH_AT = 152400.0f / 24000.0f;

struct PukeView {
    float m_aEye[3];           // glTF metres
    float m_flYaw, m_flPitch;  // the title's: yaw about +Y, 0 looking down -Z
    float m_flFov;             // horizontal, radians, on the 4:3 screen (the sequence's 37.5 degrees keep their height on 16:9)
    float m_flBlack;           // the fade track: 1 is black
};
PukeView PukeAt(float flSeconds);
// The sequence's sounds between two times (PlayerVomit_Toilet's section starts at 49600 ticks, the event at 152400):
// true if the candle's event fell in it.
bool PukeSounds(float flFrom, float flTo);

// The walk after it. The player's camera there is 40 cm lower than the bar's rig (CR_FirstPerson_Search_Toilet's
// Offset_Lose, which CS_Search_DoorToBar cancels with Z + 40).
constexpr float RESTROOM_EYE_DROP = 0.40f;
// DoorToBar's interact box (BP_InteractObjectReward13 at UE (-1360.3, -504.8, -435), yaw -150, scale 1 x 1.2 x 2.3 on the
// 32 cm default box: its bounding box in glTF metres).
extern const float DOOR_LOW[3], DOOR_HIGH[3];
extern const float DOOR_STAND[3];  // test builds: an eye position a step from it

// CS_Search_DoorToBar's T_PRERENDER_TOILET_STAIRS (a 4:3 crop of the 16:9 film, data\movies\stairs.mpg) with its
// TOILET_STAIRS sound 0.2 s in and the search song from 3.1 s. False if the title should quit.
bool RunStairs(SDL_Window *pWindow, SDL_Gamepad *&pPad, const char *pszSearchSong);
// CS_EVENT_END05_00's movie in its place (data\movies\fall.mpg), with its own sound 0.2 s in.
bool RunFall(SDL_Window *pWindow, SDL_Gamepad *&pPad);

} // namespace lose
