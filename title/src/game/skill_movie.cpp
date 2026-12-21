// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "game/skill_movie.hpp"

#include <GL/gl.h>
#include <GL/glext.h>
#include <algorithm>
#include <cstdio>
#include <string>

#include "graphics/ui.hpp"

namespace skill {

namespace video = pukey::video;

void Prepare(Clip &clip, const char *pszName, bool bWhole)
{
    if (clip.m_bFailed || Ready(clip))
        return;
    std::string path = bWhole ? DataPath(std::string("movies\\") + pszName + "_w.mpg") : MoviePath(pszName);
    if (video::OpenMovieStep(path.c_str(), clip.m_Movie) != xodk::media::video::OpenResult::SUCCESS) {
        std::printf("skill movie: %s did not open\n", path.c_str());
        clip.m_bFailed = true;
    }
}

bool Ready(const Clip &clip) { return clip.m_Movie.m_Step == video::OpenStep::READY; }
void Start(Clip &clip) { video::StartMovie(clip.m_Movie); }
bool Advance(Clip &clip) { return video::AdvanceMovie(clip.m_Movie); }

void Draw(const Clip &clip, float t, float flSeconds)
{
    if (clip.m_Movie.m_uTexture == 0 || !clip.m_Movie.m_bRunning)
        return;
    DrawRectangle(0, 0, 640, 480, {0, 0, 0, 0.3f * std::clamp((t / flSeconds - 0.1f) / 0.233f, 0.0f, 1.0f)});
    // The film covers where it is bright: its black shows the scene, all else is raised to LIFT (tools/make_movies.py, keyed). The cover is
    // 0 up to a brightness of 0.04 (the film's noise) and 1 from 0.18. The colour is (texel - LIFT x cover) / (1 - LIFT).
    // General combiner 0: spare0 = 4 x the texel's brightness. 1: spare0's alpha = the cover. 2: spare1 = the colour.
    constexpr float LIFT = 0.2f, NOISE = 0.04f, COVERS = 0.18f, SLOPE = 1 / (4 * (COVERS - NOISE));
    static const GLfloat BRIGHTNESS[4] = {0.299f, 0.587f, 0.114f, 0}, SLOPES[4] = {0, 0, 0, SLOPE / 2}, START[4] = {0, 0, 0, 4 * NOISE * SLOPE / 2};
    static const GLfloat STRETCH[4] = {0.5f / (1 - LIFT), 0.5f / (1 - LIFT), 0.5f / (1 - LIFT), 0}, LIFTED[4] = {0.5f * LIFT / (1 - LIFT), 0.5f * LIFT / (1 - LIFT), 0.5f * LIFT / (1 - LIFT), 0};
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, clip.m_Movie.m_uTexture);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_REGISTER_COMBINERS_NV);
    glEnable(GL_PER_STAGE_CONSTANTS_NV);
    glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, 3);
    glCombinerStageParameterfvNV(GL_COMBINER0_NV, GL_CONSTANT_COLOR0_NV, BRIGHTNESS);
    glCombinerStageParameterfvNV(GL_COMBINER1_NV, GL_CONSTANT_COLOR0_NV, SLOPES);
    glCombinerStageParameterfvNV(GL_COMBINER1_NV, GL_CONSTANT_COLOR1_NV, START);
    glCombinerStageParameterfvNV(GL_COMBINER2_NV, GL_CONSTANT_COLOR0_NV, STRETCH);
    glCombinerStageParameterfvNV(GL_COMBINER2_NV, GL_CONSTANT_COLOR1_NV, LIFTED);
    auto in = [](GLenum stage, GLenum portion, GLenum variable, GLenum from, GLenum mapping, GLenum component) {
        glCombinerInputNV(stage, portion, variable, from, mapping, component);
    };
    auto nothing = [&](GLenum stage, GLenum portion) {
        for (GLenum variable : {GL_VARIABLE_A_NV, GL_VARIABLE_B_NV, GL_VARIABLE_C_NV, GL_VARIABLE_D_NV})
            in(stage, portion, variable, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, portion);
        glCombinerOutputNV(stage, portion, GL_DISCARD_NV, GL_DISCARD_NV, GL_DISCARD_NV, GL_NONE, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
    };
    in(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_A_NV, GL_TEXTURE0_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    in(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_B_NV, GL_CONSTANT_COLOR0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    in(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_C_NV, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    in(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_D_NV, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glCombinerOutputNV(GL_COMBINER0_NV, GL_RGB, GL_SPARE0_NV, GL_DISCARD_NV, GL_DISCARD_NV, GL_SCALE_BY_FOUR_NV, GL_NONE, GL_TRUE, GL_FALSE, GL_FALSE);
    nothing(GL_COMBINER0_NV, GL_ALPHA);
    nothing(GL_COMBINER1_NV, GL_RGB);
    in(GL_COMBINER1_NV, GL_ALPHA, GL_VARIABLE_A_NV, GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_BLUE);
    in(GL_COMBINER1_NV, GL_ALPHA, GL_VARIABLE_B_NV, GL_CONSTANT_COLOR0_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
    in(GL_COMBINER1_NV, GL_ALPHA, GL_VARIABLE_C_NV, GL_CONSTANT_COLOR1_NV, GL_SIGNED_NEGATE_NV, GL_ALPHA);
    in(GL_COMBINER1_NV, GL_ALPHA, GL_VARIABLE_D_NV, GL_ZERO, GL_UNSIGNED_INVERT_NV, GL_ALPHA);
    glCombinerOutputNV(GL_COMBINER1_NV, GL_ALPHA, GL_DISCARD_NV, GL_DISCARD_NV, GL_SPARE0_NV, GL_SCALE_BY_TWO_NV, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
    in(GL_COMBINER2_NV, GL_RGB, GL_VARIABLE_A_NV, GL_TEXTURE0_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    in(GL_COMBINER2_NV, GL_RGB, GL_VARIABLE_B_NV, GL_CONSTANT_COLOR0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    in(GL_COMBINER2_NV, GL_RGB, GL_VARIABLE_C_NV, GL_CONSTANT_COLOR1_NV, GL_SIGNED_NEGATE_NV, GL_RGB);
    in(GL_COMBINER2_NV, GL_RGB, GL_VARIABLE_D_NV, GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
    glCombinerOutputNV(GL_COMBINER2_NV, GL_RGB, GL_DISCARD_NV, GL_DISCARD_NV, GL_SPARE1_NV, GL_SCALE_BY_TWO_NV, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
    nothing(GL_COMBINER2_NV, GL_ALPHA);
    for (GLenum variable : {GL_VARIABLE_A_NV, GL_VARIABLE_B_NV, GL_VARIABLE_C_NV, GL_VARIABLE_E_NV, GL_VARIABLE_F_NV})
        glFinalCombinerInputNV(variable, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glFinalCombinerInputNV(GL_VARIABLE_D_NV, GL_SPARE1_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glFinalCombinerInputNV(GL_VARIABLE_G_NV, GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
    DrawTexture(clip.m_Movie.m_uTexture, 0, 0, 640, 480, 1, 1);
    glDisable(GL_PER_STAGE_CONSTANTS_NV);
    glDisable(GL_REGISTER_COMBINERS_NV);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (t < 0.5f)
        DrawRectangle(0, 0, 640, 480, {0, 0, 0, 1 - t / 0.5f});
}

void Close(Clip &clip)
{
    if (clip.m_Movie.m_pVideo != nullptr)
        glFinish();
    video::CloseMovie(clip.m_Movie);
    clip = Clip{};
}

} // namespace skill
