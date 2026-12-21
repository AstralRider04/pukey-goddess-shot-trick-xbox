// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "game/lose.hpp"
#include "maths.hpp"
#include "graphics/screen.hpp"

#include <GL/gl.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

#include "system/audio.hpp"
#include "system/movie.hpp"
#include "graphics/ui.hpp"

namespace lose {

const float DOOR_LOW[3] = {-14.07f, -5.90f, -5.54f}, DOOR_HIGH[3] = {-13.13f, -3.61f, -4.56f};
const float DOOR_STAND[3] = {-13.89f, -4.0f, -5.52f};

namespace {

constexpr float PI = static_cast<float>(M_PI);

// A curve of the sequence: keys in seconds, cubic with automatic tangents (UE's RCIM_Cubic, RCTM_Auto): a key between its
// neighbours' values gets their slope, a key that is a turning point or has a flat neighbour stays level, the ends are level.
struct Key {
    float m_flT, m_flV;
};
template <size_t N> float Curve(const Key (&keys)[N], float t)
{
    if (t <= keys[0].m_flT)
        return keys[0].m_flV;
    if (t >= keys[N - 1].m_flT)
        return keys[N - 1].m_flV;
    size_t i = 0;
    while (t > keys[i + 1].m_flT)
        i++;
    auto slope = [&](size_t k) {
        if (k == 0 || k == N - 1)
            return 0.0f;
        float flBefore = keys[k].m_flV - keys[k - 1].m_flV, flAfter = keys[k + 1].m_flV - keys[k].m_flV;
        if (flBefore * flAfter <= 0)
            return 0.0f;
        return (keys[k + 1].m_flV - keys[k - 1].m_flV) / (keys[k + 1].m_flT - keys[k - 1].m_flT);
    };
    float flSpan = keys[i + 1].m_flT - keys[i].m_flT, u = (t - keys[i].m_flT) / flSpan;
    float flU2 = u * u, flU3 = flU2 * u;
    return (2 * flU3 - 3 * flU2 + 1) * keys[i].m_flV + (flU3 - 2 * flU2 + u) * flSpan * slope(i) + (-2 * flU3 + 3 * flU2) * keys[i + 1].m_flV +
           (flU3 - flU2) * flSpan * slope(i + 1);
}

// MovieScene3DTransformSection_0: keys at 48000, 56800, 108000 and 144000 ticks; UE centimetres and degrees.
constexpr float AT[4] = {48000 / 24000.0f, 56800 / 24000.0f, 108000 / 24000.0f, 144000 / 24000.0f};
constexpr Key LOCATION_X[4] = {{AT[0], -1414.269f}, {AT[1], -1354.9214f}, {AT[2], -1354.9214f}, {AT[3], -1354.9214f}};
constexpr Key LOCATION_Y[4] = {{AT[0], -631.3456f}, {AT[1], -664.2426f}, {AT[2], -664.2426f}, {AT[3], -664.2426f}};
constexpr Key LOCATION_Z[4] = {{AT[0], -405.2531f}, {AT[1], -492.7289f}, {AT[2], -492.7289f}, {AT[3], -470.5069f}};
constexpr Key PITCH[4] = {{AT[0], -46.375f}, {AT[1], -66.375f}, {AT[2], -66.375f}, {AT[3], 20.0f}};
constexpr Key YAW[4] = {{AT[0], -29.0f}, {AT[1], -29.0f}, {AT[2], -29.0f}, {AT[3], -31.6f}};
// MovieSceneFadeSection_0 (1 is black): 0, 12000, 49600, 56000, 120800, 144800, 216000, 240000 ticks.
constexpr Key FADE[8] = {{0, 1}, {12000 / 24000.0f, 0}, {49600 / 24000.0f, 0}, {56000 / 24000.0f, 1},
                         {120800 / 24000.0f, 1}, {144800 / 24000.0f, 0}, {216000 / 24000.0f, 0}, {240000 / 24000.0f, 1}};
// CurrentFocalLength's track: 8 mm on the default 23.76 mm film, 112 degrees across a 16:9 picture. (The component's FieldOfView,
// 37.5, is that of its default 35 mm lens: with it the candles were above the picture.)
constexpr float SOURCE_FOV = 112.0873f;
constexpr float VOMIT_AT = 49600 / 24000.0f;

} // namespace

PukeView PukeAt(float flSeconds)
{
    PukeView view{};
    // UE (x, y, z) cm to glTF metres (x, z, y) / 100; the title's yaw for a UE yaw is -(yaw + 90) degrees.
    view.m_aEye[0] = Curve(LOCATION_X, flSeconds) / 100;
    view.m_aEye[1] = Curve(LOCATION_Z, flSeconds) / 100;
    view.m_aEye[2] = Curve(LOCATION_Y, flSeconds) / 100;
    view.m_flYaw = -(Curve(YAW, flSeconds) + 90) * PI / 180;
    view.m_flPitch = Curve(PITCH, flSeconds) * PI / 180;
    // BP_CameraShake_CameraHand at 0.2 for the first 7 seconds (seven 1 s sections): its curves are not read, a small hand sway.
    if (flSeconds < 7.0f) {
        view.m_flYaw += 0.0035f * std::sin(flSeconds * 5.3f);
        view.m_flPitch += 0.0030f * std::sin(flSeconds * 7.1f + 1.0f);
    }
    view.m_flFov = ScreenFov(SOURCE_FOV);
    view.m_flBlack = std::clamp(Curve(FADE, flSeconds), 0.0f, 1.0f);
    return view;
}

bool PukeSounds(float flFrom, float flTo)
{
    if (flFrom < VOMIT_AT && flTo >= VOMIT_AT)
        audio::PlaySound("PlayerVomit_Toilet");
    if (flFrom < PUKE_EXTINGUISH_AT && flTo >= PUKE_EXTINGUISH_AT) {
        audio::PlaySound("ExtinguishLife");
        return true;
    }
    return false;
}

// A film over the whole screen with its sound 0.2 s in, and a song from flSongAt on (nullptr: none). flBlackSeconds: how long it is black without the film.
static bool RunFilm(SDL_Window *pWindow, SDL_Gamepad *&pPad, const char *pszName, const char *pszSoundName, const char *pszSongName, float flSongAt, float flBlackSeconds)
{
    std::string path = MoviePath(pszName);
    pukey::video::Movie movie;
    bool bOpened = pukey::video::OpenMovie(path.c_str(), movie) == xodk::media::video::OpenResult::SUCCESS;
    if (!bOpened)
        std::printf("lose: %s did not open\n", path.c_str());
    else
        pukey::video::StartMovie(movie);
    Uint64 start = SDL_GetTicksNS();
    bool bSound = false, bSong = pszSongName == nullptr, bEnded = !bOpened;
    // Without the movie the script's timing still runs (a black wait), so the sound and the song come as they do.
    constexpr float SOUND_AT = 0.2f;
    for (;;) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                pukey::video::CloseMovie(movie);
                return false;
            }
            if (event.type == SDL_EVENT_GAMEPAD_ADDED && pPad == nullptr)
                pPad = SDL_OpenGamepad(event.gdevice.which);
            if (event.type == SDL_EVENT_GAMEPAD_REMOVED && pPad != nullptr && SDL_GetGamepadID(pPad) == event.gdevice.which) {
                SDL_CloseGamepad(pPad);
                pPad = nullptr;
            }
        }
        float flSeconds = static_cast<float>(SDL_GetTicksNS() - start) / 1e9f;
        if (!bSound && flSeconds >= SOUND_AT) {
            bSound = true;
            audio::PlaySound(pszSoundName);
        }
        if (!bSong && flSeconds >= flSongAt) {
            bSong = true;
            audio::PlayMusic(pszSongName, 1.0f, 1.0f);  // @PlayBGM FadeInTime=1, then @SetBGMVolume 1 over 1 s
            audio::SetMusicVolume(1.0f, 1.0f);
        }
        if (bOpened && pukey::video::AdvanceMovie(movie))
            bEnded = true;
        if (!bOpened && flSeconds >= flBlackSeconds)
            bEnded = true;
        glViewport(0, 0, screen::WIDE, screen::TALL);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        Begin2D();
        if (bOpened && movie.m_uTexture != 0) {
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
            DrawTexture(movie.m_uTexture, 0, 0, 640, 480, 1, 1);
            glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        }
        End2D();
        SDL_GL_SwapWindow(pWindow);
        if (bEnded && bSound && bSong)
            break;
    }
    pukey::video::CloseMovie(movie);
    return true;
}

bool RunStairs(SDL_Window *pWindow, SDL_Gamepad *&pPad, const char *pszSearchSong)
{
    return RunFilm(pWindow, pPad, "stairs", "TOILET_STAIRS", pszSearchSong, 3.1f, 4.7f);
}

bool RunFall(SDL_Window *pWindow, SDL_Gamepad *&pPad)
{
    return RunFilm(pWindow, pPad, "fall", "T_PRERENDER_TOILET_STAIRS_DEATH", nullptr, 0, 9.0f);
}

} // namespace lose
