// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// One of Femme's movies, decoded frame by frame into an OpenGL texture on its sound's clock. A movie is opened ahead of
// when it shows, as the game opens her next movie (GA_MainGameState_Cheer's PreOpenFamMovie): OpenMovie leaves it with
// its first picture already in its texture and its clock paused at the start, so StartMovie puts it on the screen with
// no wait. Her movies' sound tracks are silent (the game's are digital silence); they are kept as the clock.

#pragma once

#include <cstdint>
#include <xodk.hpp>

namespace pukey::video {

// How far OpenMovieStep has got.
enum class OpenStep : uint8_t {
    CLOSED,
    FILE_OPEN,    // the file and its headers read, the texture made
    SOUND_READY,  // its sound set up and paused at the start
    READY,        // its first picture in the texture: StartMovie shows it at once
};

struct Movie {
    OpenStep m_Step = OpenStep::CLOSED;
    xodk::media::video::Video *m_pVideo = nullptr;
    xodk::media::video::Information m_Information{};
    xodk::media::video::SoundResult m_Sound = xodk::media::video::SoundResult::NO_SOUND;
    unsigned int m_uTexture = 0;  // the OpenGL texture the pictures are drawn into, at the picture's size
    xodk::media::video::Frame m_Next{};
    bool m_bHaveNext = false;
    bool m_bRunning = false;    // StartMovie was called and the clock goes on
    uint64_t m_u64ClockStart = 0;  // without sound: the performance counter at the start
    double m_dblLastTime = 0.0;   // the time of the last picture decoded
    uint64_t m_u64EndSeenAt = 0;  // the performance counter when the decoder first had no picture left; 0 before
    double m_dblFramePeriod = 1.0 / 24.0;
    // How long OpenMovie took for each part, in milliseconds: the file and its headers, setting up its sound, and its
    // first picture (decoded and drawn into the texture, and the next one decoded).
    double m_dblOpenMilliseconds = 0.0;
    double m_dblSoundMilliseconds = 0.0;
    double m_dblFirstPictureMilliseconds = 0.0;
    // Since it opened.
    uint32_t m_u32Shown = 0;
    uint32_t m_u32Dropped = 0;  // decoded after the next picture was already due, so never shown
    double m_dblLongestDecodeMilliseconds = 0.0;
};

// Opens the movie at pszPath into movie (which must be closed): its texture made, its first picture decoded and drawn
// into it, its clock at 0 and paused. Needs the title's OpenGL context to be current.
[[nodiscard]] xodk::media::video::OpenResult OpenMovie(const char *pszPath, Movie &movie);

// The same, one step a call (OpenStep), for a title opening a movie ahead while another plays: call it once a frame
// until movie.m_Step is READY. Each step is shorter than one of her pictures (in xemu: the file 20 ms, its
// sound 33 ms, its first picture 28 ms; a picture lasts 41.7 ms at 24 a second), where the whole open would hold the
// playing movie's picture two frames too long. On a failure the movie is left closed.
[[nodiscard]] xodk::media::video::OpenResult OpenMovieStep(const char *pszPath, Movie &movie);

// Lets the clock run from where it is.
void StartMovie(Movie &movie);

// Back to the start, paused, the first picture in the texture again.
void RewindMovie(Movie &movie);

// Where the clock is, in seconds from the first picture. Also keeps a paused movie's sound fed: call it each frame for
// every movie opened ahead.
[[nodiscard]] double MovieSeconds(Movie &movie);

// Draws the latest picture due into the texture (the earlier ones due are dropped). True once the last picture's time
// is over: the last picture stays in the texture until the movie is rewound or closed.
[[nodiscard]] bool AdvanceMovie(Movie &movie);

// Frees the movie and its texture. A closed movie does nothing.
void CloseMovie(Movie &movie);

// The picture's width over its height as it is shown (its pixels may not be square).
[[nodiscard]] float PictureAspect(const Movie &movie);

}  // namespace pukey::video
