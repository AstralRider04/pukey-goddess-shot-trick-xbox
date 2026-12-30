// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The bar in 3D: walk around the scene cooked from the game (data/bar.pkl) with the controller, as the game's bar looks
// lit, at 640 x 480.
//
// Left stick walks, right stick looks, click the left stick to run. Y flies through walls (the triggers then go down
// and up), BACK goes back to the start, START shows the frame rate, X changes the antialiasing (off, 4x, 2x), the d-pad
// left and right go to the other areas (each its own file: the bar, and the places only seen in other scenes).
// make BAR_TOUR=yes: no controller needed; the camera visits fixed views by itself, each named on screen, then walks a
// path to try the collision (for xemu, which has no controller bound in these tests).
#include <GL/gl.h>
#include <GL/glext.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <xodk.hpp>

#include "maths.hpp"
#include "system/audio.hpp"
#include "graphics/screen.hpp"
#include "game/battle.hpp"
#include "system/crashguard.hpp"
#include "menus/debug_menu.hpp"
#include "graphics/drunk.hpp"
#include "graphics/flames.hpp"
#include "menus/growth.hpp"
#include "menus/help.hpp"
#include "menus/intro.hpp"
#include "graphics/look.hpp"
#include "game/lose.hpp"
#include "game/match.hpp"
#include "system/memwatch.hpp"
#include "game/mouth.hpp"
#include "menus/menu.hpp"
#include "graphics/post.hpp"
#include "system/save.hpp"
#include "graphics/scene.hpp"
#include "game/search.hpp"
#include "menus/settings.hpp"
#include "menus/soul_result.hpp"
#include "game/souls.hpp"
#include "system/speed_test.hpp"
#include "system/stick.hpp"
#include "game/story.hpp"
#include "menus/title.hpp"
#include "game/tutorial.hpp"
#include "graphics/ui.hpp"
#include "game/walker.hpp"

namespace gl = xodk::graphics::gl;
namespace gpu = xodk::graphics::gpu;

namespace {

constexpr int WIDTH = screen::WIDE, HEIGHT = screen::TALL;
// The game's cameras are 90 degrees across a 16:9 screen. Seated (the talk, the toast, the match: CR_FirstPerson_MainGame
// keeps a 16:9 filmback) a 4:3 screen keeps that height (58.7 degrees up and down) and trims the sides, so the picture
// lines up with the 16:9 UI as on the PC: 73.7 degrees across (assets/reference/match_ui.jpg fits it).
constexpr float SEATED_FOV = 90;  // degrees across 16:9 (ScreenFov)
// Walking: the Exploration FOV setting (SearchFieldOfView, 90 in GameUserSettings.ini), horizontal as Unreal keeps it on
// any screen shape, so 90 degrees across the 4:3 screen too.
float WalkingFov() { return settings::WalkFov() * static_cast<float>(M_PI) / 180.0f; }
// The match: CR_FirstPerson_MainGame's FOV 70 across 16:9 (the PC's camera log), the same height kept on 4:3.
constexpr float BATTLE_FOV = 70;
constexpr float BATTLE_FARTHEST = -3.5f;  // (the motes rise at z -2.5; the two candles farther back are out of every view of a match)
constexpr float FOV_BLEND = 0.25f;  // seconds to ease between the two when sitting down or standing up
constexpr float NEAR_PLANE = 0.05f;
constexpr float FAR_PLANE = 60.0f;
constexpr float WALK_SPEED = 1.6f;   // m/s
constexpr float RUN_SPEED = 3.2f;
constexpr float TURN_SPEED = 2.6f;   // rad/s at full stick
constexpr float PITCH_SPEED = 1.8f;
constexpr float DEAD_ZONE = 0.24f;
constexpr int SAMPLE_CHOICES[3] = {4, 2, 0};
constexpr int NO_SAMPLES = 2;  // what the game starts with: four samples doubled the bar's time at level 1, and levels 2 to 4 draw into a picture without any

struct Area {
    const char *m_pszFile;
    const char *m_pszName;
};
constexpr Area AREAS[] = {
    {"bar", "The bar"},
    {"femme", "Femme's room"},
    {"stairs", "The stairs"},
    {"restroom", "The restroom"},
    {"corridor", "The corridor"},
};
constexpr int AREA_COUNT = sizeof(AREAS) / sizeof(AREAS[0]);
constexpr int ROOM_AREA = 1;  // the back room

#ifdef SPEED_TEST
constexpr float STATISTICS_SECONDS = 3.0f;
#elif defined(_DEBUG)
constexpr float STATISTICS_SECONDS = 0.25f;  // the debug menu's readout follows what is on screen
#else
constexpr float STATISTICS_SECONDS = 5.0f;
#endif

struct Graphics {
    SDL_Window *m_pWindow = nullptr;
    SDL_GLContext m_Context = nullptr;
    int m_iSamples = 0;
    gl::TextFont *m_pFont = nullptr;
    gl::FrameStatistics *m_pStatistics = nullptr;
};

void DestroyGraphics(Graphics &graphics)
{
    if (graphics.m_Context != nullptr) {
        // What keeps its textures from one game to the next: their numbers would mean nothing, or other pictures, in the next context.
        glFinish();
        look::Release();
        post::Free();
        FreeKeptScene();
        soulresult::FreeAura();
        FreeNoise();
        FreeRoom();
    }
    if (graphics.m_pStatistics != nullptr)
        gl::DestroyFrameStatistics(graphics.m_pStatistics);
    if (graphics.m_pFont != nullptr)
        gl::DestroyTextFont(graphics.m_pFont);
    if (graphics.m_Context != nullptr)
        SDL_GL_DestroyContext(graphics.m_Context);
    if (graphics.m_pWindow != nullptr)
        SDL_DestroyWindow(graphics.m_pWindow);
    graphics = Graphics{};
}

// A 640 x 480 window, 32-bit colour, 24-bit depth, with the samples asked for (0: none). False if there is not the
// memory.
bool CreateGraphics(Graphics &graphics, int iSamples)
{
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);  // the glow on the bar's interactables (DrawSceneGlow)
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, iSamples > 0 ? 1 : 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, iSamples);
    // The staging ring for client arrays (2 MB by default): the scene draws from buffer objects and the UI's quads are small, so
    // a quarter of it does, and 1.5 MB of the GPU's memory is given back.
    SDL_SetHint("XODK_GL_STAGING_BYTES", "524288");
    graphics.m_pWindow = SDL_CreateWindow("PUKEY Bar 3D", WIDTH, HEIGHT, SDL_WINDOW_OPENGL);
    graphics.m_Context = graphics.m_pWindow != nullptr ? SDL_GL_CreateContext(graphics.m_pWindow) : nullptr;
    if (graphics.m_Context == nullptr) {
        std::printf("bar: no %dx context: %s\n", iSamples, SDL_GetError());
        DestroyGraphics(graphics);
        return false;
    }
    graphics.m_iSamples = iSamples;
    SDL_GL_SetSwapInterval(1);
    settings::SetGamma();
    if (iSamples > 0)
        glEnable(GL_MULTISAMPLE);
    graphics.m_pFont = gl::CreateTextFont();
    graphics.m_pStatistics = gl::CreateFrameStatistics({.reportSeconds = STATISTICS_SECONDS, .name = "bar"});
    return true;
}

// The loading screen (a scene and its UI pack take a few seconds to read): the warning screen's Femme turning in the bottom left corner.
struct Loading {
    SDL_Window *m_pWindow = nullptr;
    Ui m_Femme;  // her loop only
    Uint64 m_Start = 0, m_Shown = 0;
    float m_flOpacity = 1;
} g_Loading;

#ifdef _XBOX
// The console's loads are long enough to see: the screen goes black at once, Femme fades in if it takes longer than a moment, and out at the end.
constexpr float LOADING_WAIT = 1.0f, LOADING_FADE = 0.3f;
#endif

void DrawLoading(float flOpacity)
{
    Uint64 now = SDL_GetTicksNS();
    glViewport(0, 0, WIDTH, HEIGHT);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    Begin2D();
    {
        Pinned left(Side::LEFT);
        // As far from the side as she is from the bottom, which is where the warning screen has her.
        const float *pflCrop = g_Loading.m_Femme.m_aBootCrop;
        float flTop = 1080 - 548, flBelow = 1080 - (flTop + pflCrop[3] * 540);
        if (flOpacity > 0)
            DrawBootFemme(g_Loading.m_Femme, static_cast<float>(now - g_Loading.m_Start) / 1e9f, flBelow - pflCrop[0] * 960, flTop, flOpacity);
    }
    End2D();
    SDL_GL_SwapWindow(g_Loading.m_pWindow);
}

void ShowLoading()
{
    Uint64 now = SDL_GetTicksNS();
    if (g_Loading.m_Shown != 0 && now - g_Loading.m_Shown < SDL_NS_PER_SECOND / 24)
        return;
    g_Loading.m_Shown = now;
#ifdef _XBOX
    g_Loading.m_flOpacity = std::clamp((static_cast<float>(now - g_Loading.m_Start) / 1e9f - LOADING_WAIT) / LOADING_FADE, 0.0f, 1.0f);
#endif
    DrawLoading(g_Loading.m_flOpacity);
}

void StartLoading(Graphics &graphics)
{
    g_Loading.m_pWindow = graphics.m_pWindow;
    g_Loading.m_Start = SDL_GetTicksNS();
    g_Loading.m_Shown = 0;
    LoadBootFemme(DataPath("loading.pkl"), g_Loading.m_Femme);
    ShowLoading();
#if !(defined(SKIP_TITLE) || defined(TITLE_TEST)) || defined(CLEAR_TEST)
    g_fnLoadTick = ShowLoading;  // (the other test builds show the steps of the load instead)
#endif
}

void EndLoading()
{
#ifdef _XBOX
    const float flFrom = g_Loading.m_flOpacity;
    const Uint64 began = SDL_GetTicksNS();
    for (float flLeft = flFrom; g_fnLoadTick != nullptr && flLeft > 0;) {
        flLeft = flFrom - static_cast<float>(SDL_GetTicksNS() - began) / 1e9f / LOADING_FADE;
        DrawLoading(std::max(flLeft, 0.0f));
    }
    g_Loading.m_flOpacity = 0;
#endif
    g_fnLoadTick = nullptr;
    FreeBootFemme(g_Loading.m_Femme);
}

#if defined(SKIP_TITLE) || defined(TITLE_TEST)
// Test builds: each step of a load on the screen with the memory left, so the last one shown is where it stopped.
Graphics *g_pTraceGraphics = nullptr;

// The lowest free memory so far and the stages' lowest points (memwatch.cpp), from y down; the memory sampled as a frame is drawn.
void ShowWatch(int y, int iMost)
{
    if (g_pTraceGraphics == nullptr || g_pTraceGraphics->m_pFont == nullptr)
        return;
    memwatch::Frame();
#ifdef CLEAR_TEST
    iMost = 0;  // nothing over the picture
#endif
    static char s_szText[14][112];
    int n = memwatch::Lines(s_szText, std::min(iMost, 14));
    for (int i = 0; i < n; i++)
        gl::PrintString(g_pTraceGraphics->m_pFont, 8, y + 14 * i, {.scale = 1.0f, .outlineColor = 0xFF000000}, "%s", s_szText[i]);
}

void ShowLoadStep(const char *pszStep)
{
    if (g_pTraceGraphics == nullptr || g_pTraceGraphics->m_pFont == nullptr || g_fnLoadTick != nullptr)
        return;
    xodk::graphics::gpu::MemoryStatistics gpu = xodk::graphics::gpu::GetMemoryStatistics();
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    gl::PrintString(g_pTraceGraphics->m_pFont, 24, 40, {.scale = 2.0f}, "%s", pszStep);
    gl::PrintString(g_pTraceGraphics->m_pFont, 24, 80, {.scale = 2.0f}, "free %u KB", static_cast<unsigned>(xodk::runtime::memory::GetAvailableMemoryBytes() / 1024));
    gl::PrintString(g_pTraceGraphics->m_pFont, 24, 120, {.scale = 2.0f}, "gpu used %u KB of %u, largest free %u KB", static_cast<unsigned>(gpu.usedBytes / 1024),
                    static_cast<unsigned>(gpu.reservedBytes / 1024), static_cast<unsigned>(gpu.largestFreeBlock / 1024));
    ShowWatch(180, 14);
    SDL_GL_SwapWindow(g_pTraceGraphics->m_pWindow);
}

// The memory line for the stages with no overlay of their own (the intro, the title, the bar): heap free, GPU used / reserved.
#ifdef MEM_PROBE
// What the kernel and the hardware say about memory (make MEM_PROBE=yes): total and free pages, the NV2A's own idea of the RAM
// (NV_PFB_CSTATUS), and how far up contiguous blocks and ordinary heap pages go: the highest physical address each reached.
char g_szProbeText[2][160];
void RunMemoryProbe()
{
    namespace memory = xodk::runtime::memory;
    unsigned long long ullCstatus = *reinterpret_cast<volatile uint32_t *>(0xFD10020C);
    uintptr_t highContiguous = 0;
    int iContiguous = 0;
    std::vector<void *> blocks;
    for (; iContiguous < 120; iContiguous++) {
        void *pBlock = memory::AllocateContiguous(1 << 20, memory::CacheMode::CACHED, 4096, 0xFFFFFFFF);
        if (pBlock == nullptr)
            break;
        blocks.push_back(pBlock);
        highContiguous = std::max(highContiguous, memory::GetPhysicalAddress(pBlock));
    }
    for (void *pBlock : blocks)
        memory::FreeContiguous(pBlock);
    blocks.clear();
    uintptr_t highHeap = 0;
    int iHeapBlocks = 0;
    for (; iHeapBlocks < 120; iHeapBlocks++) {
        void *pBlock = std::malloc(1 << 20);
        if (pBlock == nullptr)
            break;
        std::memset(pBlock, 1, 1 << 20);
        blocks.push_back(pBlock);
        for (size_t nAt = 0; nAt < (1 << 20); nAt += 4096)
            highHeap = std::max(highHeap, memory::GetPhysicalAddress(static_cast<char *>(pBlock) + nAt));
    }
    for (void *pBlock : blocks)
        std::free(pBlock);
    std::snprintf(g_szProbeText[0], sizeof(g_szProbeText[0]), "total %u MB free %u KB pfb %llu MB", static_cast<unsigned>(memory::GetTotalMemoryBytes() >> 20),
                  static_cast<unsigned>(memory::GetAvailableMemoryBytes() >> 10), ullCstatus >> 20);
    std::snprintf(g_szProbeText[1], sizeof(g_szProbeText[1]), "contig %d MB top %lX  heap %d MB top %lX", iContiguous, static_cast<unsigned long>(highContiguous), iHeapBlocks,
                  static_cast<unsigned long>(highHeap));
    std::printf("memprobe: %s | %s\n", g_szProbeText[0], g_szProbeText[1]);
}
#endif

void ShowMemoryLine()
{
#ifdef CLEAR_TEST
    return;  // nothing over the picture
#endif
    if (g_pTraceGraphics == nullptr || g_pTraceGraphics->m_pFont == nullptr)
        return;
#ifdef MEM_PROBE
    if (g_szProbeText[0][0] == 0)
        RunMemoryProbe();
    gl::PrintString(g_pTraceGraphics->m_pFont, 8, 24, {.scale = 1.0f, .outlineColor = 0xFF000000}, "%s", g_szProbeText[0]);
    gl::PrintString(g_pTraceGraphics->m_pFont, 8, 40, {.scale = 1.0f, .outlineColor = 0xFF000000}, "%s", g_szProbeText[1]);
#endif
    xodk::graphics::gpu::MemoryStatistics gpu = xodk::graphics::gpu::GetMemoryStatistics();
    gl::PrintString(g_pTraceGraphics->m_pFont, 8, 8, {.scale = 1.0f, .outlineColor = 0xFF000000}, "free %u KB  gpu %u/%u KB  largest %u KB",
                    static_cast<unsigned>(xodk::runtime::memory::GetAvailableMemoryBytes() / 1024), static_cast<unsigned>(gpu.usedBytes / 1024),
                    static_cast<unsigned>(gpu.reservedBytes / 1024), static_cast<unsigned>(gpu.largestFreeBlock / 1024));
    ShowWatch(56, 12);
}

void ShowComicMemory()
{
#ifdef CLEAR_TEST
    return;  // nothing over the picture
#endif
    if (g_pTraceGraphics == nullptr || g_pTraceGraphics->m_pFont == nullptr)
        return;
    xodk::graphics::gpu::MemoryStatistics gpu = xodk::graphics::gpu::GetMemoryStatistics();
    gl::PrintString(g_pTraceGraphics->m_pFont, 8, 8, {.scale = 1.0f, .outlineColor = 0xFF000000}, "step %d at %.1f  %.0f/%.0f ms  free %u KB  gpu %u/%u KB  largest %u KB", g_iComicStep, static_cast<double>(g_flComicClock), static_cast<double>(g_flComicFrameMs), static_cast<double>(g_flComicDrawMs),
                    static_cast<unsigned>(xodk::runtime::memory::GetAvailableMemoryBytes() / 1024), static_cast<unsigned>(gpu.usedBytes / 1024),
                    static_cast<unsigned>(gpu.reservedBytes / 1024), static_cast<unsigned>(gpu.largestFreeBlock / 1024));
    ShowWatch(24, 12);
}
#endif

// The UI pack, into the context there is (after the scene: the scene has the memory first).
void LoadUiPack(Ui &ui)
{
    std::string error;
    if (!LoadUi(DataPath("ui.pkl"), ui, error, true)) {  // (Femme's standing picture and talk loop later, as drawn)
        std::printf("bar: the UI did not load: %s\n", error.c_str());
        FreeUi(ui);
    }
    FreeTitlePictures(ui);  // the title's only
    mouth::Preload();       // Femme's lip sync, under the loading screen: her first line would read it in the middle of a frame
    EndLoading();
#if defined(SKIP_TITLE) || defined(TITLE_TEST)
    ShowLoadStep(ui.m_Atlas != 0 ? "ui loaded" : "ui failed");
#endif
}

