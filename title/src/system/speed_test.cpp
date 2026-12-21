// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "system/speed_test.hpp"
#ifdef SPEED_TEST

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <iterator>

#include "system/audio.hpp"

namespace speedtest {
namespace {

constexpr float VIEW_SECONDS = 12, MATCH_SECONDS = 75, RESULT_SECONDS = 30;
constexpr float SCENE_SETTLES = 5, VIEW_SETTLES = 1;  // the fade in; the first frames at a new place
constexpr float PASSES_SECONDS = 3;                   // the end of a match's step, for look::Measure
constexpr float TURN = 0.15f, TURN_SPEED = 1.2f;

constexpr View DOOR = {"door, turning", {5.2f, 1.86f, 0.18f}, 1.5708f, 0, true};
constexpr View DOOR_STILL = {"door, still", {5.2f, 1.86f, 0.18f}, 1.5708f, 0, false};
constexpr View SHELVES = {"shelves, turning", {0, 1.86f, 0.89f}, 0, 0, true};
constexpr View COUNTER = {"counter, turning", {0, 1.86f, 0.89f}, 5.5f, -0.1f, true};
constexpr View MIRROR = {"mirror, close", {-0.10f, 1.86f, 0.39f}, 3.117f, 0.60f, false};
constexpr View ARMOUR = {"armour, outlined", {2.4f, 1.86f, -3.0f}, -0.337f, 0.14f, false};

constexpr Step STEPS[] = {
    {1, &DOOR}, {1, &DOOR_STILL}, {1, &SHELVES}, {1, &COUNTER}, {1, &MIRROR}, {1, &ARMOUR}, {1, nullptr},
    {2, &DOOR}, {2, &COUNTER}, {2, nullptr},
    {3, &DOOR}, {3, &COUNTER}, {3, nullptr},
    {4, &DOOR}, {4, &COUNTER}, {4, nullptr},
};
constexpr size_t STEP_COUNT = std::size(STEPS);

struct Pass {
    const char *m_pszName = nullptr;
    float m_flMilliseconds = 0;  // summed over the frames, as everything in Sums
};

struct Sums {
    float m_flFrames = 0, m_flSeconds = 0, m_flCpu = 0, m_flGpu = 0, m_flDraws = 0;
    float m_flLongestFrame = 0, m_flLongestGpu = 0, m_flSlowestRate = 1000;
    int m_iTriangles = 0;
    Pass m_aPasses[xodk::graphics::gl::MAX_FRAME_PASSES];
};

#ifndef SPEED_FROM
#define SPEED_FROM 0
#endif
size_t g_nStep = SPEED_FROM;
bool g_bBegun = false, g_bPassesAsked = false;
float g_flClock = 0, g_flOver = 0;
Sums g_Sums;
std::string g_Results;

float StepSeconds() { return Current().m_pView != nullptr ? VIEW_SECONDS + (ChangesScene() ? SCENE_SETTLES : VIEW_SETTLES) : MATCH_SECONDS; }

std::string NameOf(const Step &at)
{
    return "L" + std::to_string(at.m_iLevel) + " " + (at.m_pView != nullptr ? at.m_pView->m_pszName : "match");
}

void WriteResult()
{
    if (g_nStep == SPEED_FROM)
        for (size_t i = 0; i < g_nStep; i++)
            g_Results += NameOf(STEPS[i]) + ": left out\n";
    const std::string title = NameOf(Current());
    const char *pszName = title.c_str();
    char szLine[420];
    if (g_Sums.m_flFrames <= 0) {
        std::snprintf(szLine, sizeof szLine, "%s: not measured", pszName);
        g_Results += std::string(szLine) + "\n";
        audio::NoteTrouble(std::string("SPEED ") + szLine);
        return;
    }
    const float n = g_Sums.m_flFrames;
    std::snprintf(szLine, sizeof szLine, "%-27s %4.1f fps  gpu %4.1f  cpu %4.1f", pszName, static_cast<double>(n / g_Sums.m_flSeconds), static_cast<double>(g_Sums.m_flGpu / n),
                  static_cast<double>(g_Sums.m_flCpu / n));
    g_Results += std::string(szLine) + "\n";
    std::string passes;
    for (const Pass &pass : g_Sums.m_aPasses)
        if (pass.m_pszName != nullptr) {
            char szText[48];
            std::snprintf(szText, sizeof szText, ", %s %.1f", pass.m_pszName, static_cast<double>(pass.m_flMilliseconds / n));
            passes += szText;
        }
    std::snprintf(szLine, sizeof szLine, "SPEED RESULT %s: %.1f fps (slowest 3 s %.1f, longest frame %.0f), cpu %.1f, gpu %.1f (longest %.0f)%s, %.0f draws, %d triangles", pszName,
                  static_cast<double>(n / g_Sums.m_flSeconds), static_cast<double>(g_Sums.m_flSlowestRate), static_cast<double>(g_Sums.m_flLongestFrame), static_cast<double>(g_Sums.m_flCpu / n),
                  static_cast<double>(g_Sums.m_flGpu / n), static_cast<double>(g_Sums.m_flLongestGpu), passes.c_str(), static_cast<double>(g_Sums.m_flDraws / n), g_Sums.m_iTriangles);
    audio::NoteTrouble(szLine);
}

} // namespace

bool Over() { return g_nStep >= STEP_COUNT; }
const Step &Current() { return STEPS[std::min(g_nStep, STEP_COUNT - 1)]; }

bool Begins()
{
    if (g_bBegun || Over())
        return false;
    return g_bBegun = true;
}

bool ChangesScene()
{
    if (g_nStep == SPEED_FROM || Over())
        return true;
    const Step &before = STEPS[g_nStep - 1], &at = STEPS[g_nStep];
    return before.m_iLevel != at.m_iLevel || before.m_pView == nullptr || at.m_pView == nullptr;
}

void Pass(float flSeconds)
{
    if (Over()) {
        g_flOver += flSeconds;
        return;
    }
    g_flClock += flSeconds;
    if (g_flClock >= StepSeconds())
        EndStep();
}

void EndStep()
{
    if (Over())
        return;
    WriteResult();
    g_nStep++;
    g_bBegun = g_bPassesAsked = false;
    g_flClock = 0;
    g_Sums = Sums{};
}

float Yaw()
{
    const View &view = *Current().m_pView;
    return view.m_flYaw + (view.m_bTurning ? TURN * std::sin(g_flClock * TURN_SPEED) : 0);
}

bool WantsPasses()
{
    if (Over() || Current().m_pView != nullptr || g_bPassesAsked || g_flClock < MATCH_SECONDS - PASSES_SECONDS)
        return false;
    return g_bPassesAsked = true;
}

void Report(const xodk::graphics::gl::FrameReport &report, int iTriangles, const char *pszDoing)
{
    // Only periods that lie whole inside the step, past its fade: the clock does not count the time of a load.
    const float flSettles = ChangesScene() ? SCENE_SETTLES : VIEW_SETTLES;
    if (Over() || g_bPassesAsked || report.frames == 0 || g_flClock - report.seconds < flSettles)
        return;
    const float n = static_cast<float>(report.frames);
    g_Sums.m_flFrames += n;
    g_Sums.m_flSeconds += report.seconds;
    g_Sums.m_flCpu += std::max(0.0f, report.averageCpuMilliseconds - report.pushBufferWaitMilliseconds) * n;
    g_Sums.m_flGpu += report.averageGpuMilliseconds * n;
    g_Sums.m_flDraws += report.drawsPerFrame * n;
    g_Sums.m_flLongestFrame = std::max(g_Sums.m_flLongestFrame, report.longestFrameMilliseconds);
    g_Sums.m_flLongestGpu = std::max(g_Sums.m_flLongestGpu, report.longestGpuMilliseconds);
    g_Sums.m_flSlowestRate = std::min(g_Sums.m_flSlowestRate, report.framesPerSecond);
    g_Sums.m_iTriangles = std::max(g_Sums.m_iTriangles, iTriangles);
    std::string passes;
    for (uint32_t i = 0; i < report.passCount; i++) {
        const float flShared = report.passes[i].averageMilliseconds * static_cast<float>(report.passes[i].frames) / std::max(1.0f, static_cast<float>(report.gpuFrames));
        g_Sums.m_aPasses[i].m_pszName = report.passes[i].name;
        g_Sums.m_aPasses[i].m_flMilliseconds += flShared * n;
        char szText[48];
        std::snprintf(szText, sizeof szText, ", %s %.1f", report.passes[i].name, static_cast<double>(flShared));
        passes += szText;
    }
    if (Current().m_pView == nullptr) {  // a match is many things: each period by itself too
        char szLine[400];
        std::snprintf(szLine, sizeof szLine, "SPEED L%d %s: %.1f fps, longest frame %.0f, cpu %.1f, gpu %.1f%s, %.0f draws", Current().m_iLevel, pszDoing,
                      static_cast<double>(report.framesPerSecond), static_cast<double>(report.longestFrameMilliseconds), static_cast<double>(report.averageCpuMilliseconds),
                      static_cast<double>(report.averageGpuMilliseconds), passes.c_str(), static_cast<double>(report.drawsPerFrame));
        audio::NoteTrouble(szLine);
    }
}

const std::string &Results() { return g_Results; }
bool Leaves() { return g_flOver > RESULT_SECONDS; }

} // namespace speedtest

#endif
