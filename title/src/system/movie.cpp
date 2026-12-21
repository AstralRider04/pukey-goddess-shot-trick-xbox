// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "system/movie.hpp"

#include <GL/gl.h>
#include <GL/glext.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdio>

namespace pukey::video {

namespace {

namespace xvideo = xodk::media::video;

double MillisecondsSince(uint64_t u64Start)
{
    return static_cast<double>(SDL_GetPerformanceCounter() - u64Start) * 1000.0 / static_cast<double>(SDL_GetPerformanceFrequency());
}

// A texture the picture is drawn into texel for texel: BGRA at the picture's size, linear (not a power of two).
GLuint CreatePictureTexture(uint32_t u32Width, uint32_t u32Height)
{
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(u32Width), static_cast<GLsizei>(u32Height), 0, GL_BGRA,
                 GL_UNSIGNED_BYTE, nullptr);
    return texture;
}

void DecodeNext(Movie &movie)
{
    uint64_t u64Start = SDL_GetPerformanceCounter();
    movie.m_bHaveNext = xvideo::NextFrame(*movie.m_pVideo, &movie.m_Next);
    movie.m_dblLongestDecodeMilliseconds = std::max(movie.m_dblLongestDecodeMilliseconds, MillisecondsSince(u64Start));
    if (movie.m_bHaveNext)
        movie.m_dblLastTime = movie.m_Next.time;
}

void DrawNext(Movie &movie)
{
    if (!xvideo::DrawFrameToTexture(*movie.m_pVideo, movie.m_Next, movie.m_uTexture))
        std::printf("movie: no GPU memory for the picture\n");
    movie.m_u32Shown++;
}

// The first picture into the texture, and the one after it decoded: the movie stands at its start.
void ShowFirstPicture(Movie &movie)
{
    DecodeNext(movie);
    if (!movie.m_bHaveNext)
        return;
    DrawNext(movie);
    DecodeNext(movie);
}

}  // namespace

xvideo::OpenResult OpenMovieStep(const char *pszPath, Movie &movie)
{
    uint64_t u64Start = SDL_GetPerformanceCounter();
    switch (movie.m_Step) {
    case OpenStep::CLOSED: {
        movie = Movie{};
        xvideo::OpenResult opened = xvideo::Open(pszPath, &movie.m_pVideo);
        if (opened != xvideo::OpenResult::SUCCESS) {
            movie = Movie{};
            return opened;
        }
        movie.m_Information = xvideo::GetInformation(*movie.m_pVideo);
        if (movie.m_Information.framesPerSecond > 0.0)
            movie.m_dblFramePeriod = 1.0 / movie.m_Information.framesPerSecond;
        movie.m_uTexture = CreatePictureTexture(movie.m_Information.width, movie.m_Information.height);
        movie.m_dblOpenMilliseconds = MillisecondsSince(u64Start);
        movie.m_Step = OpenStep::FILE_OPEN;
        break;
    }
    case OpenStep::FILE_OPEN:
        movie.m_Sound = xvideo::StartSound(*movie.m_pVideo, 1.0f);
        if (movie.m_Sound == xvideo::SoundResult::STARTED)
            xvideo::PauseSound(*movie.m_pVideo, true);
        movie.m_dblSoundMilliseconds = MillisecondsSince(u64Start);
        movie.m_Step = OpenStep::SOUND_READY;
        break;
    case OpenStep::SOUND_READY:
        ShowFirstPicture(movie);
        movie.m_dblFirstPictureMilliseconds = MillisecondsSince(u64Start);
        movie.m_Step = OpenStep::READY;
        break;
    case OpenStep::READY:
        break;
    }
    return xvideo::OpenResult::SUCCESS;
}

xvideo::OpenResult OpenMovie(const char *pszPath, Movie &movie)
{
    movie = Movie{};
    while (movie.m_Step != OpenStep::READY) {
        xvideo::OpenResult opened = OpenMovieStep(pszPath, movie);
        if (opened != xvideo::OpenResult::SUCCESS)
            return opened;
    }
    return xvideo::OpenResult::SUCCESS;
}

void StartMovie(Movie &movie)
{
    if (movie.m_Step != OpenStep::READY || movie.m_bRunning)
        return;
    movie.m_bRunning = true;
    if (movie.m_Sound == xvideo::SoundResult::STARTED)
        xvideo::PauseSound(*movie.m_pVideo, false);
    else
        movie.m_u64ClockStart = SDL_GetPerformanceCounter();
}

void RewindMovie(Movie &movie)
{
    if (movie.m_pVideo == nullptr)
        return;
    if (movie.m_Sound == xvideo::SoundResult::STARTED)
        xvideo::PauseSound(*movie.m_pVideo, true);
    xvideo::Rewind(*movie.m_pVideo);
    movie.m_bRunning = false;
    movie.m_u64EndSeenAt = 0;
    ShowFirstPicture(movie);
}

double MovieSeconds(Movie &movie)
{
    if (movie.m_pVideo == nullptr)
        return 0.0;
    if (movie.m_Sound == xvideo::SoundResult::STARTED)
        return xvideo::GetSoundSeconds(*movie.m_pVideo);
    return movie.m_bRunning ? MillisecondsSince(movie.m_u64ClockStart) / 1000.0 : 0.0;
}

bool AdvanceMovie(Movie &movie)
{
    if (movie.m_pVideo == nullptr)
        return true;
    if (movie.m_Step != OpenStep::READY)
        return false;
    double dblSeconds = MovieSeconds(movie);
    if (!movie.m_bRunning)
        return false;
    // Every picture due is decoded, but one already a frame late (its successor is due too) is not drawn. A picture's
    // planes last only until the next NextFrame, so each is drawn, or not, before the next is decoded.
    while (movie.m_bHaveNext && movie.m_Next.time <= dblSeconds) {
        if (movie.m_Next.time + movie.m_dblFramePeriod <= dblSeconds)
            movie.m_u32Dropped++;
        else
            DrawNext(movie);
        DecodeNext(movie);
    }
    if (movie.m_bHaveNext)
        return false;
    // The last picture's time is over by the clock; or, should the sound end early and its clock stop, two frames
    // after the decoder ran out.
    if (movie.m_u64EndSeenAt == 0)
        movie.m_u64EndSeenAt = SDL_GetPerformanceCounter();
    return dblSeconds >= movie.m_dblLastTime + movie.m_dblFramePeriod || MillisecondsSince(movie.m_u64EndSeenAt) >= 2000.0 * movie.m_dblFramePeriod;
}

void CloseMovie(Movie &movie)
{
    if (movie.m_pVideo == nullptr)
        return;
    xvideo::Close(movie.m_pVideo);
    GLuint texture = movie.m_uTexture;
    glDeleteTextures(1, &texture);
    movie = Movie{};
}

float PictureAspect(const Movie &movie)
{
    if (movie.m_pVideo == nullptr || movie.m_Information.height == 0)
        return 16.0f / 9.0f;
    return static_cast<float>(movie.m_Information.width) * static_cast<float>(movie.m_Information.pixelAspectRatio)
           / static_cast<float>(movie.m_Information.height);
}

}  // namespace pukey::video