// The area's scene, in the window there is (made with the antialiasing chosen if there is none), with fewer samples
// each time the memory runs out.
bool OpenArea(Graphics &graphics, Scene &scene, int iArea, int &iChoice, std::string &error)
{
    std::string path = DataPath(std::string(AREAS[iArea].m_pszFile) + ".pkl");
    for (; iChoice < 3; iChoice++) {
        if (graphics.m_pWindow == nullptr && !CreateGraphics(graphics, SAMPLE_CHOICES[iChoice]))
            continue;
        StartLoading(graphics);
#if defined(SKIP_TITLE) || defined(TITLE_TEST)
        g_pTraceGraphics = &graphics;
        g_fnSceneLoadStep = ShowLoadStep;
#endif
        if (graphics.m_iSamples == 0)
            MakeKeptScene();
        if (LoadScene(path, scene, error, true))
            return true;
        FreeScene(scene);
        if (error != "out of memory")
            return false;
        std::printf("bar: %s out of memory at %dx antialiasing\n", AREAS[iArea].m_pszFile, graphics.m_iSamples);
        EndLoading();
        DestroyGraphics(graphics);
    }
    iChoice = NO_SAMPLES;
    if (graphics.m_pWindow == nullptr)
        CreateGraphics(graphics, 0);  // for the message
    return false;
}

// Projection x view for an eye looking along yaw (about +Y, 0 down -Z) and pitch (up positive).
void ViewProjection(const float flEye[3], float flYaw, float flPitch, float flFov, float *pflOut)
{
    float flAspect = IsWidescreen() ? 16.0f / 9.0f : static_cast<float>(WIDTH) / HEIGHT;
    float flRight = NEAR_PLANE * std::tan(flFov / 2), flTop = flRight / flAspect;
    float aProjection[16] = {NEAR_PLANE / flRight, 0, 0, 0, 0, NEAR_PLANE / flTop, 0, 0, 0, 0, -(FAR_PLANE + NEAR_PLANE) / (FAR_PLANE - NEAR_PLANE), -1,
                            0, 0, -2 * FAR_PLANE * NEAR_PLANE / (FAR_PLANE - NEAR_PLANE), 0};
    float flCy = std::cos(flYaw), flSy = std::sin(flYaw), flCp = std::cos(flPitch), flSp = std::sin(flPitch);
    float aForward[3] = {-flSy * flCp, flSp, -flCy * flCp}, aSide[3] = {flCy, 0, -flSy};
    float aUp[3] = {aSide[1] * aForward[2] - aSide[2] * aForward[1], aSide[2] * aForward[0] - aSide[0] * aForward[2], aSide[0] * aForward[1] - aSide[1] * aForward[0]};
    auto dot = [](const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
    float aView[16] = {aSide[0], aUp[0], -aForward[0], 0, aSide[1], aUp[1], -aForward[1], 0, aSide[2], aUp[2], -aForward[2], 0,
                      -dot(aSide, flEye), -dot(aUp, flEye), dot(aForward, flEye), 1};
    Multiply(aProjection, aView, pflOut);
}

// A stick's two axes with a round dead zone, scaled so the edge of the zone is 0 and full tilt 1.
void ReadStick(SDL_Gamepad *pPad, SDL_GamepadAxis xAxis, SDL_GamepadAxis yAxis, float &x, float &y)
{
    x = y = 0;
    if (pPad == nullptr)
        return;
    float flAx = SDL_GetGamepadAxis(pPad, xAxis) / 32767.0f, flAy = SDL_GetGamepadAxis(pPad, yAxis) / 32767.0f;
    float flLength = std::sqrt(flAx * flAx + flAy * flAy);
    if (flLength < DEAD_ZONE)
        return;
    float flScaled = std::min(1.0f, (flLength - DEAD_ZONE) / (1 - DEAD_ZONE));
    x = flAx / flLength * flScaled;
    y = flAy / flLength * flScaled;
}

#ifdef BAR_TOUR
struct TourView {
    float m_aEye[3];
    float m_flYaw, m_flPitch;
    const char *m_pszName;
};
// glTF metres (x = UE X, y = UE Z, z = UE Y), yaw 0 looking down -Z (UE -Y).
constexpr TourView TOUR[] = {
    {{0.0f, 1.86f, -0.013f}, 0.0f, 0.0f, "seat"},
    {{0.0f, 1.86f, -0.013f}, 1.5708f, 0.0f, "seat, left"},
    {{0.0f, 1.86f, -0.013f}, -1.5708f, 0.0f, "seat, right"},
    {{0.0f, 1.86f, -0.013f}, 3.1416f, 0.0f, "seat, behind"},
    {{0.0f, 1.86f, -0.013f}, 0.0f, -0.6f, "seat, table"},
    {{-2.5f, 1.65f, -1.5f}, -0.8f, -0.1f, "bar, from the left"},
    {{2.5f, 1.65f, -1.5f}, 0.8f, -0.1f, "bar, from the right"},
};
constexpr float TOUR_SECONDS = 5.0f;
constexpr float WALK_SECONDS = 20.0f;
constexpr float AREA_SECONDS = 6.0f;  // then each other area's start, this long
bool g_bTourNextArea = false;
#ifdef CAPTURE_TEST
// The cameras of PC captures (tools/capture_views.py writes them), to score the console's picture against the PC's.
constexpr struct {
    int m_iArea;
    float m_aEye[3], m_flYaw, m_flPitch;
    const char *m_pszName;
} CAPTURES[] = {
#include "graphics/capture_views.inc"
};
constexpr int CAPTURE_COUNT = sizeof(CAPTURES) / sizeof(CAPTURES[0]);
int g_iCaptureShown = 0;
#endif
#endif

} // namespace

// TripDeath's chance: 50 % while END_040 is not reached, 5 % after (the PC's later comment; its earlier says 1 %). TRIP_TEST: always.
static bool TripRoll(bool bOverkill, bool bReached)
{
#ifdef TRIP_TEST
    (void)bOverkill;
    (void)bReached;
    return true;
#else
    return bOverkill && SDL_GetTicks() % 100 < (bReached ? 5u : 50u);
#endif
}

#ifdef MENU_TEST
// The in-game menu worked by itself, a press every 1.2 s. In the bar: a soul of the row, the card list and a card, the question answered No,
// then Quit Game. In a match, the first time it is allowed: Settings and back, then Title Screen.
settings::Input MenuTest(float flNow, bool bInBattle, bool &bStart)
{
#ifdef QUIT_TEST
    static const char *const BAR = "..d.d.d.d.A.u.A", *const MATCH = BAR;
#else
    static const char *const BAR = "..l.l.r.r..A.r.A.B.d.dd.A.B..dddA..B.dd...A.u.A", *const MATCH = "...d.A..B..d.A.u.A";
#endif
#ifdef MENU_AGAIN  // in a match, 1.5 s after it was closed again and again: every place it may come up
    static float s_flClosedAt = -10;
    if (bInBattle && menu::IsOpen())
        s_flClosedAt = flNow;
#endif
    static float s_flOpenedAt = -1;
    static size_t s_nDone = 0;
    static bool s_bWasOpen = false, s_bFinished = false;
    settings::Input input;
    if (!menu::IsOpen()) {
        if (s_bWasOpen)
            s_bFinished = true;
        bStart = !s_bFinished && flNow > 4;
#ifdef MENU_AGAIN
        s_bWasOpen = s_bFinished = false;
        bStart = flNow - s_flClosedAt > 1.5f;
        s_nDone = 0;
#endif
        static bool s_bGiven = false;
        if (bStart && !bInBattle && !s_bGiven) {  // something to show: a card won and risen, a Virtue, a special soul, a common one
            s_bGiven = true;
            for (const char *pszKey : {"SOULS_UNIQUE_WRATH01", "SOULS_UNIQUE_WRATH02", "SOULS_UNIQUE_CHARITY01", "SOULS_UNIQUE_ICE01", "SOULS_COMMON_DRUNKARD01", "SOULS_UNIQUE_GREED01"})
                for (int iId = 1; iId < souls::Count(); iId++)
                    if (std::strcmp(souls::Get(iId).m_pszKey, pszKey) == 0)
                        souls::Swallow(iId);
        }
        return input;
    }
    if (!s_bWasOpen)
        s_flOpenedAt = flNow;
    s_bWasOpen = true;
    const char *pszSteps = bInBattle ? MATCH : BAR;
#ifdef MENU_AGAIN
    pszSteps = ".B";
#endif
    size_t nStep = static_cast<size_t>((flNow - s_flOpenedAt) / 1.2f);
    if (nStep <= s_nDone || nStep > std::strlen(pszSteps))
        return input;
    s_nDone = nStep;
    char cKey = pszSteps[nStep - 1];
    input.m_bA = cKey == 'A', input.m_bB = cKey == 'B', input.m_bUp = cKey == 'u', input.m_bDown = cKey == 'd', input.m_bLeft = cKey == 'l', input.m_bRight = cKey == 'r';
    return input;
}
#endif

int main()
{
    CRASH_GUARD_HERE;
#ifdef HD
    SDL_SetHint("XODK_VIDEO_MODE", "720p");
    SDL_SetHint("XODK_FRAMEBUFFERS", "2");  // (a third would be 3.5 MB)
    SDL_SetHint(SDL_HINT_VIDEO_DOUBLE_BUFFER, "1");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD))
        std::printf("bar: SDL_Init: %s\n", SDL_GetError());
#if defined(CRASH_GUARD) || defined(_DEBUG)
    crash::Prepare();
#endif
    FindScreenShape();
    // A frame of the whole bar carries over a megabyte of indices: room for it, so the CPU builds the next frame while
    // the GPU draws this one.
    if (!gpu::SetPushBufferSize(3 * 1024 * 1024))
        std::printf("bar: push buffer stays at its default size\n");

    Graphics graphics;
    Scene scene;
    Ui ui;
    std::string error;
    int iChoice = NO_SAMPLES, iArea = 0;
    SDL_Gamepad *pPad = nullptr;
    audio::Start();
#ifdef SPEED_TEST
    save::g_bHeld = true;  // (and nothing of an older save is brought over)
#else
    save::BringOver();
#endif
#ifdef SEEN_TEST
    save::TestSeen();
#endif
    settings::Load();
    EventPack events;
    if (!events.Open(DataPath("event.pkl")))
        std::printf("bar: the event pictures did not load\n");
    menu::Init(events, DataPath("soul.pkl"), DataPath("battle.pkl"));
    soulresult::Init(events, DataPath("soul.pkl"), DataPath("battle.pkl"));  // the soul screens' pictures (read when shown) and the aura's sheet
    EventPack storyPack;  // the story's pictures (story.pkl)
    EventPack facePack;  // Femme's faces at the stool
    if (!facePack.Open(DataPath("faces.pkl")))
        std::printf("faces.pkl is missing: one face for every line\n");
    if (!storyPack.Open(DataPath("story.pkl")))
        std::printf("bar: the story's pictures did not load\n");
    EventPack pastPack;  // the paintings' movies
    if (!pastPack.Open(DataPath("paintings.pkl")))
        std::printf("bar: the paintings' movies did not load\n");
    // The player's coins and whether they have won a match (kept from match to match; after a game over the title's
    // Continue goes back to the save, New Game begins again).
    int iCoins = 100;
    bool bWonOnce = false;
    int iExperience = 0;  // the player's: the alcohol drunk in matches
    int iLateDrunk = 0;   // what level 4's third win adds to it on the growth screen
    int iRetryAfter = 0;  // the growth screen's retry button after an ending (story::Ending::retry): 1 the search before, 2 the last battle
    bool bInChallenge = false;  // 99 Showdowns in Hell: which save the game is on
restart:  // the title again after a game over
    bool bNewGame = false;  // the first event: its door comic played, the rest in the bar
    souls::Reset();  // what the souls gave: a new game has none (Continue reads them from the save)
    rules::SetSuggestSeen(false);  // and she has not suggested a rule yet (the same)
    save::Progress progress;
    bool bResumed = false;  // Continue
#ifdef _DEBUG
    debug_menu::Reset();
#endif
#if !defined(BAR_TOUR) && !defined(SKIP_TITLE)
    // The intro first, in the window the bar will use; its UI is given back before the bar loads.
    if (CreateGraphics(graphics, SAMPLE_CHOICES[iChoice])) {
        std::string Error;
        if (LoadUi(DataPath("intro.pkl"), ui, Error)) {
#ifdef TITLE_TEST
            g_pTraceGraphics = &graphics;
            g_fnComicOverlay = ShowComicMemory;
            g_fnMemoryOverlay = ShowMemoryLine;
            g_fnEventLoadStep = ShowLoadStep;
#endif
            // The story's save and 99 Showdowns in Hell's, each with its own LEVEL, coins and souls; the endings and what was seen are the same in both.
            save::Progress hell;
            save::UseChallenge(true);
            bool bHasHell = save::Load(hell);
            save::UseChallenge(false);
            bool bHasSave = save::Load(progress);
            progress.m_u32Endings = hell.m_u32Endings = progress.m_u32Endings | hell.m_u32Endings;
            if (bHasSave && bHasHell) {
                progress.m_u8Nights = hell.m_u8Nights = std::max(progress.m_u8Nights, hell.m_u8Nights);
                progress.m_bFamSuggested = hell.m_bFamSuggested = progress.m_bFamSuggested || hell.m_bFamSuggested;
                progress.m_bSeenFirstPlay = hell.m_bSeenFirstPlay = progress.m_bSeenFirstPlay || hell.m_bSeenFirstPlay;
                progress.m_bSeenLevel = hell.m_bSeenLevel = progress.m_bSeenLevel || hell.m_bSeenLevel;
            }
            TitleSaves saves{bHasSave, bHasHell, save::ChallengeOpen(progress.m_u32Endings), progress.m_bSeenChallenge, progress.m_iCoins, progress.m_iExperience};
#ifdef HELL_TEST
            saves.m_bUnlocked = true;
#endif
            static bool s_bIntroShown = false;  // the notice and the opening come once, when the game starts: "Title Screen" goes to the title
            if (s_bIntroShown)
                FreeBootFemme(ui);
            bool bRetrying = iRetryAfter != 0 && (bInChallenge ? bHasHell : bHasSave);  // the ending's Continue goes on from the save, past the title (RetryFromSearchOnRetry)
            TitleResult choice = bRetrying && bInChallenge            ? TitleResult::CHALLENGE_CONTINUE
                                 : bRetrying                         ? TitleResult::CONTINUE
                                 : s_bIntroShown || RunIntro(graphics.m_pWindow, ui, pPad) ? RunTitle(graphics.m_pWindow, ui, pPad, saves) : TitleResult::QUIT;
            s_bIntroShown = true;
            if (saves.m_bPressed != progress.m_bSeenChallenge) {
                progress.m_bSeenChallenge = saves.m_bPressed;
                if (bHasSave)
                    (void)save::Store(progress);
            }
            save::g_bChallengeSeen = saves.m_bPressed;
            bInChallenge = choice == TitleResult::CHALLENGE || choice == TitleResult::CHALLENGE_CONTINUE;
            save::UseChallenge(bInChallenge);
            if (choice == TitleResult::CHALLENGE) {  // StartChallengeNewGame: its own save, the first round at once
                hell = save::NewChallenge(progress);
#ifdef HELL_TEST
                hell.m_iRound = HELL_TEST;
                hell.m_iCoins = 999;
#endif
                (void)save::Store(hell);
            }
            if (bInChallenge)
                progress = hell;
            if (bRetrying) {
                progress.m_bInBar = iRetryAfter != 2;  // RetryFromLastBattle: the match again; else the stool
                if (iRetryAfter != 2)
                    progress.m_iLives = -1;  // (the retry has the candles full again)
            }
            iRetryAfter = 0;
            bool bQuit = choice == TitleResult::QUIT;
            bResumed = choice == TitleResult::CONTINUE || bInChallenge;
            if (choice == TitleResult::NEW_GAME) {
                // WB_Title saves as soon as New Game is picked: everything afresh but the LEVEL and the coins ("Your
                // LEVEL and coins will carry over.") and what was reached and seen (the PC's program at 0x144e10d07: the endings,
                // the helps, the notes, the tips, the paintings, RecordOneNight).
                save::Progress fresh;
                if (bHasSave) {
                    fresh.m_iCoins = progress.m_iCoins;
                    fresh.m_iExperience = progress.m_iExperience;
                    fresh.m_u32Endings = progress.m_u32Endings;
                    fresh.m_u8Nights = progress.m_u8Nights;
                    std::copy(std::begin(progress.m_aTipKnown), std::end(progress.m_aTipKnown), fresh.m_aTipKnown);
                    fresh.m_bLustTip = progress.m_bLustTip;
                    fresh.m_u8Paintings = progress.m_u8Paintings;
                    fresh.m_bFamSuggested = progress.m_bFamSuggested;
                    fresh.m_bSeenFirstPlay = progress.m_bSeenFirstPlay;
                    fresh.m_bSeenLevel = progress.m_bSeenLevel;
                    fresh.m_bSeenChallenge = progress.m_bSeenChallenge;
                }
                fresh.m_bStrong = saves.m_bStrong;
                fresh.m_iTutorial = saves.m_bTutorial ? 1 : 0;
                progress = fresh;
                (void)save::Store(progress);
            }
            help::SetSeen(help::Kind::ROUND, progress.m_bSeenFirstPlay);
            help::SetSeen(help::Kind::LEVEL, progress.m_bSeenLevel);
            tutorial::SetState(progress.m_iTutorial);
            iCoins = progress.m_iCoins;
            bWonOnce = progress.m_bWonOnce;
            iExperience = progress.m_iExperience;
            match::SetLevel(progress.m_iLevel);
            match::SetChallengeBlock(progress.m_iBlock);
            match::SetStrong(progress.m_bStrong);
            match::SetPlayerLevel(match::LevelAt(iExperience));
            if (progress.m_iLives < 0)
                match::RefillLives();  // New Game, a save from before the candles, or a retry: full
            else
                match::SetLives(progress.m_iLives);
#ifdef MATCH_TEST
            bResumed = true;  // as Continue from a save before a match: no comic, no opening
            progress.m_iRound = 2;
#ifdef LIVES_TEST
#ifndef LIVES_LEVEL
#define LIVES_LEVEL 3
#endif
            // LEVEL 3 (one life; make LIVES_LEVEL=6 for two, 10 for three); every match is lost at once (battle.cpp): the second with no life left.
            iExperience = match::ExperienceFor(LIVES_LEVEL);
            match::SetPlayerLevel(LIVES_LEVEL);
            match::RefillLives();
#ifdef DEATH_LEVEL
            // The first match lost is CS_EVENT_020_00, at this story level; its Continue is then taken.
            progress.m_iLevel = DEATH_LEVEL;
            match::SetLevel(DEATH_LEVEL);
            match::SetLives(0);
#endif
#endif
#endif
            // New Game: CS_EVENT_000_00's comic (her at the door; the door shut and locked) before the bar.
            if (!bQuit && !bResumed) {
                bNewGame = true;
#ifdef COMIC_TEST
                constexpr ComicScene FIRST_COMIC = ComicScene::DEATH;
                bQuit = RunComic(graphics.m_pWindow, ui, pPad, events, ComicScene::BAD_END) == ComicResult::QUIT ||
                       !RunGrowth(graphics.m_pWindow, ui, pPad, events, 20, 50, false);  // LEVEL 1 to 3
#else
                constexpr ComicScene FIRST_COMIC = ComicScene::DOOR;
#endif
                bQuit = RunComic(graphics.m_pWindow, ui, pPad, events, FIRST_COMIC) == ComicResult::QUIT;
            }
            if (bQuit) {
                FreeUi(ui);
                DestroyGraphics(graphics);
                audio::Stop();
                SDL_Quit();
                return 0;
            }
        } else {
            std::printf("bar: the UI did not load: %s\n", Error.c_str());
        }
        FreeUi(ui);
    }
#endif
    bool bLoaded = OpenArea(graphics, scene, iArea, iChoice, error);
    LoadUiPack(ui);
    Search search;
    search.m_pUi = &ui;
    EventPicture wave, flames;  // her arm's sheet; the candles' flames
    EventPicture candles, candleOut;  // the lives' candles and one going out, while they are there
    events.Load("flames", flames);
    int iFemmeWanted = -1;  // which of her bar pictures were asked for last (1 the talk loop, 2 standing, 4 level 4's standing)
#ifdef SAVE_TEST
    search.m_iWins = 2;  // the first win is then the third: the special soul is in what is saved
    souls::Swallow(33);               // an unlock and a next-round soul in the save
    souls::Swallow(static_cast<int>(souls::DRUNKARD));
    // The story's: the key items, three endings, two paintings, the three DA_Soul_Unique_Ice (the next-round soul is the Drunkard's).
    search.m_bHasGold = search.m_bHasFragment = true;
    search.m_u32Endings = (1u << 3) | (1u << 5) | (1u << 6);
    search.m_u8Paintings = 3;
    for (int iId = 52; iId <= 54; iId++)
        souls::Swallow(iId);
#endif
    bool bCanWalk = true;
    float flFov = WalkingFov();
    std::vector<float> collision = std::move(scene.m_Collision);
    auto walker = std::make_unique<Walker>(collision);
    // Femme standing behind the counter (LV_Sandbox_SearchMode_Fam's BP_LookPlayerCamera, at UE (0, -244)) has a
    // BlockAllDynamic capsule of radius 60 at the actor's scale 0.5: 30 cm.
    constexpr float FEMME_POST[3] = {0.0f, -2.44f, 0.30f};
    // LV_Sandbox_MainGame_Light_Event000's light: the bar's lights cut to a tenth or so and the exposure down, cooled,
    // with the stool's spot narrowed to 7.75 degrees and made 19 times stronger: dark, but a warm pool round the stool
    // (the spot 4.2 m up: 0.57 m round on the floor).
    SceneLight eventLight;
    {
        const float aDim[3] = {0.15f * 0.85f, 0.15f * 0.9f, 0.15f}, aPool[3] = {1.15f, 1.15f * 0xE0 / 255.0f, 1.15f * 0xC4 / 255.0f};
        eventLight.m_Picture = MakeSpotPool(1.6f, 0.3f, 0.62f, aDim, aPool);
        eventLight.m_aCentre[0] = -0.02f;
        eventLight.m_aCentre[1] = -0.78f;
        eventLight.m_flHalf = 1.6f;
    }
    float flYaw = scene.m_Spawn.m_flYaw, flPitch = 0, aEye[3] = {scene.m_Spawn.m_aEye[0], scene.m_Spawn.m_aEye[1], scene.m_Spawn.m_aEye[2]};
    if (bNewGame) {
        // @WarpPlayer OP_EnterBar: just in at the door (UE (540, 18, 4), yaw -160); the song is the comic's.
        aEye[0] = 5.395f;
        aEye[1] = 0.04f + Walker::EYE_HEIGHT;
        aEye[2] = 0.177f;
        flYaw = 1.2217f;
        events.Load("wave", wave);
        search.m_FirstEvent.m_pWave = &wave;
        StartArrival(search);
        // BP_Event000_PassageBlock: an invisible wall across the way behind the counter (UE (443, -158), yaw 90, box
        // 160 x 40 cm), there while Light_Event000 is.
        walker->Block(3.63f, -1.78f, 5.23f, -1.38f);
    } else if (bResumed) {
        // CS_Search_Continue: on the stool's spot as after a match (its spawn transform), or the first match.
        save::Restore(progress, search);
        for (int i = 0; i < 3; i++)
            aEye[i] = STOOL_EYE[i];
        flYaw = 0;
        ResumeSearch(search, progress.m_bInBar);
        search.m_bLevelOpening = bInChallenge && !progress.m_bInBar && search.m_iRound == 1;  // CS_EVENT_CHALLENGE_000_00
    } else {
        audio::PlayMusic("bgm070", 0.0f, 1.0f);  // level 1's search BGM (DA_GameLevel_01)
    }
    walker->Place(aEye);
    walker->Eye(aEye);
    Uint64 areaShown = SDL_GetTicksNS();

    Battle *pBattle = nullptr;
    StickPresses stick;  // the left stick as a d-pad
    bool bLeftTrigger = true, bRightTrigger = true;  // the triggers as the settings' tab buttons: held until let go, as the stick
    bool bGameOver = false;
    // After a loss with a life left (lose.hpp): LS_PukePlayer (active, t seconds in), what to tell the growth screen,
    // and what the walk afterwards is (`flRestroomSeconds`: the black fades in over its first half second).
    struct {
        bool m_bActive = false;
        float m_flT = 0;
        int m_iLivesBefore = 0, m_iDrunk = 0;
        bool m_bOverkill = false;  // the match was lost by 10 or more over the max (TripDeath)
    } puke;
    float flRestroomSeconds = 0;  // that walk, from the growth screen on
    // The autosave: what the disk has, and when the last one was (`search.m_flClock`), for the toast.
    save::Progress stored = progress;
    float flSavedAt = -10;
    bool bSavedWell = true;
    bool aStandMissing[3] = {};
    int iSoulRead = 0;  // of the soul's pictures, in the order below
    constexpr int SOUL_READS = 20;
    bool bFlying = false, bRunning = true;
#ifdef SHOW_TIMES  // (a test build's -DSHOW_TIMES)
    bool bShowStatistics = true;
#else
    bool bShowStatistics = false;
#endif
    Uint64 last = SDL_GetTicksNS(), start = last;
    DrawCounts counts{};
    // A match is played in the part of the bar its cameras can see (tools/make_matchbar.py), which leaves it 9 MB more; the whole bar comes back after it.
    // Both under a black screen. The player's collision and place stay as they were. Without the file the match has the whole bar.
    bool bMatchBar = false;
    auto barFor = [&](bool bMatch) {
        if (iArea != 0 || bMatch == bMatchBar)
            return;
        const Uint64 began = SDL_GetTicksNS();
        const Spawn spawn = scene.m_Spawn;
        glFinish();
        FreeScene(scene);
        if (bMatch)
            KeepRoom();
        bLoaded = LoadScene(DataPath(bMatch ? "matchbar.pkl" : "bar.pkl"), scene, error, !bMatch);
        if (!bLoaded) {
            // Once more with the UI's pictures out of the way, and rather the match's part of it than none.
            audio::NoteTrouble((bMatch ? "matchbar.pkl: " : "bar.pkl: ") + error);
            FreeScene(scene);
            FreeUi(ui);
            bMatch = false;
            bLoaded = LoadScene(DataPath("bar.pkl"), scene, error, true);
            if (!bLoaded) {
                audio::NoteTrouble("bar.pkl again: " + error);
                FreeScene(scene);
                bMatch = true;
                bLoaded = LoadScene(DataPath("matchbar.pkl"), scene, error);
            }
            LoadUiPack(ui);
            iFemmeWanted = -1;
        }
        std::vector<float>().swap(scene.m_Collision);
        scene.m_Spawn = spawn;
        bMatchBar = bMatch;
        audio::NoteLoad(bMatch ? "matchbar.pkl" : "bar.pkl", scene.m_nFileBytes, false, static_cast<float>(SDL_GetTicksNS() - began) / 1e6f);
        last = SDL_GetTicksNS();
    };
    // The scene of the bar or of the search after a loss given back / read (its pictures, the bar's UI pack and the walker follow it).
    auto freeArea = [&]() {
        EventPack::Free(candles);
        EventPack::Free(candleOut);
        FreeUi(ui);
        FreeScene(scene);
        walker.reset();
    };
    auto loadArea = [&](int iNewArea) {
        bMatchBar = false;
        iArea = iNewArea;
        bLoaded = OpenArea(graphics, scene, iArea, iChoice, error);
        LoadUiPack(ui);
        collision = std::move(scene.m_Collision);
        walker = std::make_unique<Walker>(collision);
        if (iArea == 0)
                bFlying = false;
        iFemmeWanted = -1;  // (her pictures went with the UI pack)
        areaShown = SDL_GetTicksNS();
        last = areaShown;
    };
    // The notes seen are kept at once, under the note itself: the match may be left, or the console turned off, before the next autosave.
    int iSeenKept = tutorial::State() << 2 | help::Seen(help::Kind::ROUND) << 1 | help::Seen(help::Kind::LEVEL) << 0;
    auto keepSeen = [&iSeenKept]() {
        const int iSeen = tutorial::State() << 2 | help::Seen(help::Kind::ROUND) << 1 | help::Seen(help::Kind::LEVEL) << 0;
        if (iSeen == iSeenKept)
            return;
        iSeenKept = iSeen;
#if !defined(BAR_TOUR) && !defined(SKIP_TITLE)
        save::StoreSeen();
#endif
    };
    while (bRunning) {
        if (!help::Showing() || help::Age() > 0.5f)
            keepSeen();
#ifdef SEEN_TEST
        // The first match left for the title as soon as three tips were seen; Continue then must not show them again.
        static bool s_bLeft = false;
        if (!s_bLeft && tutorial::On() && !tutorial::Due(tutorial::Tip::LOCKIN) && !help::Showing()) {
            s_bLeft = bGameOver = true;
            bRunning = false;
            audio::StopMusic(1.0f);
        }
#endif
        bool bChangeSamples = false;
        int iChangeArea = 0;
        Presses presses;
        BattleInput battleInput;
        bool bStartPressed = false;
#ifdef BAR_TOUR
        if (g_bTourNextArea) {
            iChangeArea = 1;
            g_bTourNextArea = false;
        }
#endif
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) {
                bRunning = false;
            } else if (event.type == SDL_EVENT_GAMEPAD_ADDED) {
                if (pPad == nullptr)
                    pPad = SDL_OpenGamepad(event.gdevice.which);
            } else if (event.type == SDL_EVENT_GAMEPAD_REMOVED) {
                if (pPad != nullptr && SDL_GetGamepadID(pPad) == event.gdevice.which) {
                    SDL_CloseGamepad(pPad);
                    pPad = nullptr;
                }
            } else if (event.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN) {
                switch (event.gbutton.button) {
                case SDL_GAMEPAD_BUTTON_SOUTH:
                    presses.m_bA = true;
                    break;
                case SDL_GAMEPAD_BUTTON_EAST:
                    presses.m_bB = true;
                    break;
                case SDL_GAMEPAD_BUTTON_WEST:
                    presses.m_bX = true;
                    break;
                case SDL_GAMEPAD_BUTTON_NORTH:
                    presses.m_bY = true;
                    break;
                case SDL_GAMEPAD_BUTTON_DPAD_UP:
                    presses.m_bUp = true;
                    break;
                case SDL_GAMEPAD_BUTTON_DPAD_DOWN:
                    presses.m_bDown = true;
                    break;
#ifdef _DEBUG  // make DEBUG=yes: debug_menu.hpp
                case SDL_GAMEPAD_BUTTON_BACK:
                    debug_menu::Toggle();
                    break;
#endif
                case SDL_GAMEPAD_BUTTON_START:
                    bStartPressed = presses.m_bStart = true;
                    break;
                case SDL_GAMEPAD_BUTTON_DPAD_LEFT:
                    battleInput.m_bLeft = true;
                    break;
                case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:
                    battleInput.m_bRight = true;
                    break;
                default:
                    break;
                }
            }
        }
#ifdef _DEBUG
        debug_menu::Context debugContext{search, pBattle, iCoins, iExperience,
                                         search.m_State == SearchState::EXPLORE && pBattle == nullptr && !search.m_bRestroom && !search.m_bInRoom};
#ifdef DEBUG_MENU_TEST
        debug_menu::Script(debugContext, presses, static_cast<float>(SDL_GetTicksNS() - start) / 1e9f);
#endif
        if (debug_menu::IsOpen()) {
            stick.Read(pPad, battleInput.m_bLeft, battleInput.m_bRight, presses.m_bUp, presses.m_bDown);
            presses.m_bLeft = presses.m_bLeft || battleInput.m_bLeft;
            presses.m_bRight = presses.m_bRight || battleInput.m_bRight;
            debug_menu::Asked asked = debug_menu::Update(debugContext, presses);
            if (asked.m_bFly || (asked.m_bBackToStart && bFlying)) {
                bFlying = !bFlying;
                if (!bFlying) {
                    walker->Place(aEye);
                    walker->Eye(aEye);
                }
            }
            if (asked.m_bBackToStart) {
                flYaw = scene.m_Spawn.m_flYaw;
                flPitch = 0;
                walker->Place(scene.m_Spawn.m_aEye);
                walker->Eye(aEye);
            }
            if (asked.m_bStatistics)
                bShowStatistics = !bShowStatistics;
            if (asked.m_bSlantSamples)
                SetSlantSamples(scene, g_flSlantSamples > 2 ? 2.0f : g_flSlantSamples > 1 ? 1.0f : 4.0f);
            bChangeSamples = asked.m_bAntialiasing;
            iChangeArea = asked.m_iArea;
            presses = Presses{};  // (the game gets none of them)
            battleInput = BattleInput{};
        }
#endif
        // START: the in-game menu, where the PC lets it come up: walking with nothing else open, or with
        // something to choose in a match. Everything else stands still while it is up.
        bool bMenuClosed = false;
#ifdef _DEBUG
        bStartPressed = bStartPressed && !debug_menu::IsOpen();
#endif
#ifdef MENU_TEST
        settings::Input scripted = MenuTest(static_cast<float>(SDL_GetTicksNS() - start) / 1e9f, pBattle != nullptr, bStartPressed);
#endif
        if (menu::IsOpen()) {
            stick.Read(pPad, battleInput.m_bLeft, battleInput.m_bRight, presses.m_bUp, presses.m_bDown);
            auto trigger = [&](SDL_GamepadAxis axis, bool &bHeld) {
                bool bDown = pPad != nullptr && SDL_GetGamepadAxis(pPad, axis) > (bHeld ? 8000 : 16000), bPressed = bDown && !bHeld;
                bHeld = bDown;
                return bPressed;
            };
            settings::Input input{presses.m_bA, presses.m_bB || bStartPressed, presses.m_bUp, presses.m_bDown, battleInput.m_bLeft, battleInput.m_bRight,
                                  trigger(SDL_GAMEPAD_AXIS_LEFT_TRIGGER, bLeftTrigger), trigger(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, bRightTrigger)};
#ifdef MENU_TEST
            input = scripted;
#endif
            menu::Asked asked = menu::Update(ui, input, std::min(static_cast<float>(SDL_GetTicksNS() - last) / 1e9f, 0.1f));
#if !defined(BAR_TOUR) && !defined(SKIP_TITLE)
            // Leaving from the bar: what the menu changed (the cards looked at) is kept.
            if ((asked == menu::Asked::QUIT || asked == menu::Asked::TITLE) && pBattle == nullptr && !search.m_bRestroom) {
                save::Progress current = save::Capture(search, iCoins, iExperience, bWonOnce);
                current.m_iLives = match::Lives();
                if (!(current == stored))
                    (void)save::Store(current);
            }
#endif
            if (asked == menu::Asked::QUIT || asked == menu::Asked::TITLE)
                keepSeen();
            if (asked == menu::Asked::QUIT) {
                audio::StopMusic(0.0f);
                LeaveForDashboard();
            }
            if (asked == menu::Asked::TITLE) {  // the match or the visit goes on from the last save
                bGameOver = true;
                bRunning = false;
                audio::StopMusic(1.0f);
            }
            bMenuClosed = asked == menu::Asked::CLOSED;  // (the closing press is not the game's)
            presses = Presses{};
            battleInput = BattleInput{};
        } else if (bStartPressed) {
            bool bWalking = pBattle == nullptr && (iArea == 0 || search.m_bRestroom || search.m_bInRoom) && !bFlying && search.m_State == SearchState::EXPLORE && !search.m_FirstEvent.m_bRunning &&
                           !puke.m_bActive && !(search.m_bRestroom && flRestroomSeconds < 0.5f) && !help::Showing();
            if (bWalking || (pBattle != nullptr && search.m_State == SearchState::MATCH && BattleMenuAllowed(*pBattle))) {
                menu::Open({pBattle != nullptr ? BattleCoins(*pBattle) : iCoins, iExperience, search.m_iLevel, search.m_iRound, pBattle != nullptr ? BattleTurn(*pBattle) : 0});
                bLeftTrigger = bRightTrigger = true;
                presses = Presses{};
                battleInput = BattleInput{};
            }
        }
        const bool bPaused = menu::IsOpen() || bMenuClosed;
        if (search.m_State != SearchState::EXPLORE) {
            bChangeSamples = false;
            iChangeArea = 0;
        }
        if (bChangeSamples) {
            // The antialiasing is part of the context: make the window, context and scene again.
            FreeUi(ui);
            FreeScene(scene);
            DestroyGraphics(graphics);
            iChoice = (iChoice + 1) % 3;
            bLoaded = OpenArea(graphics, scene, iArea, iChoice, error);
            scene.m_Collision.clear();
            LoadUiPack(ui);
        }
        if (iChangeArea != 0) {
            FreeUi(ui);
            FreeScene(scene);
            walker.reset();
            iArea = (iArea + iChangeArea + AREA_COUNT) % AREA_COUNT;
            bLoaded = OpenArea(graphics, scene, iArea, iChoice, error);
            LoadUiPack(ui);
            collision = std::move(scene.m_Collision);
            walker = std::make_unique<Walker>(collision);
                    bFlying = false;
            flYaw = scene.m_Spawn.m_flYaw;
            flPitch = 0;
            walker->Place(scene.m_Spawn.m_aEye);
            walker->Eye(aEye);
            areaShown = SDL_GetTicksNS();
            last = areaShown;
        }

        Uint64 now = SDL_GetTicksNS();
        audio::FrameTook(static_cast<float>(now - last) / 1e9f);
        float flSeconds = std::min(static_cast<float>(now - last) / 1e9f, 0.1f);
        last = now;
        if (bPaused)
            flSeconds = 0;
        float flMoveX, flMoveY, flLookX, flLookY;
        ReadStick(pPad, SDL_GAMEPAD_AXIS_LEFTX, SDL_GAMEPAD_AXIS_LEFTY, flMoveX, flMoveY);
        ReadStick(pPad, SDL_GAMEPAD_AXIS_RIGHTX, SDL_GAMEPAD_AXIS_RIGHTY, flLookX, flLookY);
        battleInput.m_bA = presses.m_bA;
        battleInput.m_bB = presses.m_bB;
        battleInput.m_bX = presses.m_bX;
        battleInput.m_bY = presses.m_bY;
        stick.Read(pPad, battleInput.m_bLeft, battleInput.m_bRight, presses.m_bUp, presses.m_bDown);
        presses.m_bLeft = battleInput.m_bLeft;
        presses.m_bRight = battleInput.m_bRight;
        if (!bCanWalk || bPaused)
            flMoveX = flMoveY = flLookX = flLookY = 0;
        // Squared look response: fine aim near the centre, quick turns at full tilt.
        flYaw -= flLookX * std::fabs(flLookX) * TURN_SPEED * settings::TurnScale() * flSeconds;
        flPitch = std::clamp(flPitch - flLookY * std::fabs(flLookY) * PITCH_SPEED * settings::TurnScale() * settings::PitchSign() * flSeconds, -1.5f, 1.5f);
#ifdef SKIP_TITLE
        {
            // Test build: from the spawn, look round in fixed steps (4 s each) for captures: down at the counter, then
            // turning both ways, then behind.
            static const float VIEWS[][2] = {{0, -0.55f}, {-0.8f, -0.1f}, {-1.6f, -0.1f}, {0.8f, -0.1f}, {1.6f, -0.1f}, {3.14f, -0.1f}};
            static Uint64 s_ViewStart = now;
            int iView = static_cast<int>((now - s_ViewStart) / 4000000000ull) % 6;
            flYaw = scene.m_Spawn.m_flYaw + VIEWS[iView][0];
            flPitch = VIEWS[iView][1];
#ifdef STORY_TEST
            if (STORY_TEST == 41) {  // her face
                flYaw = scene.m_Spawn.m_flYaw;
                flPitch = 0;
            }
#endif
        }
#endif
        bool bRun = pPad != nullptr && SDL_GetGamepadButton(pPad, SDL_GAMEPAD_BUTTON_LEFT_STICK);
        float flSpeed = (bRun ? RUN_SPEED : WALK_SPEED) * settings::WalkScale() * flSeconds;
        float flForwardX = -std::sin(flYaw), flForwardZ = -std::cos(flYaw), flSideX = std::cos(flYaw), flSideZ = -std::sin(flYaw);
        float flDx = (flForwardX * -flMoveY + flSideX * flMoveX) * flSpeed, flDz = (flForwardZ * -flMoveY + flSideZ * flMoveX) * flSpeed;

#ifdef CAPTURE_TEST
        {
            static float s_flShownSeconds = 0;  // each view 3 s, counted only while its area is there
            if (CAPTURES[g_iCaptureShown].m_iArea != iArea) {
                g_bTourNextArea = true;
            } else if ((s_flShownSeconds += std::min(flSeconds, 0.1f)) > 3 && g_iCaptureShown + 1 < CAPTURE_COUNT) {
                s_flShownSeconds = 0;
                g_iCaptureShown++;
            }
            bFlying = true;
            std::copy(CAPTURES[g_iCaptureShown].m_aEye, CAPTURES[g_iCaptureShown].m_aEye + 3, aEye);
            flYaw = CAPTURES[g_iCaptureShown].m_flYaw;
            flPitch = CAPTURES[g_iCaptureShown].m_flPitch;
            flDx = flDz = 0;
        }
#elif defined(BAR_TOUR)
        // The views, then a walk from the seat: forward, left along the bar, back and round (collision on).
        float flElapsed = static_cast<float>(now - start) / 1e9f;
        constexpr int VIEWS = sizeof(TOUR) / sizeof(TOUR[0]);
        int iView = static_cast<int>(flElapsed / TOUR_SECONDS);
        static int s_iWalkStarted = 0;
        if (iView < VIEWS) {
            bFlying = true;
            std::copy(TOUR[iView].m_aEye, TOUR[iView].m_aEye + 3, aEye);
            flYaw = TOUR[iView].m_flYaw;
            flPitch = TOUR[iView].m_flPitch;
            flDx = flDz = 0;
        } else {
            if (s_iWalkStarted == 0) {
                s_iWalkStarted = 1;
                bFlying = false;
                flYaw = scene.m_Spawn.m_flYaw;
                flPitch = 0;
                walker->Place(scene.m_Spawn.m_aEye);
            }
            float t = flElapsed - VIEWS * TOUR_SECONDS;
            float flStickX = 0, flStickY = 0;
            if (t < 3) flStickY = -1;                     // forward into the table
            else if (t < 6) flStickX = -1;                // left
            else if (t < 9) flStickY = 1;                 // back
            else if (t < 14) { flStickX = 1; flYaw -= 0.3f * flSeconds; }  // right, turning
            else if (t < WALK_SECONDS) { flStickY = -1; flYaw = -1.5708f; }  // toward the corridor
            else {
                int iWanted = 1 + static_cast<int>((t - WALK_SECONDS) / AREA_SECONDS);
                if (iWanted < AREA_COUNT && iWanted != iArea)
                    g_bTourNextArea = true;
                if (iWanted < AREA_COUNT)
                    flYaw += 0.5f * flSeconds;
                flStickX = flStickY = 0;
            }
            flDx = (flForwardX * -flStickY + flSideX * flStickX) * WALK_SPEED * flSeconds;
            flDz = (flForwardZ * -flStickY + flSideZ * flStickX) * WALK_SPEED * flSeconds;
        }
#endif

#ifdef SPOT_TEST
        {
            // Test build: every soul spot holding a soul, and the camera stood before each interactable in turn (3 s
            // each), aimed at it (the trace starts 11 cm under the eye).
            static const float SPOT_VIEWS[][6] = {
                {3.05f, 1.86f, -0.35f, 3.05f, 1.79f, -1.12f},   // books
                {-2.84f, 1.86f, -0.2f, -2.84f, 2.0f, -1.0f},    // gramophone
                {-2.6f, 1.86f, -0.1f, -2.83f, 0.9f, -0.8f},     // chest
                {-0.08f, 1.86f, 0.4f, -0.08f, 2.3f, 1.2f},      // mirror
                {-2.6f, 1.86f, 0.45f, -2.6f, 2.16f, 1.2f},      // painting right
                {3.47f, 1.86f, 0.45f, 3.47f, 1.64f, 1.2f},      // painting left
                {2.4f, 1.86f, -3.0f, 2.75f, 1.9f, -4.0f},       // armour
                {0.0f, 1.86f, -3.0f, 0.0f, 2.1f, -4.0f},        // the shelf's bottle
                {0.05f, 1.86f, -0.3f, 0.07f, 1.5f, -1.4f},      // stool (the counter before it)
                {-1.6f, 1.86f, -1.9f, -2.2f, 1.2f, -2.9f},      // back room door
                {1.0f, 1.86f, -0.3f, 3.05f, 1.6f, -1.12f},      // the books from afar: the focus gone, the fade
                {3.8f, 1.86f, -2.2f, 3.2f, 1.75f, -1.4f},       // the books through the wall by the armour: no glow, no prompt
            };
            constexpr int SPOT_VIEW_COUNT = sizeof(SPOT_VIEWS) / sizeof(SPOT_VIEWS[0]);
#ifdef SPOT_SHORT
            static const int SHORT[] = {6, 1, 4, 5, 3, 0, 11};  // armour, gramophone, right and left painting, mirror, books, books through the wall
#endif
            static Uint64 s_SpotStart = now;
            static bool s_bPlaced = false;
            if (!s_bPlaced) {
                for (int i = 0; i < 3; i++)
                    PlaceSouls(search, 1u + static_cast<uint32_t>(i));
                for (SpotSoul &soul : search.m_aSpotSouls)
                    soul.m_bThere = true;
                search.m_aSpotSouls[0].m_bThere = search.m_aSpotSouls[1].m_bThere = search.m_aSpotSouls[SPOT_COUNT - 1].m_bThere = false;
                for (int i = 0; i < SPOT_COUNT; i++)
                    search.m_aSpotSouls[i].m_u8Kind = static_cast<uint8_t>(1 + i % 4);
#ifdef SOUL_TEST
                // The unique and the "more likely" souls instead (spot 6's, swallowed at 12 s, its drink and card).
                for (int i = 0; i < SPOT_COUNT; i++)
                    search.m_aSpotSouls[i].m_u8Kind = static_cast<uint8_t>(souls::FIRST_NEW + (i * 9 + SOUL_TEST) % (souls::Count() - souls::FIRST_NEW));
#ifdef SOUL_KIND
                search.m_aSpotSouls[6].m_u8Kind = SOUL_KIND;  // the left painting's (SPOTS: gramophone 2, chest, mirror, right painting, left painting 6)
                // The souls it follows in its series owned (a rank-up with its unlock), as the pending list holds some.
                for (int iId = souls::Get(SOUL_KIND).m_u8Requires; iId > 0; iId = souls::Get(iId).m_u8Requires)
                    souls::Owned().m_Acquired[static_cast<size_t>(iId)] = 1;
                if (souls::Get(SOUL_KIND).m_Kind == souls::Kind::NEXT_ROUND && souls::Capacity(match::PlayerLevel()) >= 3) {
                    souls::Swallow(souls::BLESSED);  // two others waiting: the list shows three
                    souls::Swallow(souls::MISER);
                }
#else
                search.m_aSpotSouls[5].m_u8Kind = 33;
#endif
#endif
#ifdef SOUL_COINS
                iCoins = SOUL_COINS;  // too few for the price: the Swallow hand dimmed
#endif
                search.m_aTipKnown[0] = true;  // a note to open
                s_bPlaced = true;
            }
            // The first 8 s at the books: the notes opened, the focus moved round, the first note opened and closed.
            float t = static_cast<float>(now - s_SpotStart) / 1e9f;
            static float s_flLastT = 0;
            auto at = [&](float flWhen) { return s_flLastT < flWhen && t >= flWhen; };
            // Then 8 to 25 s at spot 6's soul: taken up and turned down, taken up again and swallowed.
            // (A: up, its line whole, the choices; left, A: turned down. A, A, A, A: swallowed; A, A: its line, the drink.)
            presses.m_bA = presses.m_bA || at(1.0f) || at(4.0f) || at(9.0f) || at(10.0f) || at(10.5f) || at(12.0f) || at(14.5f) || at(15.5f) ||
                        at(16.0f) || at(17.5f) || at(19.5f) || at(20.0f);
            presses.m_bLeft = presses.m_bLeft || at(11.5f);
            // The result screen: A closes a card's help dialog, right moves the focus, A opens the help again, B closes it, down
            // goes to OK, B closes the screen (the status screen: A moves to OK, up and left to an icon).
            // The soul's last line, after the prayer's film (its length is the film's): A every 2 s until it drinks.
            static float s_flLineWait = 0;
            s_flLineWait = search.m_State == SearchState::SOUL && search.m_Offer.m_Step == OfferStep::LAST_LINE && !search.m_Offer.m_bPraying ? s_flLineWait + flSeconds : 0;
            if (s_flLineWait >= 2.0f) {
                presses.m_bA = true;
                s_flLineWait = 0;
            }
            // (After the prayer's film: the times are from the screen's opening.)
            static float s_flResultT = 0, s_flResultLast = 0;
            s_flResultT = soulresult::Active() ? s_flResultT + flSeconds : 0;
            auto onResult = [&](float flWhen) { return s_flResultLast < flWhen && s_flResultT >= flWhen; };
            presses.m_bA = presses.m_bA || onResult(3.0f) || onResult(7.0f);
            presses.m_bRight = presses.m_bRight || onResult(5.0f);
            presses.m_bUp = presses.m_bUp || onResult(6.0f);
            presses.m_bLeft = presses.m_bLeft || onResult(6.5f);
            presses.m_bDown = presses.m_bDown || onResult(10.0f);
            presses.m_bB = presses.m_bB || onResult(9.0f) || onResult(14.0f);
            s_flResultLast = s_flResultT;
            presses.m_bRight = presses.m_bRight || at(2.0f);
            presses.m_bDown = presses.m_bDown || at(2.5f);
            presses.m_bUp = presses.m_bUp || at(3.0f);
            presses.m_bLeft = presses.m_bLeft || at(3.5f);
            presses.m_bB = presses.m_bB || at(6.0f) || at(6.8f);
            s_flLastT = t;
#ifdef SPOT_SHORT
            presses = {};
            const float *v = SPOT_VIEWS[SHORT[static_cast<size_t>(t / 3) % std::size(SHORT)]];
#else
            const float *v = t < 8 ? SPOT_VIEWS[0] : t < 25 ? SPOT_VIEWS[5] : SPOT_VIEWS[static_cast<int>((t - 25) / 3) % SPOT_VIEW_COUNT];
#endif
            float flEx = v[0], flEy = v[1], flEz = v[2], flDx0 = v[3] - flEx, flDy0 = v[4] - (flEy - 0.11f), flDz0 = v[5] - flEz;
            flYaw = std::atan2(-flDx0, -flDz0);
            flPitch = std::atan2(flDy0, std::sqrt(flDx0 * flDx0 + flDz0 * flDz0));
            const float aStand[3] = {flEx, flEy, flEz};
            walker->Place(aStand);
            flDx = flDz = 0;
        }
#endif
#ifdef SPEED_TEST
        presses = Presses{};
        battleInput = BattleInput{};
        speedtest::Pass(flSeconds);
        if (speedtest::Leaves()) {
            audio::Stop();  // (writes the log)
            LeaveForDashboard();
        }
        if (speedtest::Begins() && speedtest::ChangesScene()) {
            const speedtest::Step &step = speedtest::Current();
            FreeBattle(pBattle);
            pBattle = nullptr;
            barFor(false);
            help::SetSeen(help::Kind::ROUND, true);
            help::SetSeen(help::Kind::LEVEL, true);
            bWonOnce = true;
            search.m_iLevel = step.m_iLevel;
            search.m_iRound = 2;
            search.m_iWins = 1;
            match::SetLevel(step.m_iLevel);
            search.m_u32SoulDraws = 0;
            PlaceSouls(search, 1);  // (the same ones every time)
            ResumeSearch(search, step.m_pView != nullptr);
            iFemmeWanted = -1;
        }
        if (!speedtest::Over() && speedtest::Current().m_pView != nullptr) {
            flYaw = speedtest::Yaw();
            flPitch = speedtest::Current().m_pView->m_flPitch;
            walker->Place(speedtest::Current().m_pView->m_aEye);
            flDx = flDz = 0;
        }
#endif
#ifdef KEY_TEST
        {
            // Test build: the third win at once, then A every 1.6 s with the camera at the mirror,
            // then the item's stand, then the stool.
            struct View {
                float m_aEye[3], m_aAt[3];
            };
            static const View MIRROR = {{-0.08f, 1.86f, 0.20f}, {-0.08f, 2.30f, 1.20f}};
#ifdef STORY_TEST
            static const View TABLE = {{0.0f, 1.86f, 0.60f}, {0.0f, 1.50f, -1.40f}};  // all three stands
#else
            static const View TABLE = {{-1.04f, 1.86f, -0.50f}, {-1.04f, 1.53f, -1.29f}};
#endif
            static const View STOOL = {{0.07f, 1.86f, -0.55f}, {0.07f, 1.45f, -1.40f}};
            static Uint64 s_TestStart = now;
            static bool s_bStarted = false, s_bTableDone = false;
            static float s_flPress = 0;
            float t = static_cast<float>(now - s_TestStart) / 1e9f;
            if (!s_bStarted && t > 1.0f) {
                s_bStarted = true;
                search.m_iWins = 2;
#ifdef STORY_TEST
                search.m_iLevel = 2;  // level 2's third win: CS_Search_GetKey_Gold
                search.m_bHasKey = search.m_bHasGold = search.m_bHasFragment = true;
                match::SetLevel(2);
#endif
                EndMatch(search, false);
            }
            if (search.m_State == SearchState::KEY && search.m_Key.m_bFromTable)
                s_bTableDone = true;
            static float s_flDwell = 0;  // a few seconds looking at the table's key before A
            s_flDwell = search.m_State == SearchState::EXPLORE && (search.m_bHasKey || search.m_bHasGold) && !s_bTableDone ? s_flDwell + flSeconds : 0;
            s_flPress += flSeconds;
            if (s_flPress > 1.6f && s_bStarted && (s_flDwell == 0 || s_flDwell > 4.0f)) {
                s_flPress = 0;
                presses.m_bA = true;
            }
            const View &v = !(search.m_bHasKey || search.m_bHasGold) ? MIRROR : !s_bTableDone ? TABLE : STOOL;
            float flDx0 = v.m_aAt[0] - v.m_aEye[0], flDy0 = v.m_aAt[1] - (v.m_aEye[1] - 0.11f), flDz0 = v.m_aAt[2] - v.m_aEye[2];
            flYaw = std::atan2(-flDx0, -flDz0);
            flPitch = std::atan2(flDy0, std::sqrt(flDx0 * flDx0 + flDz0 * flDz0));
            if (search.m_State == SearchState::EXPLORE || search.m_State == SearchState::STANDING || search.m_State == SearchState::KEY)
                walker->Place(v.m_aEye);
            flDx = flDz = 0;
        }
#endif
#if defined(STORY_TEST) && STORY_TEST > 1
        {
            // Test build: a step of the story at once (the Makefile says which), then A every 1.8 s (story.cpp).
            static Uint64 s_TestStart = now;
            static bool s_bStarted = false;
            if (search.m_bInRoom && search.m_State == SearchState::EXPLORE) {
                // In the back room: 3 s at the start, a look round, then the painting, then the door.
                static float s_flInRoom = 0;
                s_flInRoom += flSeconds;
                constexpr float PAINTING[2][3] = {{-6.70f, 1.86f, -3.73f}, {-7.77f, 1.89f, -4.33f}}, EXIT[2][3] = {{-3.90f, 1.86f, -3.95f}, {-2.79f, 1.30f, -3.32f}};
                if (s_flInRoom > 3 && s_flInRoom < 10) {
                    flYaw += flSeconds * 6.2832f / 7;
                } else if (s_flInRoom >= 10) {
                    const auto &view = (search.m_u8Paintings & 1) == 0 && std::strlen(STORY_PICKS) < 2 ? PAINTING : EXIT;  // STORY_PICKS=20: the door at once
                    walker->Place(view[0]);
                    const float flVx = view[1][0] - view[0][0], flVy = view[1][1] - (view[0][1] - 0.11f), flVz = view[1][2] - view[0][2];
                    flYaw = std::atan2(-flVx, -flVz);
                    flPitch = std::atan2(flVy, std::sqrt(flVx * flVx + flVz * flVz));
                    static float s_flPress = 0;
                    if ((s_flPress += flSeconds) > 3.0f) {
                        s_flPress = 0;
                        presses.m_bA = true;
                    }
                }
                flDx = flDz = 0;
            }
            if (!s_bStarted && static_cast<float>(now - s_TestStart) / 1e9f > 2.0f && search.m_State == SearchState::EXPLORE) {
                s_bStarted = true;
                int n = STORY_TEST;
                if (n >= 30) {
                    // The Makefile lists what each STORY_TEST number runs.
                    search.m_iLevel = 3;
                    match::SetLevel(3);
                    if (n == 30) {
                        if (!lose::RunFall(graphics.m_pWindow, pPad))
                            bRunning = false;
                        story::Begin(search, story::Scene::TRIP);
                        last = SDL_GetTicksNS();
                    } else if (n == 31)
                        story::Begin(search, story::Scene::SELF_POLLUTION);
                    else if (n == 33) {
                        search.m_bFamInRoom = true;
                        story::Begin(search, story::Scene::ROOM_DOOR);
                    } else if (n == 34) {
                        search.m_u8Paintings = 1;
                        story::Begin(search, story::Scene::PAINTING, 1);
                    } else if (n == 35) {
                        search.m_u8Paintings = 3;
                        story::Begin(search, story::Scene::PAINTING, 2);
                    } else if (n == 39) {
                        search.m_bFamInRoom = true;
                        search.m_u8Nights = 2;
                        story::Begin(search, story::Scene::ROOM_DOOR);
                    } else if (n == 40) {
                        search.m_bFamInRoom = true;
                        search.m_u8Nights = 1;
                        search.m_Plot.m_AreaAsked = ROOM_AREA;
                    } else if (n == 41) {
#ifdef RULE_LEVEL
                        search.m_iLevel = RULE_LEVEL;
#else
                        search.m_iLevel = 4;  // standing in the bar at level 4: her other standing picture
#endif
                        match::SetLevel(search.m_iLevel);
                    } else if (n == 37)
                        story::Begin(search, story::Scene::CHALLENGE_EPILOGUE);
                    else
                        story::Begin(search, story::Scene::CHALLENGE_END);
                } else if (n >= 10) {
                    search.m_Plot.m_Outcome = story::Outcome::ENDING;  // the ending screen
                    search.m_Plot.m_iEnding = n - 9;
                    search.m_State = SearchState::STORY;
                } else if (n == 2) {
                    story::StartLevel(search, 3);
                } else if (n == 8) {
                    search.m_iLevel = 2;
                    match::SetLevel(2);
                    search.m_bHasKey = search.m_bHasGold = true;
                    story::Begin(search, story::Scene::GOLD_STOOL);
                } else if (n == 6) {
                    search.m_iLevel = 4;
                    match::SetLevel(4);
                    story::Begin(search, story::Scene::LEVEL4_WON);
                } else if (n == 7) {
                    search.m_iLevel = 3;
                    match::SetLevel(3);
                    story::Begin(search, story::Scene::LEVEL3_WON);
                } else {
                    search.m_iLevel = 3;
                    match::SetLevel(3);
                    search.m_bHasKey = search.m_bHasGold = true;
                    search.m_bHasFragment = n == 4;
                    search.m_bHasEscape = n == 9;  // END03 wants the three DA_Soul_Unique_Ice
                    if (n == 5)
                        search.m_u32Endings = 1u << 3;  // END02 reached before
                    story::Begin(search, story::Scene::TALK_120);
                }
            }
        }
#endif
#ifdef RABBIT_TEST
        {
            // Test build: the armour's stool rabbit (A at 1.5 s; its note closed at 7 s), the notes with Memo000 in them
            // (9 to 12.5 s), a coin rabbit on the bar table (A at 14 s), the entrance's and DoorToBar's messages
            // (17 and 20 s), then each rabbit spot for 3 s.
            struct View {
                float m_aEye[3], m_aAt[3];
            };
            static const View VIEWS[] = {
                {{3.48f, 1.86f, -3.35f}, {3.48f, 1.03f, -4.18f}},   // ArmorStool
                {{3.05f, 1.86f, -0.35f}, {3.05f, 1.79f, -1.12f}},   // the books
                {{-0.6f, 1.86f, -0.75f}, {-1.35f, 1.46f, -1.28f}},  // BarTable
                {{6.4f, 1.86f, -1.0f}, {7.4f, 1.6f, -1.2f}},        // the entrance
                {{-3.7f, 1.86f, 0.3f}, {-4.6f, 1.6f, 0.2f}},        // DoorToBar
            };
            static const View RABBIT_VIEWS[] = {
                {{-0.6f, 1.86f, -0.75f}, {-1.35f, 1.46f, -1.28f}}, {{-2.6f, 1.86f, -0.4f}, {-2.98f, 0.45f, -1.36f}},
                {{-1.6f, 1.86f, -1.9f}, {-2.50f, 0.26f, -2.45f}},  {{2.0f, 1.86f, -1.6f}, {1.20f, 0.26f, -2.15f}},
                {{4.2f, 1.86f, -3.6f}, {4.69f, 1.32f, -4.49f}},    {{3.48f, 1.86f, -3.35f}, {3.48f, 1.03f, -4.18f}},
            };
            static Uint64 s_TestStart = now;
            static bool s_bPlaced = false;
            if (!s_bPlaced) {
                PlaceRabbit(search, 1);  // Memo000 not found: the armour's stool, with it
                s_bPlaced = true;
            }
            float t = static_cast<float>(now - s_TestStart) / 1e9f;
            static float s_flLastT = 0;
            auto at = [&](float flWhen) { return s_flLastT < flWhen && t >= flWhen; };
            presses.m_bA = presses.m_bA || at(1.5f) || at(7.0f) || at(9.5f) || at(10.5f) || at(14.0f);
            presses.m_bB = presses.m_bB || at(11.5f) || at(12.0f);
            if (at(12.5f))
                PlaceRabbit(search, 1, 0);  // a coin rabbit on the bar table
            const View *v = t < 9 ? &VIEWS[0] : t < 12.5f ? &VIEWS[1] : t < 17 ? &VIEWS[2] : t < 20 ? &VIEWS[3] : t < 23 ? &VIEWS[4] : nullptr;
            if (v == nullptr) {
                int i = static_cast<int>((t - 23) / 3) % 6;
                if (at(23 + 3.0f * static_cast<float>(i)) || search.m_Rabbit.m_Spot != i || search.m_Rabbit.m_bFound)
                    PlaceRabbit(search, 1, i);
                v = &RABBIT_VIEWS[i];
            }
            s_flLastT = t;
            float flDx0 = v->m_aAt[0] - v->m_aEye[0], flDy0 = v->m_aAt[1] - (v->m_aEye[1] - 0.11f), flDz0 = v->m_aAt[2] - v->m_aEye[2];
            flYaw = std::atan2(-flDx0, -flDz0);
            flPitch = std::atan2(flDy0, std::sqrt(flDx0 * flDx0 + flDz0 * flDz0));
            walker->Place(v->m_aEye);
            flDx = flDz = 0;
        }
#endif
        if (bFlying) {
            float flRise = 0;
            if (pPad != nullptr)
                flRise = (SDL_GetGamepadAxis(pPad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) - SDL_GetGamepadAxis(pPad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)) / 32767.0f;
            float flFx = flForwardX * std::cos(flPitch), flFz = flForwardZ * std::cos(flPitch);
            aEye[0] += (flFx * -flMoveY + flSideX * flMoveX) * flSpeed;
            aEye[1] += (std::sin(flPitch) * -flMoveY + flRise) * flSpeed;
            aEye[2] += (flFz * -flMoveY + flSideZ * flMoveX) * flSpeed;
        } else {
            walker->Move(flDx, flDz, flSeconds);
            if (walker->FeetHeight() < scene.m_Spawn.m_aEye[1] - 20.0f)  // walked off the edge of the area: back to its start
                walker->Place(scene.m_Spawn.m_aEye);
            walker->Eye(aEye);
        }
        if (bPaused) {
            // (the in-game menu: the bar or the match as it was)
            if (pBattle != nullptr)
                BattleCamera(*pBattle, aEye, flYaw, flPitch);
            else if (search.m_bRestroom)
                aEye[1] -= lose::RESTROOM_EYE_DROP;
        } else if (iArea == 0 && !bFlying && (search.m_State == SearchState::MATCH || search.m_State == SearchState::BAR_DRINK)) {
            // The drinking match, or One Drink, One Chat's drink: it has the camera and the buttons until it ends.
            bCanWalk = false;
            if (pBattle == nullptr) {
                glFinish();
                FreeBarTalk(ui);  // (Femme has her own pictures in a match)
                FreeBarStanding(ui);
                iFemmeWanted = 0;
                int iRound = search.m_iLevel == match::CHALLENGE ? search.m_iRound - 1 : std::clamp(search.m_iRound - 1, 0, 2);
#ifdef SPEED_TEST
                const uint32_t u32Seed = 1;  // the same match every time
#else
                const uint32_t u32Seed = static_cast<uint32_t>(now);
#endif
                match::SetAstaquilaDrink(search.m_bHasFragment);
                if (search.m_State == SearchState::BAR_DRINK) {
                    pBattle = StartBarDrink(ui, events, iRound, iCoins, u32Seed);
                } else {
                    StartLoading(graphics);
                    barFor(true);
                    pBattle = StartBattle(ui, events, iRound, iCoins, !bWonOnce, u32Seed, search.m_bHeadStart);
                    EndLoading();
                    if (pBattle != nullptr)
                    {
                        SetLastWin(*pBattle, search.m_iLevel >= 4 && FinalMatch(search));
#ifdef LAST_TEST
                        search.m_iLevel = match::Level();
                        search.m_iWins = 2;
#endif
                        SetStoryWin(*pBattle, FinalMatch(search), search.m_bHasFragment);
                    }
#ifdef OPEN_TEST
                    search.m_bLevelOpening = true;
#endif
                    if (pBattle != nullptr && search.m_bLevelOpening)
                        SetOpening(*pBattle, match::Level());
                    search.m_bLevelOpening = false;
                    search.m_bHeadStart = false;
                    souls::Owned().m_iPendingCount = 0;  // a next-round soul's effect is for the one round
                }
                last = SDL_GetTicksNS();
                if (pBattle == nullptr) {  // its files are missing: back to the bar
                    barFor(false);
                    walker->Place(STOOL_EYE);
                    if (search.m_State == SearchState::BAR_DRINK)
                        StartBarTalk(search, static_cast<uint32_t>(now));
                    else
                        EndMatch(search, false);
                }
            }
            if (pBattle != nullptr) {
                BattleEnd end = UpdateBattle(*pBattle, battleInput, flSeconds);
                BattleCamera(*pBattle, aEye, flYaw, flPitch);
#ifdef SPEED_TEST
                if (end != BattleEnd::GOING_ON) {  // over early: the next step clears it away
                    speedtest::EndStep();
                    end = BattleEnd::GOING_ON;
                }
                if (speedtest::WantsPasses())
                    look::Measure();
#endif
                if (end != BattleEnd::GOING_ON) {
                    iCoins = BattleCoins(*pBattle);
                    int iDrunk = BattleDrunk(*pBattle);
                    bool bOverkill = BattleLostOverkill(*pBattle), bKiss = BattleKissWin(*pBattle), bRetreats = BattleFemmeRetreats(*pBattle);
#ifdef SAVE_TEST
                    iDrunk = std::max(iDrunk, 40);  // the match is won at once: enough for LEVEL 2, to see it kept
#endif
                    FreeBattle(pBattle);
                    pBattle = nullptr;
                    if (end == BattleEnd::WON || end == BattleEnd::SELF_POLLUTION) {
                        StartLoading(graphics);
                        barFor(false);
                        EndLoading();
                    }
                    if (end == BattleEnd::BAR_DONE) {
                        StartBarTalk(search, static_cast<uint32_t>(now));
                    } else if (end == BattleEnd::WON) {
                        walker->Place(STOOL_EYE);
                        walker->Eye(aEye);
                        flYaw = 0;
                        flPitch = 0;
                        bool bFinalWin = FinalMatch(search);
                        if (bFinalWin) {
                            iLateDrunk = iDrunk;  // (level 3's scene comes before the growth screen; level 4's never goes back to it)
                        } else {
                            if (!RunGrowth(graphics.m_pWindow, ui, pPad, events, iExperience, iDrunk, true))  // @ShowLevelUp
                                bRunning = false;
                            int iOldLevel = match::PlayerLevel();
                            iExperience = std::min(iExperience + iDrunk, match::MaxExperience());
                            match::SetPlayerLevel(match::LevelAt(iExperience));
                            match::GainLivesForLevel(iOldLevel);  // a level gained gives its extra candles (0x144e054d0)
                        }
                        // The third win of level 3 and of level 4 have their own scenes (CS_EVENT_110_00, CS_EVENT_230_00).
                        // (CS_EVENT_GoddessFragment_00 follows the first of them without a second vomit.)
                        if (bWonOnce && bKiss)
                            search.m_bHasFragment = true;  // (battle.cpp's Spits)
                        search.m_bFamInRoom = bRetreats;  // (SetFamInRoom: false since the match's start; the scenes below say her line then)
                        if (bFinalWin)
                            story::Begin(search, search.m_iLevel == 3   ? story::Scene::LEVEL3_WON
                                                 : search.m_iLevel == 4 ? story::Scene::LEVEL4_WON
                                                                     : story::Scene::CHALLENGE_END);
                        else
                            EndMatch(search, !bWonOnce);
                        bWonOnce = true;
                    } else if (end == BattleEnd::SELF_POLLUTION) {
                        // TrickOveruse: CS_EVENT_END06_00, then its ending (retry: the match again).
                        walker->Place(STOOL_EYE);
                        walker->Eye(aEye);
                        flYaw = 0;
                        flPitch = 0;
                        story::Begin(search, story::Scene::SELF_POLLUTION);
                    } else if (end == BattleEnd::LOST_LIFE) {
                        // CS_Battle_Lose is done (black): a life is gone. CS_Search_StartFromLose: LS_PukePlayer, then the
                        // growth screen, then the walk to its door (the way on is below).
                        puke.m_iLivesBefore = match::Lives();
                        puke.m_iDrunk = iDrunk;
                        puke.m_bOverkill = bOverkill;
                        match::SetLives(puke.m_iLivesBefore - 1);
                        audio::StopMusic(0.0f);
                        glFinish();
                        freeArea();
                        loadArea(lose::RESTROOM_AREA);
                        events.Load("candles", candles);
                        events.Load("candleout", candleOut);
                        StartRestroom(search);
                        walker->Place(scene.m_Spawn.m_aEye);
                        walker->Eye(aEye);
                        flYaw = scene.m_Spawn.m_flYaw;
                        flPitch = 0;
                        puke.m_bActive = true;
                        puke.m_flT = 0;
                    } else {
                        // CS_EVENT_020_00's comic, its ending, the growth screen (a lost match's drinks count too), the title.
                        // (SetupChallengeGameOver: a lost challenge is made afresh before the growth screen, which shows LEVEL 1; its Continue is round 1.)
                        if (bInChallenge) {
                            iExperience = iDrunk = 0;
                            match::SetPlayerLevel(1);
                        }
                        bool bRetry = false;
                        if (RunComic(graphics.m_pWindow, ui, pPad, events, ComicScene::DEATH) == ComicResult::QUIT ||
                            RunComic(graphics.m_pWindow, ui, pPad, events, ComicScene::BAD_END) == ComicResult::QUIT ||
                            !RunGrowth(graphics.m_pWindow, ui, pPad, events, iExperience, iDrunk, false, &bRetry, "SYS_05BTN_END_020"))
                            bRunning = false;
                        else
                            bGameOver = true;
#ifdef DEATH_LEVEL
                        bRetry = true;
#endif
                        iRetryAfter = !bRetry ? 0 : bInChallenge ? 2 : 1;  // END_000: RetryFromSearchOnRetry
                        iExperience = std::min(iExperience + iDrunk, match::MaxExperience());
#if !defined(BAR_TOUR) && !defined(SKIP_TITLE)
                        // The rest of the save stays as it was before the match.
                        if (bInChallenge)
                            stored = save::NewChallenge(stored);
                        stored.m_iExperience = iExperience;
                        stored.m_iLives = -1;  // (a retry has them full again)
                        stored.m_bSeenFirstPlay = help::Seen(help::Kind::ROUND);
                        stored.m_bSeenLevel = help::Seen(help::Kind::LEVEL);
                        stored.m_iTutorial = tutorial::State();
                        (void)save::Store(stored);
#endif
                        audio::StopMusic(1.0f);
                        bRunning = false;
                    }
                    last = SDL_GetTicksNS();
                }
            }
        } else if (search.m_bRestroom && puke.m_bActive) {
            // LS_PukePlayer: the camera, fade and sounds of the sequence (UpdateSearch and the walker wait).
            bCanWalk = false;
            float flBefore = puke.m_flT;
            puke.m_flT = std::min(puke.m_flT + flSeconds, lose::PUKE_SECONDS);
            lose::PukeSounds(flBefore, puke.m_flT);
            lose::PukeView view = lose::PukeAt(puke.m_flT);
            for (int i = 0; i < 3; i++)
                aEye[i] = view.m_aEye[i];
            flYaw = view.m_flYaw;
            flPitch = view.m_flPitch;
            if (puke.m_flT >= lose::PUKE_SECONDS) {
                // @ShowLevelUp (the screen is black): the growth screen, as after a win, with the drinks of the lost match.
                puke.m_bActive = false;
                int iOldLevel = match::PlayerLevel();
                if (!RunGrowth(graphics.m_pWindow, ui, pPad, events, iExperience, puke.m_iDrunk, true))
                    bRunning = false;
                iExperience = std::min(iExperience + puke.m_iDrunk, match::MaxExperience());
                match::SetPlayerLevel(match::LevelAt(iExperience));
                match::GainLivesForLevel(iOldLevel);
                walker->Place(scene.m_Spawn.m_aEye);
                walker->Eye(aEye);
                flYaw = scene.m_Spawn.m_flYaw;
                flPitch = 0;
                flRestroomSeconds = 0;
                bCanWalk = true;
                flFov = WalkingFov();
                search.m_flSeconds = 0;
                audio::PlayMusic("bgm160", 1.0f, 1.0f);  // the lost search's song (LoseSearchBGM)
#if !defined(BAR_TOUR) && !defined(SKIP_TITLE)
                // The loss is kept: a save made from here goes on at the stool with the life gone (the PC resumes in the search after the loss).
                save::Progress current = save::Capture(search, iCoins, iExperience, bWonOnce);
                current.m_iLives = match::Lives();
                (void)save::Store(current);
                stored = current;
#endif
                last = SDL_GetTicksNS();
            }
        } else if ((iArea == 0 || search.m_bRestroom || search.m_bInRoom) && !bFlying) {
            bool bStandUp = false;
            if (search.m_bRestroom) {
                flRestroomSeconds += flSeconds;
                aEye[1] -= lose::RESTROOM_EYE_DROP;  // (UpdateSearch's trace starts from the lowered eye)
#ifdef LIVES_TEST
                if (flRestroomSeconds < 3.5f)
                    flYaw = std::atan2(-1.2f, 0.95f);  // looking at the candles (to the right of the spawn)
                if (flRestroomSeconds > 4 && flRestroomSeconds < 4.2f) {
                    // Unattended: stand a step from the door, then UpdateSearch turns to it and uses it.
#ifdef MIRROR_TEST
                    const float aMirrorStand[3] = {-14.95f, -4.0f, -5.2f};  // a step from the mirror
                    walker->Place(aMirrorStand);
#else
                    walker->Place(lose::DOOR_STAND);
#endif
                    walker->Eye(aEye);
                    aEye[1] -= lose::RESTROOM_EYE_DROP;
                }
#endif
            }
            presses.m_bMoving = std::fabs(flMoveX) > 0.2f || std::fabs(flMoveY) > 0.2f;
            search.m_iCoins = iCoins;
#ifdef HELP_TEST
            static float s_flHelpPress = -1;
#ifndef HELP_TEST_BAR
            if (s_flHelpPress < 0) {
                (void)RunGrowth(graphics.m_pWindow, ui, pPad, events, 20, 50, true);
                last = SDL_GetTicksNS();
            }
#endif
            s_flHelpPress = std::max(s_flHelpPress, 0.0f) + flSeconds;
            if (search.m_State == SearchState::EXPLORE) {
                aEye[0] = 0, aEye[1] = 1.86f, aEye[2] = -0.6f, flYaw = 0, flPitch = -0.3f;
            }
            if (s_flHelpPress > 2.5f) {
                s_flHelpPress = 0;
                if (search.m_State != SearchState::CHOICES)
                    presses.m_bA = true;
                else if (!OnBarDrinkChoice(search))
                    presses.m_bDown = true;
                else
                    presses.m_bY = true;  // opens the note, and the next one closes it
            }
#endif
            if (pBattle == nullptr && help::Showing()) {  // the stool's "?"; the bar waits
                help::Update(presses.m_bA, presses.m_bB || presses.m_bY, flSeconds);
                presses = Presses{};
            } else if (pBattle == nullptr && presses.m_bY && OnBarDrinkChoice(search)) {
                help::Open(help::Kind::BAR_DRINK, ui, events);
                presses = Presses{};
            }
            if (pBattle == nullptr && iArea == 0 && !search.m_bRestroom && bWonOnce && !help::Showing() && search.m_State == SearchState::EXPLORE &&
                search.m_flSeconds > 3 && search.m_Spoken.m_pszKey == nullptr && tutorial::MatchSeen()) {
                if (!tutorial::Show(tutorial::Tip::WIN, ui, events) && !tutorial::Due(tutorial::Tip::WIN))
                    tutorial::Show(tutorial::Tip::DONE, ui, events);
            }
            bCanWalk = UpdateSearch(search, presses, flSeconds, *walker, aEye, flYaw, flPitch, bStandUp);
            walker->Post(FEMME_POST[0], FEMME_POST[1], iArea == 0 && !search.m_bRestroom && !search.m_bFamInRoom ? FEMME_POST[2] : 0);
            if (pBattle == nullptr && help::Showing())
                bCanWalk = false;
            iCoins = search.m_iCoins;
            if (search.m_Plot.m_AreaAsked) {
                // CS_EVENT_090_00's end in the back room (UE (-320, -355, 92), pitch -15, yaw 180); CS_Search_FamRoomExit: the bar again.
                constexpr float ROOM_EYE[3] = {-3.20f, 1.86f, -3.55f};
                glFinish();
                freeArea();
                search.m_bInRoom = search.m_Plot.m_AreaAsked == ROOM_AREA;
                loadArea(*search.m_Plot.m_AreaAsked);
                walker->Place(search.m_bInRoom ? ROOM_EYE : STOOL_EYE);
                walker->Eye(aEye);
                flYaw = search.m_bInRoom ? 1.5708f : 0;
                flPitch = search.m_bInRoom ? -0.2618f : 0;
                search.m_Look.m_Spot.reset();
                search.m_Look.m_LastSpot.reset();
                search.m_Plot.m_AreaAsked.reset();
                last = SDL_GetTicksNS();
            }
            if (search.m_bRestroom && search.m_State == SearchState::LOSE_DOOR && search.m_flSeconds >= 0.5f &&
                TripRoll(puke.m_bOverkill, story::Achieved(search, 5))) {
                // CS_Search_DoorToBar's TripDeath, after an overkill loss.
                glFinish();
                freeArea();
                if (!lose::RunFall(graphics.m_pWindow, pPad))
                    bRunning = false;
                loadArea(0);
                walker->Place(STOOL_EYE);
                walker->Eye(aEye);
                flYaw = 0;
                flPitch = 0;
                search.m_bRestroom = false;
                story::Begin(search, story::Scene::TRIP);
                last = SDL_GetTicksNS();
            } else if (search.m_bRestroom && search.m_State == SearchState::LOSE_DOOR && search.m_flSeconds >= 0.5f) {
                // CS_Search_DoorToBar: its movie, then the bar (the match's drinking begins again after her lines).
                glFinish();
                freeArea();
                if (!lose::RunStairs(graphics.m_pWindow, pPad, search.m_iLevel == 2 ? "bgm080" : "bgm070"))
                    bRunning = false;
                loadArea(0);
                walker->Place(STOOL_EYE);
                walker->Eye(aEye);
                flYaw = 0;
                flPitch = 0;
                StartReturnTalk(search, match::Lives());
                last = SDL_GetTicksNS();
            }
            if (search.m_Notes.m_bPicturesWanted != search.m_Notes.m_bPicturesLoaded) {  // the notes' pictures, read when the list opens
                if (search.m_Notes.m_bPicturesWanted) {
                    events.Load("notesbg", search.m_Notes.m_Board);
                    events.Load("noteshead", search.m_Notes.m_Heading);
                    events.Load("frame", search.m_Notes.m_Frame);
                } else {
                    glFinish();
                    for (EventPicture *pPicture : {&search.m_Notes.m_Board, &search.m_Notes.m_Heading, &search.m_Notes.m_Frame})
                        EventPack::Free(*pPicture);
                }
                search.m_Notes.m_bPicturesLoaded = search.m_Notes.m_bPicturesWanted;
                last = SDL_GetTicksNS();
            }
            // The soul's pictures, read from when one is taken up: one a frame, as all at once (2.6 MB) held its first words back; those
            // of the panel and the hands together once the choice is up.
            if (search.m_Offer.m_bPicturesWanted && iSoulRead < SOUL_READS) {
                SoulPictures &p = search.m_Offer.m_Pictures;
                const int iKind = search.m_aSpotSouls[*search.m_Offer.m_Spot].m_u8Kind;  // 5 and 6: the two special souls' drawings (6 from the story pack)
                do {
                    int i = iSoulRead++;
                    if (i < 8) {
                        (iKind == 6 ? storyPack : events).Load(((iKind == 5 ? "sghost" : iKind == 6 ? "gghost" : "ghost") + std::to_string(i)).c_str(), p.m_aGhost[i]);
                    } else if (i < 16) {
                        constexpr const char *NAMES[8] = {"soulbox", "soulobi", "soulline", "handcoin", "obiL", "obiLf", "obiR2", "obiR2f"};
                        EventPicture *const paPictures[8] = {&p.m_Box, &p.m_Obi, &p.m_Line, &p.m_Coin, &p.m_aLeft[0], &p.m_aLeft[1], &p.m_aRight[0], &p.m_aRight[1]};
                        events.Load(NAMES[i - 8], *paPictures[i - 8]);
                    } else if (i == 16) {
                        LoadPictures(events, "wait", p.m_Wait);
                    } else if (i == 17) {
                        LoadPictures(events, "yes", p.m_Yes);
                    } else if (i == 18) {
                        LoadPictures(events, "no", p.m_No);
                    } else {
                        LoadPictures(events, "pdrink", p.m_Drink);
                    }
                } while (iSoulRead <= 16 && search.m_Offer.m_ChoiceShownAt);
                search.m_Offer.m_bPicturesLoaded = true;
            } else if (!search.m_Offer.m_bPicturesWanted && search.m_Offer.m_bPicturesLoaded) {
                SoulPictures &p = search.m_Offer.m_Pictures;
                glFinish();
                for (EventPicture &picture : p.m_aGhost)
                    EventPack::Free(picture);
                for (EventPicture *pPicture : {&p.m_Box, &p.m_Obi, &p.m_Line, &p.m_Coin, &p.m_aLeft[0], &p.m_aLeft[1], &p.m_aRight[0], &p.m_aRight[1]})
                    EventPack::Free(*pPicture);
                for (auto *pList : {&p.m_Wait, &p.m_Yes, &p.m_No, &p.m_Drink})
                    FreePictures(*pList);
                search.m_Offer.m_bPicturesLoaded = false;
                iSoulRead = 0;
                last = SDL_GetTicksNS();
            }
            {  // WB_Coin's strip for the soul's price: read with the soul, kept a moment after the panel's End
                bool bWant = search.m_Offer.m_bShowsCoins && (search.m_Offer.m_bPicturesWanted || search.m_CoinPanel.Open() || (search.m_CoinPanel.m_HiddenAt && search.m_flClock - *search.m_CoinPanel.m_HiddenAt < 0.7f));
                if (bWant != search.m_Offer.m_bCoinStripLoaded) {
                    if (bWant) {
                        events.Load("moneyobi", search.m_Offer.m_Pictures.m_MoneyObi);
                    } else {
                        glFinish();
                        EventPack::Free(search.m_Offer.m_Pictures.m_MoneyObi);
                        search.m_Offer.m_bShowsCoins = false;
                    }
                    search.m_Offer.m_bCoinStripLoaded = bWant;
                    last = SDL_GetTicksNS();
                }
            }
            const bool aOwned[3] = {search.m_bHasKey, search.m_bHasGold, search.m_bHasFragment};
            for (int i = 0; i < 3; i++) {  // the key items on their stands, while they are owned
                if (aOwned[i] == (search.m_aKeyStands[i].m_Texture != 0) || aStandMissing[i])
                    continue;
                if (aOwned[i]) {
                    (i != 0 ? storyPack : events).Load(i == 2 ? "fragimg" : i == 1 ? "goldimg" : "keyimg", search.m_aKeyStands[i]);
                    aStandMissing[i] = search.m_aKeyStands[i].m_Texture == 0;  // (not tried again every frame)
                } else {
                    glFinish();
                    EventPack::Free(search.m_aKeyStands[i]);
                }
                last = SDL_GetTicksNS();
            }
            if (search.m_Key.m_bImageWanted != search.m_Key.m_bImageLoaded || (search.m_Key.m_bImageLoaded && search.m_Key.m_u8Item != search.m_Key.m_u8ItemLoaded)) {
                // the item's picture in its sequence or looked at on its stand
                if (search.m_Key.m_bImageLoaded) {
                    glFinish();
                    EventPack::Free(search.m_Key.m_Image);
                }
                if (search.m_Key.m_bImageWanted) {
                    int iShown = search.m_State == SearchState::KEY && !search.m_Key.m_bFromTable ? (search.m_Key.m_bIsGold ? 1 : 0) : search.m_Key.m_u8Item;
                    search.m_Key.m_u8Item = static_cast<uint8_t>(iShown);
                    (iShown != 0 ? storyPack : events).Load(iShown == 2 ? "fragimg" : iShown == 1 ? "goldimg" : "keyimg", search.m_Key.m_Image);
                    search.m_Key.m_u8ItemLoaded = search.m_Key.m_u8Item;
                }
                search.m_Key.m_bImageLoaded = search.m_Key.m_bImageWanted;
                last = SDL_GetTicksNS();
            }
            if (search.m_Key.m_bVomitWanted != search.m_Key.m_bVomitLoaded) {  // the clip of CS_Search_GetKey_*, for its sequence only (after the soul's pictures are given back)
                if (search.m_Key.m_bVomitWanted && !search.m_Offer.m_bPicturesLoaded) {
                    LoadPictures(events, "vomit", search.m_Key.m_Vomit);
                    search.m_Key.m_bVomitLoaded = true;
                } else if (!search.m_Key.m_bVomitWanted) {
                    glFinish();
                    FreePictures(search.m_Key.m_Vomit);
                    search.m_Key.m_bVomitLoaded = false;
                }
                last = SDL_GetTicksNS();
            }
            search.m_Rabbit.m_bPicturesWanted = search.m_Rabbit.m_Spot && (!search.m_Rabbit.m_bFound || search.m_State == SearchState::RABBIT);
            if (search.m_Rabbit.m_bPicturesWanted != search.m_Rabbit.m_bPicturesLoaded) {  // the rabbit's pictures, while one is out
                RabbitPictures &p = search.m_Rabbit.m_Pictures;
                if (search.m_Rabbit.m_bPicturesWanted) {
                    events.Load("rabbit", p.m_Rabbit);
                    for (int i = 0; i < 6; i++)
                        events.Load(("smoke" + std::to_string(i)).c_str(), p.m_aSmoke[i]);
                    events.Load("moneyobi", p.m_MoneyObi);
                } else {
                    glFinish();
                    EventPack::Free(p.m_Rabbit);
                    for (EventPicture &picture : p.m_aSmoke)
                        EventPack::Free(picture);
                    EventPack::Free(p.m_MoneyObi);
                }
                search.m_Rabbit.m_bPicturesLoaded = search.m_Rabbit.m_bPicturesWanted;
                last = SDL_GetTicksNS();
            }
            if (search.m_Toast.m_bWanted && !search.m_Toast.m_bLoaded) {  // the toast's animations, while the screen is black
                // The arm's sheet is done with (she waved at the door); its memory is for the toast's pictures.
                glFinish();
                EventPack::Free(wave);
                search.m_FirstEvent.m_pWave = nullptr;
                auto fnStep = g_fnEventLoadStep;  // (no step by step trace of these in the test build: it costs seconds)
                g_fnEventLoadStep = nullptr;
                Uint64 began = SDL_GetTicksNS();
                LoadPictures(events, "pcheer", search.m_Toast.m_PlayerCheer);
                LoadPictures(events, "pdrink", search.m_Toast.m_PlayerDrink);
                LoadPictures(events, "fcheer", search.m_Toast.m_FamCheer);
                LoadPictures(events, "fdrink", search.m_Toast.m_FamDrink);
                search.m_Toast.m_bLoaded = true;
                search.m_Toast.m_bWanted = false;
                search.m_Toast.m_flLoadSeconds = static_cast<float>(SDL_GetTicksNS() - began) / 1e9f;
                std::printf("bar: the toast's %zu pictures read in %.2f s\n",
                            search.m_Toast.m_PlayerCheer.size() + search.m_Toast.m_PlayerDrink.size() + search.m_Toast.m_FamCheer.size() + search.m_Toast.m_FamDrink.size(),
                            static_cast<double>(search.m_Toast.m_flLoadSeconds));
                g_fnEventLoadStep = fnStep;
                last = SDL_GetTicksNS();
            }
            if (search.m_State == SearchState::TOAST_COMIC) {
                // CS_EVENT_000_01's comic: the arm's sheet given back first (the comic's pictures need its memory).
                glFinish();
                EventPack::Free(wave);
                for (auto *pList : {&search.m_Toast.m_PlayerCheer, &search.m_Toast.m_PlayerDrink, &search.m_Toast.m_FamCheer, &search.m_Toast.m_FamDrink})
                    FreePictures(*pList);
                search.m_Toast.m_bLoaded = false;
                search.m_FirstEvent.m_pWave = nullptr;
                if (RunComic(graphics.m_pWindow, ui, pPad, events, ComicScene::TOAST) == ComicResult::QUIT)
                    bRunning = false;
                EndToastComic(search);
                last = SDL_GetTicksNS();
                walker->Block(0, 0, 0, 0);  // Light_Event000 hidden: its block goes
            }
            if (iLateDrunk > 0 && pBattle == nullptr && search.m_State != SearchState::STORY) {  // level 3's third win: @ShowLevelUp after its scene
                if (!RunGrowth(graphics.m_pWindow, ui, pPad, events, iExperience, iLateDrunk, true))
                    bRunning = false;
                int iOldLevel = match::PlayerLevel();
                iExperience = std::min(iExperience + iLateDrunk, match::MaxExperience());
                match::SetPlayerLevel(match::LevelAt(iExperience));
                match::GainLivesForLevel(iOldLevel);
                iLateDrunk = 0;
                last = SDL_GetTicksNS();
            }
            if (search.m_Face.m_iLoaded != search.m_Face.m_iWanted) {  // the face of the line she says now
                glFinish();
                EventPack::Free(search.m_Face.m_Picture);
                char szName[12];
                std::snprintf(szName, sizeof szName, "face%02d", search.m_Face.m_iWanted);
                if (search.m_Face.m_iWanted != USUAL_FACE)
                    facePack.Load(szName, search.m_Face.m_Picture);
                search.m_Face.m_iLoaded = search.m_Face.m_iWanted;
                last = SDL_GetTicksNS();
            }
            if (search.m_ScenePictures.m_bSwallowRead != search.m_Plot.m_Swallow.m_bShown) {
                glFinish();
                FreePictures(search.m_ScenePictures.m_Swallow);
                if (search.m_Plot.m_Swallow.m_bShown)
                    LoadPictures(facePack, "fkey", search.m_ScenePictures.m_Swallow);
                search.m_ScenePictures.m_bSwallowRead = search.m_Plot.m_Swallow.m_bShown;
                last = SDL_GetTicksNS();
            }
            if (story::UpdateFilm(search))
                last = SDL_GetTicksNS();
            if (search.m_ScenePictures.m_bFrameRead != (search.m_Plot.m_Comic.m_Frame != story::ComicFrame::NONE)) {  // the frame of a story scene's comic
                glFinish();
                EventPack::Free(search.m_ScenePictures.m_Frame);
                EventPack::Free(search.m_ScenePictures.m_Shadow);
                search.m_ScenePictures.m_bFrameRead = search.m_Plot.m_Comic.m_Frame != story::ComicFrame::NONE;
                if (search.m_ScenePictures.m_bFrameRead) {
                    events.Load("frame", search.m_ScenePictures.m_Frame);
                    events.Load("shadow", search.m_ScenePictures.m_Shadow);
                }
                last = SDL_GetTicksNS();
            }
            if (search.m_Plot.m_Movie.m_pszName != nullptr && std::strcmp(search.m_ScenePictures.m_szPanelName, search.m_Plot.m_Panel.m_szName) != 0) {  // a looping movie's next picture
                const EventPack &moviePack = std::strcmp(search.m_Plot.m_Movie.m_pszName, "lust") == 0 ? storyPack : pastPack;  // movie "lust"
                moviePack.Load(search.m_Plot.m_Panel.m_szName, search.m_ScenePictures.m_Panel);
                std::snprintf(search.m_ScenePictures.m_szPanelName, sizeof search.m_ScenePictures.m_szPanelName, "%s", search.m_Plot.m_Panel.m_szName);
                int iShown = std::atoi(std::strchr(search.m_Plot.m_Panel.m_szName, '_') + 1);
                for (int iAhead = 1; iAhead <= 3; iAhead++) {
                    char szName[32];
                    story::MovieName(szName, search.m_Plot.m_Movie.m_pszName, (iShown + iAhead) % search.m_Plot.m_Movie.m_iPictures);
                    moviePack.Prefetch(szName);
                }
            }
            if (std::strcmp(search.m_ScenePictures.m_szPanelName, search.m_Plot.m_Panel.m_szName) != 0) {  // a story scene's panel, read when it comes up
                glFinish();
                EventPack::Free(search.m_ScenePictures.m_Panel);
                if (search.m_Plot.m_Panel.m_szName[0] != '\0' && !storyPack.Load(search.m_Plot.m_Panel.m_szName, search.m_ScenePictures.m_Panel))
                    events.Load(search.m_Plot.m_Panel.m_szName, search.m_ScenePictures.m_Panel);  // (CS_EVENT_020_00's panels are in the event pack)
                std::snprintf(search.m_ScenePictures.m_szPanelName, sizeof search.m_ScenePictures.m_szPanelName, "%s", search.m_Plot.m_Panel.m_szName);
                last = SDL_GetTicksNS();
            }
            if (search.m_State == SearchState::STORY && search.m_Plot.m_Outcome != story::Outcome::NONE) {
                // An ending: its screen (@AchieveEnding, @ShowEnding ... @HideEnding), the growth screen, the title; Continue
                // goes back to the save (the bar before it) as the PC's retry from the search does.
                bool bShown = search.m_Plot.m_Outcome == story::Outcome::GROWTH;  // (its screen was shown before)
                search.m_Plot.m_Outcome = story::Outcome::NONE;
                glFinish();
                EventPack::Free(search.m_ScenePictures.m_Panel);
                EventPack::Free(search.m_ScenePictures.m_Frame);
                EventPack::Free(search.m_ScenePictures.m_Shadow);
                search.m_ScenePictures.m_bFrameRead = false;
                search.m_Plot.m_Comic.m_Frame = story::ComicFrame::NONE;
                search.m_ScenePictures.m_szPanelName[0] = search.m_Plot.m_Panel.m_szName[0] = '\0';
                FreeBarTalk(ui);
                FreeBarStanding(ui);
                iFemmeWanted = 0;
                if (!bShown)
                    audio::SetMusicVolume(0.3f, 0.3f);
                const story::Ending &ending = story::EndingByNumber(search.m_Plot.m_iEnding);
                EndingLook look = story::LookOf(ending, storyPack, events);
                bool bRetry = false;
                look.m_bCut = ending.m_iNumber == 11;
                bool bClosed = !bShown && RunEnding(graphics.m_pWindow, ui, pPad, events, look) == ComicResult::QUIT;
                if (!bClosed && !bShown && ending.m_iNumber == 11) {  // CS_EVENT_CHALLENGE_100_00 goes on
                    story::Begin(search, story::Scene::CHALLENGE_EPILOGUE);
                    last = SDL_GetTicksNS();
                    continue;
                }
                if (bClosed || !RunGrowth(graphics.m_pWindow, ui, pPad, events, iExperience, iLateDrunk, false, &bRetry, ending.m_iRetry != 0 ? "SYS_05BTN_END_020" : nullptr))
                    bRunning = false;
                else
                    bGameOver = true;
                iExperience = std::min(iExperience + iLateDrunk, match::MaxExperience());
                stored.m_iExperience = std::max(stored.m_iExperience, iExperience);
                iLateDrunk = 0;
                iRetryAfter = bRetry ? ending.m_iRetry : 0;
#if !defined(BAR_TOUR) && !defined(SKIP_TITLE)
                stored.m_u32Endings = search.m_u32Endings;
                stored.m_u32RunEndings = search.m_u32RunEndings;
                stored.m_u8Nights = search.m_u8Nights;  // the sex counts even if it got you leashed (this used to forget it)
                stored.m_bSeenFirstPlay = help::Seen(help::Kind::ROUND);
                stored.m_bSeenLevel = help::Seen(help::Kind::LEVEL);
                stored.m_iTutorial = tutorial::State();
                (void)save::Store(stored);
#endif
                audio::StopMusic(1.0f);
                bRunning = false;
                last = SDL_GetTicksNS();
            }
            {
                // Femme's talk loop only while she talks to the seated player, her standing picture only while the player stands
                // (the screen is black as the player sits and stands): 2.8 MB the match and its end scenes can use.
                bool bWantTalk = iArea == 0 && BarWantsTalkLoop(search), bWantStanding = iArea == 0 && BarWantsStanding(search);
                int iKind = search.m_iLevel == 4 ? 1 : 0;  // level 4 has a standing picture of its own
                int iWanted = (bWantTalk ? 1 : 0) | (bWantStanding ? 2 + 2 * iKind : 0);
                if (iWanted != iFemmeWanted) {  // (once a change: a read that failed is not tried again every frame)
                    iFemmeWanted = iWanted;
                    glFinish();
                    if (!bWantTalk)
                        FreeBarTalk(ui);
                    if (!bWantStanding)
                        FreeBarStanding(ui);
                    if (bWantTalk)
                        LoadBarTalk(ui);
                    if (bWantStanding)
                        LoadBarStanding(ui, iKind);
                    last = SDL_GetTicksNS();
                }
            }
            if (bStandUp) {  // back on the stool's spot, standing, facing her
                walker->Place(STOOL_EYE);
                walker->Eye(aEye);
                flYaw = 0;
                flPitch = 0;
            }
#if !defined(BAR_TOUR) && !defined(SKIP_TITLE)
            // The autosave: back on the player's feet with something changed (a match won, a soul swallowed, a rabbit
            // found, One Drink, One Chat had). After a match that is under the black before the bar fades in.
            if (!search.m_FirstEvent.m_bRunning && !search.m_bRestroom && (search.m_State == SearchState::STANDING || search.m_State == SearchState::EXPLORE)) {
                save::Progress current = save::Capture(search, iCoins, iExperience, bWonOnce);
                current.m_iLives = match::Lives();
                if (!(current == stored)) {
                    bSavedWell = save::Store(current);
                    stored = current;  // (a failed one is tried again at the next change)
                    flSavedAt = search.m_flClock;
#ifdef _DEBUG
                    if (save::g_bHeld)
                        flSavedAt = -10;  // (nothing was written: no toast)
#endif
                    last = SDL_GetTicksNS();
                }
            }
#endif
#ifdef SAVE_TEST
            // 8 s in the bar, then the title as after a game over; the second time with the save damaged first.
            static int s_iBarVisits = 0;
            static float s_flBarSeconds = 0;
            if (!search.m_FirstEvent.m_bRunning && search.m_State == SearchState::EXPLORE && (s_flBarSeconds += flSeconds) > 8) {
                s_flBarSeconds = 0;
                // The second visit ends with the save as an older build wrote it, the third with it damaged.
                if (++s_iBarVisits == 2)
                    save::WriteOld(stored);
                else if (s_iBarVisits == 3)
                    save::Damage();
                bGameOver = true;
                bRunning = false;
                audio::StopMusic(1.0f);
            }
#endif
        } else {
            bCanWalk = true;
        }
        {
            // (Standing still with the notes or a soul up keeps the walking view.)
            bool bStanding = search.m_State == SearchState::NOTES || search.m_State == SearchState::SOUL || search.m_State == SearchState::KEY;
            float flTarget = bCanWalk || bFlying || bStanding ? WalkingFov()
                           : ScreenFov(search.m_State == SearchState::STORY && search.m_Plot.m_Camera.m_View != story::VIEW_TALK ? 70 : SEATED_FOV);
            float flStep = 0.284f * flSeconds / FOV_BLEND;  // (the 4:3 screen's walking angle less its seated one)
            flFov = flTarget > flFov ? std::min(flTarget, flFov + flStep) : std::max(flTarget, flFov - flStep);
            if (pBattle != nullptr)
                flFov = ScreenFov(BATTLE_FOV);  // the match's own rig: a cut, under the fade
            if (puke.m_bActive)
                flFov = lose::PukeAt(puke.m_flT).m_flFov;
        }

        gl::BeginFrame(graphics.m_pStatistics);
        glViewport(0, 0, WIDTH, HEIGHT);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        // What lies over the scene: the match's or the search's own screens.
        auto drawScreens = [&]() {
            if (pBattle != nullptr)
                DrawBattleUi(*pBattle);
            else if (puke.m_bActive || (search.m_bRestroom && flRestroomSeconds < 0.5f)) {
                // LS_PukePlayer's fade track, or CS_Search_StartFromLose's @FadeIn 0.5 after the growth screen
                float flBlack = puke.m_bActive ? lose::PukeAt(puke.m_flT).m_flBlack : 1 - flRestroomSeconds / 0.5f;
                Begin2D();
                DrawRectangle(0, 0, 640, 480, {0, 0, 0, std::clamp(flBlack, 0.0f, 1.0f)});
                End2D();
                if (!puke.m_bActive)
                    DrawSearchUi(search, ui);
            } else if (iArea == 0 || search.m_bRestroom || search.m_bInRoom)
                DrawSearchUi(search, ui);
            if (pBattle == nullptr && help::Showing()) {
                Begin2D();
                help::Draw(ui);
                End2D();
            }
            if (pBattle == nullptr && iArea == 0)
                DrawSaveToast(ui, search.m_flClock - flSavedAt, bSavedWell);
        };
        // Behind the pause menu everything stands still: one picture of it, and the menu put together with it off the screen, whose
        // samples (with the debug menu's antialiasing) make every layer dear.
        const bool bStill = menu::Covers();
        if (!bStill)
            post::FreeStill();
        auto drawStill = [&]() {
            gl::BeginPass(graphics.m_pStatistics, "menus");
            bool bApart = post::Begin();
            post::DrawStill();
            Begin2D();
            menu::Draw(ui);
            End2D();
            if (bApart) {
                post::End();
                post::Show();
            }
            gl::EndPass(graphics.m_pStatistics);
        };
        if (bLoaded && bStill && post::StillHeld()) {
            counts = DrawCounts{};
            drawStill();
        } else if (bLoaded) {
            float aMatrix[16];
            float flLens = flFov;
            if (pBattle != nullptr)
                flLens = 2.0f * std::atan(std::tan(flFov / 2) / (1.0f + BattleZoom(*pBattle)));
            ViewProjection(aEye, flYaw, flPitch, flLens, aMatrix);
            // The level's look and the strong drink's pulse read the scene back: it is drawn into a texture for them.
            bool bPulsing = pBattle != nullptr && BattlePulseShowing(*pBattle);
            bool bGraded = look::Update(match::Level(), pBattle != nullptr);
            if (!bPulsing && !bGraded && post::Held())
                post::Free();
            bool bEventLit = iArea == 0 && EventLighting(search);
            scene.m_bHiding = (iArea == 0 || search.m_bRestroom) && PaintingHidden(search, scene.m_aHiddenLow, scene.m_aHiddenHigh);
            LookFrom(scene, iArea == 0 && pBattle == nullptr ? aEye : nullptr);
            gl::BeginPass(graphics.m_pStatistics, "small bar");
            if (pBattle != nullptr && drunk::BeginBackground(aMatrix, graphics.m_iSamples == 0 && SceneKept())) {  // the drunk effect's small picture of the bar alone, before the scene has its own target
                DrawScene(scene, aMatrix, bEventLit ? &eventLight : nullptr, BattleShelf(*pBattle));
                drunk::EndBackground();
            }
            bool bCaptured = (bPulsing || bGraded || bStill) && post::Begin();
            bGraded = bGraded && bCaptured;
            gl::BeginPass(graphics.m_pStatistics, "bar");
            const SceneLight *pLight = bEventLit ? &eventLight : nullptr;
            const SceneShift *pShelf = pBattle != nullptr ? BattleShelf(*pBattle) : nullptr;
            // (With antialiasing the kept picture, which has none, would show.)
            counts = graphics.m_iSamples > 0 ? DrawScene(scene, aMatrix, pLight, pShelf) : DrawSceneKept(scene, aMatrix, pLight, pShelf, pBattle != nullptr ? BATTLE_FARTHEST : ALL_DEPTH);
            gl::BeginPass(graphics.m_pStatistics, "effects");
            if (pBattle != nullptr)
                drunk::Draw();  // over the bar, under Femme, the glasses and the hands
            if (iArea == 0 || iArea == ROOM_AREA)
                DrawFlames(flames, aMatrix, static_cast<double>(SDL_GetTicks()) / 1000.0, iArea == ROOM_AREA);
            else if (search.m_bRestroom)  // the candles: one for each life, the one just lost going out at 6.35 s of the sequence
                DrawCandleFlames(candles, candleOut, aMatrix, static_cast<double>(SDL_GetTicks()) / 1000.0, aEye,
                                 puke.m_bActive && puke.m_flT < lose::PUKE_EXTINGUISH_AT ? puke.m_iLivesBefore : match::Lives(),
                                 puke.m_bActive ? puke.m_flT - lose::PUKE_EXTINGUISH_AT : -1);
            gl::BeginPass(graphics.m_pStatistics, "Femme, glasses");
            if (pBattle != nullptr)
                DrawBattle3D(*pBattle, aMatrix);
            else if ((search.m_bRestroom && !puke.m_bActive) || search.m_bInRoom) {
                DrawSearchGlow(search, scene, aMatrix, aEye);
                DrawSearchAura(search, aMatrix, aEye, static_cast<double>(SDL_GetTicks()) / 1000.0);
            } else if (iArea == 0) {
                DrawSearchGlow(search, scene, aMatrix, aEye);
                DrawSearchAura(search, aMatrix, aEye, static_cast<double>(SDL_GetTicks()) / 1000.0);
                if (bGraded) {
                    glClear(GL_STENCIL_BUFFER_BIT);  // (the glow's counts)
                    look::Subject(SearchFemmeInClip(search) ? look::Part::FEMME : look::Part::FRONT);  // (the PC grades her standing picture with the bar)
                }
                DrawSearchFemme(search, ui, aMatrix, aEye);
                if (bGraded)
                    look::Subject(look::Part::FRONT);
                DrawSearchRabbit(search, aMatrix, aEye);
            }
            if (bGraded)
                glDisable(GL_STENCIL_TEST);  // what is drawn from here on (the vignette, over the whole screen) marks nothing
            gl::BeginPass(graphics.m_pStatistics, "effects");
            if (bEventLit)
                DrawEventShaft(aMatrix, aEye);
            if (iArea == 0)
                DrawDrunkLight(search);
            gl::BeginPass(graphics.m_pStatistics, "look marks");
            Begin2D();
#ifdef CAPTURE_TEST
            DrawPostVignette(0);  // (the captures were taken without it; the marks need the alpha it clears)
#else
            DrawPostVignette(0.4f);  // Unreal's default: the bar's volume has 0.8, but not switched on (docs/battle/presentation.md section 1)
#endif
            if (bGraded)
                look::SubjectsDone(aMatrix);
            if (bCaptured)
                post::End();
            if (bGraded) {
                gl::BeginPass(graphics.m_pStatistics, "look tables");
                look::Draw(graphics.m_iSamples == 0 && !bStill);  // (the pause menu keeps the picture)
                if (pBattle != nullptr) {
                    DrawNumberGlow(*pBattle, aMatrix);
                    Begin2D();
                }
                gl::BeginPass(graphics.m_pStatistics, "look over");
                look::DrawOver(static_cast<double>(SDL_GetTicks()) / 1000.0);
            } else if (bCaptured && !bPulsing)
                post::Show();
            if (bPulsing)
                DrawBattlePulse(*pBattle, bCaptured, bGraded);
            End2D();
            gl::BeginPass(graphics.m_pStatistics, "menus");
            drawScreens();
            if (menu::IsOpen()) {
                Begin2D();
                menu::Draw(ui);
                End2D();
            }
            if (bStill && bCaptured && post::BeginStill(bGraded ? look::Picture() : post::Colour())) {  // shown from the next frame on
                drawScreens();
                post::EndStill();
            }
            gl::EndPass(graphics.m_pStatistics);
        } else if (graphics.m_pFont != nullptr) {
            gl::PrintString(graphics.m_pFont, 32, 200, {.scale = 2.0f}, "The bar did not load:\n%s", error.c_str());
        }
        if (graphics.m_pFont != nullptr) {
            [[maybe_unused]] float flSince = static_cast<float>(now - start) / 1e9f;
#ifdef _DEBUG
            if (flSince < 8 && pPad != nullptr && iArea != 0)
                gl::DrawString(graphics.m_pFont, 24, 356,
                               "Left stick: walk (click: run)\nRight stick: look\nBACK: debug menu",
                               {.scale = 2.0f, .outlineColor = 0xFF000000});
#endif
#ifdef CAPTURE_TEST
            gl::PrintString(graphics.m_pFont, 24, 440, {.scale = 2.0f, .outlineColor = 0xFF000000}, "%s", CAPTURES[g_iCaptureShown].m_pszName);
#elif defined(BAR_TOUR)
            bShowStatistics = true;
            if (iView < VIEWS)
                gl::PrintString(graphics.m_pFont, 24, 440, {.scale = 2.0f, .outlineColor = 0xFF000000}, "view %d: %s", iView, TOUR[iView].m_pszName);
            else
                gl::PrintString(graphics.m_pFont, 24, 440, {.scale = 2.0f, .outlineColor = 0xFF000000}, "%s %.1f s: feet %.2f %.2f %.2f",
                                iArea == 0 ? "walk" : AREAS[iArea].m_pszFile,
                                static_cast<double>(flSince - VIEWS * TOUR_SECONDS), static_cast<double>(aEye[0]),
                                static_cast<double>(aEye[1] - Walker::EYE_HEIGHT), static_cast<double>(aEye[2]));
#endif
            if (static_cast<float>(now - areaShown) / 1e9f < 3 && iArea != 0 && !search.m_bRestroom && !search.m_bInRoom)
                gl::PrintString(graphics.m_pFont, 24, 24, {.scale = 3.0f, .outlineColor = 0xFF000000}, "%s", AREAS[iArea].m_pszName);
#ifdef _DEBUG
            debug_menu::Draw(graphics.m_pFont, ui, {search, pBattle, iCoins, iExperience, search.m_State == SearchState::EXPLORE && pBattle == nullptr && !search.m_bRestroom && !search.m_bInRoom, bShowStatistics});
#endif
#ifdef _DEBUG
            bool bCovered = debug_menu::IsOpen();
#else
            constexpr bool bCovered = false;
#endif
            if (bShowStatistics && !bCovered) {
                gl::FrameReport report = gl::GetLastFrameReport(graphics.m_pStatistics);
                // The program's time without its waits for the GPU to take more orders. 60 frames a second leave each side 16.7 ms.
                float flProgram = std::max(0.0f, report.averageCpuMilliseconds - report.pushBufferWaitMilliseconds);
                const char *pszSlower = report.gpuFrames == 0                                                 ? "GPU not measured here"
                                     : std::max(flProgram, report.averageGpuMilliseconds) < 16.0f ? "room to spare"
                                     : report.averageGpuMilliseconds > flProgram                             ? "held back by the GPU"
                                                                                                           : "held back by the program";
                std::string passes;
                for (uint32_t i = 0; i < report.passCount; i++) {
                    char szText[48];
                    std::snprintf(szText, sizeof szText, "\n  %-15s %5.1f ms", report.passes[i].name, static_cast<double>(report.passes[i].averageMilliseconds));
                    passes += szText;
                }
                gl::PrintString(graphics.m_pFont, 16, 48, {.scale = 1.5f, .outlineColor = 0xFF000000},
                                "%.0f fps, frame %.1f ms (worst %.0f)\nprogram %.1f ms, GPU %.1f ms\n%s%s\n%d draws, %dk triangles\n%dx AA, %.1f of %u MB free%s",
                                static_cast<double>(report.framesPerSecond), static_cast<double>(report.averageFrameMilliseconds),
                                static_cast<double>(report.longestFrameMilliseconds), static_cast<double>(flProgram),
                                static_cast<double>(report.averageGpuMilliseconds), pszSlower, passes.c_str(), counts.m_iDraws, counts.m_iTriangles / 1000, graphics.m_iSamples,
                                static_cast<double>(report.freeMemoryBytes) / (1 << 20),
                                static_cast<unsigned>(xodk::runtime::memory::GetTotalMemoryBytes() >> 20), bFlying ? "\nflying" : "");
            }
        }
#ifdef SAVE_TEST
        if (graphics.m_pFont != nullptr)
            gl::PrintString(graphics.m_pFont, 16, 440, {.scale = 1.0f, .outlineColor = 0xFF000000},
                            "%s exp %d bar %d coins %d wins %d key %d round %d souls %d%d%d%d%d%d%d%d%d%d%d rabbit %d/%d", bResumed ? "continued" : "new", stored.m_iExperience, stored.m_bInBar,
                            stored.m_iCoins, stored.m_iWins, stored.m_bHasKey, stored.m_iRound, stored.m_aSoul[0], stored.m_aSoul[1], stored.m_aSoul[2], stored.m_aSoul[3], stored.m_aSoul[4],
                            stored.m_aSoul[5], stored.m_aSoul[6], stored.m_aSoul[7], stored.m_aSoul[8], stored.m_aSoul[9], stored.m_aSoul[10], stored.m_iRabbit, stored.m_iRabbitTip);
        if (graphics.m_pFont != nullptr)
            gl::PrintString(graphics.m_pFont, 16, 408, {.scale = 1.0f, .outlineColor = 0xFF000000},
                            "gold %d frag %d endings %x paint %d room %d cursed %d%d%d lust %d spots %d old %d from %d", search.m_bHasGold, search.m_bHasFragment, search.m_u32Endings, search.m_u8Paintings,
                            search.m_bFamInRoom, souls::Owned().m_Acquired[52], souls::Owned().m_Acquired[53], souls::Owned().m_Acquired[54], stored.m_bLustTip, SPOT_COUNT, save::g_iOldCheck, save::g_iLoadedFrom);
        if (graphics.m_pFont != nullptr)
            gl::PrintString(graphics.m_pFont, 16, 424, {.scale = 1.0f, .outlineColor = 0xFF000000}, "greed1 %d drunkard %d silver %d pending %d hand+%d max+%d",
                            souls::Owned().m_Acquired[33], souls::Owned().m_Acquired[1], souls::Owned().m_Acquired[5], souls::Owned().m_iPendingCount,
                            souls::HandBonus(), souls::MaxBonus());
#endif
#if defined(KEY_TEST) || defined(STORY_TEST)
        g_pTraceGraphics = &graphics;
        if (pBattle == nullptr) {
            memwatch::Phase("bar");
            ShowMemoryLine();
        } else {
            memwatch::Phase(BattleStateName(*pBattle));
            ShowWatch(24, 13);
        }
#endif
#ifdef TITLE_TEST
        if (pBattle != nullptr && graphics.m_pFont != nullptr) {
            memwatch::Phase(BattleStateName(*pBattle));
            ShowWatch(24, 13);
            gl::FrameReport report = gl::GetLastFrameReport(graphics.m_pStatistics);
            gl::PrintString(graphics.m_pFont, 16, 456, {.scale = 1.0f, .outlineColor = 0xFF000000}, "battle: %s  free %.1f of %u MB  gpu %u/%u MB  %.0f fps  %s",
                            BattleStateName(*pBattle), static_cast<double>(report.freeMemoryBytes) / (1 << 20),
                            static_cast<unsigned>(xodk::runtime::memory::GetTotalMemoryBytes() >> 20),
                            static_cast<unsigned>(xodk::graphics::gpu::GetMemoryStatistics().usedBytes >> 20),
                            static_cast<unsigned>(xodk::graphics::gpu::GetMemoryStatistics().reservedBytes >> 20),
                            static_cast<double>(report.framesPerSecond), BattleDebug(*pBattle));
            std::string sounds = audio::Describe();
            size_t nCut = sounds.find('\n');
            gl::PrintString(graphics.m_pFont, 16, 424, {.scale = 1.0f, .outlineColor = 0xFF000000}, "%s", sounds.substr(0, nCut).c_str());
            gl::PrintString(graphics.m_pFont, 16, 440, {.scale = 1.0f, .outlineColor = 0xFF000000}, "%s", sounds.substr(nCut + 1).c_str());
#ifdef DRUNK_TEST
            gl::PrintString(graphics.m_pFont, 16, 408, {.scale = 1.0f, .outlineColor = 0xFF000000}, "cpu %.1f ms  gpu %.1f ms  frame %.1f ms  %s",
                            static_cast<double>(report.averageCpuMilliseconds), static_cast<double>(report.averageGpuMilliseconds),
                            static_cast<double>(report.averageFrameMilliseconds), drunk::Debug());
#endif
        } else if (pBattle == nullptr) {
            memwatch::Phase("bar");
            ShowMemoryLine();
        }
#endif
#if defined(MEM_PUSH) || defined(MEM_PROBE)
        if (graphics.m_pFont != nullptr) {
            // The push buffer's use: the words a frame writes (the most of any frame so far, and this one), the waits the CPU made for room.
            static uint64_t s_u64LastWords = 0, s_u64MostWords = 0;
            xodk::graphics::gpu::PushBufferStatistics push = xodk::graphics::gpu::GetPushBufferStatistics();
            static bool s_bPrimed = false;  // the first frame would count every word since the start
            uint64_t u64FrameWords = s_bPrimed ? push.words - s_u64LastWords : 0;
            s_bPrimed = true;
            s_u64LastWords = push.words;
            s_u64MostWords = std::max(s_u64MostWords, u64FrameWords);
            gl::FrameReport pushReport = gl::GetLastFrameReport(graphics.m_pStatistics);
            gl::PrintString(graphics.m_pFont, 16, 424, {.scale = 1.0f, .outlineColor = 0xFF000000}, "push: frame %u KB, most %u KB, waits %.2f/frame %.2f ms, %.0f fps",
                            static_cast<unsigned>(u64FrameWords / 256), static_cast<unsigned>(s_u64MostWords / 256), static_cast<double>(pushReport.pushBufferWaitsPerFrame),
                            static_cast<double>(pushReport.pushBufferWaitMilliseconds), static_cast<double>(pushReport.framesPerSecond));
        }
#endif
#if defined(CRASH_GUARD) || defined(_DEBUG)
        {
            // For the crash report, and every 30 s for the log: what is going on and the memory left.
            static Uint64 s_Noted = 0;
#ifdef _DEBUG
            if (const std::string passes = look::Measured(); !passes.empty())
                audio::NoteTrouble("(no trouble) level " + std::to_string(search.m_iLevel) + ", " + passes);
#endif
            constexpr Uint64 EVERY = 30 * SDL_NS_PER_SECOND;
            std::snprintf(crash::g_aWhere, sizeof crash::g_aWhere, "%s%s, level %d round %d, search %d", pBattle != nullptr ? BattleStateName(*pBattle) : search.m_bRestroom ? "restroom" : "bar",
                          menu::IsOpen() ? " (menu)" : "", search.m_iLevel, search.m_iRound, static_cast<int>(search.m_State));
            if (Uint64 at = SDL_GetTicksNS(); at - s_Noted > EVERY) {
                s_Noted = at;
                xodk::graphics::gpu::MemoryStatistics gpu = xodk::graphics::gpu::GetMemoryStatistics();
                // The SDK's last report (frame, CPU and GPU times: average and longest, ms; the GPU's passes; draws; waits for the push buffer).
                gl::FrameReport report = gl::GetLastFrameReport(graphics.m_pStatistics);
                char szFrames[340] = "";
                if (report.frames > 0) {
                    std::string passes;
                    for (uint32_t i = 0; i < report.passCount; i++) {
                        char szText[48];
                        std::snprintf(szText, sizeof szText, "%s%s %.1f", i > 0 ? ", " : "", report.passes[i].name, static_cast<double>(report.passes[i].averageMilliseconds));
                        passes += szText;
                    }
                    std::snprintf(szFrames, sizeof szFrames, "%.0f fps, frame %.1f (%.0f), cpu %.1f (%.0f), gpu %.1f (%.0f: %s), %.0f draws, push waits %.2f (%.1f ms)%s%s",
                                  static_cast<double>(report.framesPerSecond), static_cast<double>(report.averageFrameMilliseconds), static_cast<double>(report.longestFrameMilliseconds),
                                  static_cast<double>(report.averageCpuMilliseconds), static_cast<double>(report.longestCpuMilliseconds), static_cast<double>(report.averageGpuMilliseconds),
                                  static_cast<double>(report.longestGpuMilliseconds), passes.c_str(), static_cast<double>(report.drawsPerFrame),
                                  static_cast<double>(report.pushBufferWaitsPerFrame), static_cast<double>(report.pushBufferWaitMilliseconds),
                                  graphics.m_iSamples == 0 && SceneKept() ? ", bar kept" : "", g_flSlantSamples > 2 ? "" : g_flSlantSamples > 1 ? ", slant 2x" : ", slant off");
                }
#if defined(_DEBUG) && !defined(SPEED_TEST)
                static int s_iTimedLevel = 0;
                if (pBattle != nullptr && search.m_iLevel >= 2 && search.m_iLevel != s_iTimedLevel) {  // the passes by themselves, once a level
                    s_iTimedLevel = search.m_iLevel;
                    look::Measure();
                }
#endif
                audio::NoteState(crash::g_aWhere, static_cast<unsigned>(xodk::runtime::memory::GetAvailableMemoryBytes() >> 10), static_cast<unsigned>(gpu.usedBytes >> 10),
                                 static_cast<unsigned>(gpu.reservedBytes >> 10), static_cast<unsigned>(gpu.largestFreeBlock >> 10), szFrames);
            }
        }
#endif
#ifdef CRASH_GUARD_TEST
        {
            static int s_iFramesSeen = 0;
            if (++s_iFramesSeen == 900)
                *reinterpret_cast<volatile int *>(0x70000000) = 1;  // proof that the handler draws
        }
#endif
#ifdef SPEED_TEST
        if (speedtest::Over() && graphics.m_pFont != nullptr)
            gl::DrawString(graphics.m_pFont, 24, 24, ("The speed test is done. Back to the dashboard in a moment.\n\n" + speedtest::Results()).c_str(), {.scale = 1.0f, .outlineColor = 0xFF000000});
        if (gl::EndFrame(graphics.m_pStatistics))
            speedtest::Report(gl::GetLastFrameReport(graphics.m_pStatistics), counts.m_iTriangles, pBattle != nullptr ? BattleStateName(*pBattle) : "bar");
#else
        gl::EndFrame(graphics.m_pStatistics);
#endif
        SDL_GL_SwapWindow(graphics.m_pWindow);
    }
    keepSeen();
    menu::Reset();
    story::CloseFilm(search);
    skill::Close(search.m_Offer.m_Prayer);
    FreeBattle(pBattle);
    if (bGameOver) {
        // Everything of the bar given back; the intro and the title again.
        FreeUi(ui);
        FreeScene(scene);
        walker.reset();
        mouth::Free();
        DestroyGraphics(graphics);
        goto restart;
    }
    FreeUi(ui);
    FreeScene(scene);
    mouth::Free();
    DestroyGraphics(graphics);
    save::FinishSeen();
    audio::Stop();
    SDL_Quit();
    return 0;
}
