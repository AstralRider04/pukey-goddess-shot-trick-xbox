// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The drunk effect: see drunk.hpp. M_PostProcess_Drunk's expression graph is cooked (its shader is not readable); what is known
// is its parameters, its four textures and the material functions it uses (ScreenPosition, Sine_Remapped, ExponentialDensity,
// RadialGradientExponential). What follows is built from those: marked "a guess" where it is one. The PC refracts the scene
// through the water. Here the antialiased window cannot be copied by the GPU (a copy is a CPU readback), so the bar's own scene
// (without Femme, the glasses, the hands and the widgets) is drawn into a small target now and then, and a grid of quads shows it
// bent by the water normal where the mask is, over the scene and under what is drawn after it.
#include "graphics/drunk.hpp"
#include "maths.hpp"
#include "graphics/screen.hpp"

#include <GL/gl.h>
#include <GL/glext.h>
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "system/audio.hpp"
#include "graphics/ui.hpp"

namespace drunk {
namespace {

// MI_PostProcess_Drunk_00 to _04 over M_PostProcess_Drunk's defaults (BrightScale, Speed X = Speed Y, WaveIntensity, the vignette's
// alpha, FullScreenAmount). Level 0 sets the vignette alpha 0, level 1 sets 0.5; 2 to 4 keep the material's 0.5.
struct Level {
    float m_flBright, m_flSpeed, m_flWave, m_flVignette, m_flFull;
};
constexpr Level LEVELS[5] = {
    {1.12f, -0.10f, 0.03f, 0.0f, 0}, {1.18f, -0.13f, 0.08f, 0.5f, 0}, {1.27f, -0.16f, 0.12f, 0.5f, 0},
    {1.27f, -0.20f, 0.01f, 0.5f, 1}, {1.27f, -0.20f, 0.12f, 0.5f, 1},
};
// M_PostProcess_Drunk's defaults: the mask breathes between MaskMinSize and MaskMaxSize at BreathingSpeed.
constexpr float BREATH_SPEED = 0.4f, MASK_MAX = 0.9f, MASK_MIN = 0.7f;
// The water normal's tiling across the screen [INF: the cooked graph's UV scale is not known; the PC capture's swells are about a sixth of the width].
constexpr float TILE = 0.7f;
// The level thresholds of GA_MainGame_UpdateDrunkEffect.OnUpdateAlcohol: Player.DrinkerStatus.GetAlcoholPercent() > 0.6 then 2, > 0.2 then 1, else 0.
constexpr float PERCENT_HIGH = 0.6f, PERCENT_LOW = 0.2f;

constexpr int GX = 32, GY = 24;  // the grid: 20 pixel cells at 4:3 (the water bends the picture between the corners)
// The background target: RGBA8 and a 16-bit depth, 256 x 192 (288 KB). The PC's bands are soft, so it is small.
constexpr int BG_WIDTH = 256, BG_HEIGHT = 192;
// How far the water moves the picture: the normal's x and y (-1 to 1) x WaveIntensity x this, as a fraction of the screen (a guess).
constexpr float BEND = 2.0f;
// The blend of the bent picture over the scene, from the mask's area (a guess).
constexpr float BLEND_GAIN = 2.0f;
// The mask's own darkness, as the PC capture shows it beside the bar's post-process vignette (VignetteAlpha x mask x this; a guess).
constexpr float DARKEN = 0.25f;
// Refreshing the background: while the camera moves every this many frames, else every this many seconds.
constexpr int MOVING_FRAMES = 4;
constexpr float STILL_SECONDS = 1.0f;
struct Background {
    GLuint m_Colour = 0, m_Depth = 0, m_Framebuffer = 0;
    bool m_bFailed = false, m_bValid = false;
    bool m_bSettled = false;  // drawn since the bar's scene became still
    float m_aMatrix[16] = {};
    int m_iSinceRefresh = 0;
    float m_flAge = 0;
    int m_iRefreshes = 0;
} g_Bg;

struct Tables {
    int m_iMaskWidth = 0, m_iMaskHeight = 0, m_iNormalWidth = 0, m_iNormalHeight = 0;
    std::vector<uint8_t> m_Mask;
    std::vector<int8_t> m_Normal;
} g_Tables;
bool g_bLoaded = false;

bool g_bEnabled = false;
int g_iLevel = 0;
float g_flClock = 0, g_flLastPercent = -1;
#ifdef DRUNK_TEST
float g_flTestSeconds = 0;
#endif
char g_szDebug[64];
// How far Draw moved what is at each corner of its grid this frame, in fractions of the screen (right, down).
float g_aMoved[(GX + 1) * (GY + 1)][2];
bool g_bBent = false;

// The same anywhere on the screen.
void MovedAt(float u, float v, float &flDu, float &flDv)
{
    float x = std::clamp(u, 0.0f, 1.0f) * GX, y = std::clamp(v, 0.0f, 1.0f) * GY;
    int i = std::min(static_cast<int>(x), GX - 1), j = std::min(static_cast<int>(y), GY - 1);
    float flFx = x - static_cast<float>(i), flFy = y - static_cast<float>(j);
    float aOut[2];
    for (int k = 0; k < 2; k++) {
        const float *a = &g_aMoved[j * (GX + 1) + i][k], *c = &g_aMoved[(j + 1) * (GX + 1) + i][k];
        aOut[k] = (a[0] + (a[2] - a[0]) * flFx) * (1 - flFy) + (c[0] + (c[2] - c[0]) * flFx) * flFy;
    }
    flDu = aOut[0];
    flDv = aOut[1];
}

bool Read()
{
    if (g_bLoaded)
        return true;
    audio::LockDisc();
    SDL_IOStream *pIn = SDL_IOFromFile(DataPath("drunk.bin").c_str(), "rb");
    bool bOk = pIn != nullptr;
    uint8_t aHead[8] = {};
    if (bOk)
        bOk = SDL_ReadIO(pIn, aHead, 8) == 8 && std::memcmp(aHead, "DRK1", 4) == 0;
    if (bOk) {
        g_Tables.m_iMaskWidth = aHead[4];
        g_Tables.m_iMaskHeight = aHead[5];
        g_Tables.m_iNormalWidth = aHead[6];
        g_Tables.m_iNormalHeight = aHead[7];
        g_Tables.m_Mask.resize(static_cast<size_t>(g_Tables.m_iMaskWidth * g_Tables.m_iMaskHeight));
        g_Tables.m_Normal.resize(static_cast<size_t>(g_Tables.m_iNormalWidth * g_Tables.m_iNormalHeight * 2));
        bOk = SDL_ReadIO(pIn, g_Tables.m_Mask.data(), g_Tables.m_Mask.size()) == g_Tables.m_Mask.size() &&
             SDL_ReadIO(pIn, g_Tables.m_Normal.data(), g_Tables.m_Normal.size()) == g_Tables.m_Normal.size();
    }
    if (pIn != nullptr)
        SDL_CloseIO(pIn);
    audio::UnlockDisc();
    if (!bOk)
        std::printf("drunk: data/drunk.bin is missing or wrong: no drunk effect\n");
    g_bLoaded = bOk;
    return bOk;
}

// T_DrunkPostProcessMask at u, v (0 to 1 across the screen, v from the top), 0 to 1; outside it the edge (white).
float MaskAt(float u, float v)
{
    float x = std::clamp(u * static_cast<float>(g_Tables.m_iMaskWidth) - 0.5f, 0.0f, static_cast<float>(g_Tables.m_iMaskWidth - 1));
    float y = std::clamp(v * static_cast<float>(g_Tables.m_iMaskHeight) - 0.5f, 0.0f, static_cast<float>(g_Tables.m_iMaskHeight - 1));
    int iX0 = std::min(static_cast<int>(x), g_Tables.m_iMaskWidth - 2), iY0 = std::min(static_cast<int>(y), g_Tables.m_iMaskHeight - 2);
    float flFx = x - static_cast<float>(iX0), flFy = y - static_cast<float>(iY0);
    auto texel = [](int iIx, int iIy) { return static_cast<float>(g_Tables.m_Mask[static_cast<size_t>(iIy * g_Tables.m_iMaskWidth + iIx)]); };
    float flTop = texel(iX0, iY0) + (texel(iX0 + 1, iY0) - texel(iX0, iY0)) * flFx;
    float flBottom = texel(iX0, iY0 + 1) + (texel(iX0 + 1, iY0 + 1) - texel(iX0, iY0 + 1)) * flFx;
    return (flTop + (flBottom - flTop) * flFy) / 255.0f;
}

// T_WaterNormal's x and y (-1 to 1) at u, v in tiles, repeating.
void NormalAt(float u, float v, float &flNx, float &flNy)
{
    float x = (u - std::floor(u)) * static_cast<float>(g_Tables.m_iNormalWidth) - 0.5f;
    float y = (v - std::floor(v)) * static_cast<float>(g_Tables.m_iNormalHeight) - 0.5f;
    int iX0 = static_cast<int>(std::floor(x)), iY0 = static_cast<int>(std::floor(y));
    float flFx = x - static_cast<float>(iX0), flFy = y - static_cast<float>(iY0);
    auto wrap = [](int i, int n) { return ((i % n) + n) % n; };
    float aSums[2] = {0, 0};
    for (int iDy = 0; iDy < 2; iDy++)
        for (int iDx = 0; iDx < 2; iDx++) {
            float flWeight = (iDx ? flFx : 1 - flFx) * (iDy ? flFy : 1 - flFy);
            size_t nAt = static_cast<size_t>(wrap(iY0 + iDy, g_Tables.m_iNormalHeight) * g_Tables.m_iNormalWidth + wrap(iX0 + iDx, g_Tables.m_iNormalWidth)) * 2;
            aSums[0] += flWeight * static_cast<float>(g_Tables.m_Normal[nAt]);
            aSums[1] += flWeight * static_cast<float>(g_Tables.m_Normal[nAt + 1]);
        }
    flNx = aSums[0] / 127.0f;
    flNy = aSums[1] / 127.0f;
}

// The level the effect shows now, and the level's values.
int ShownLevel()
{
#ifdef DRUNK_TEST
#if DRUNK_TEST >= 0 && DRUNK_TEST <= 4
    return DRUNK_TEST;
#elif DRUNK_TEST == 5
    return std::clamp(static_cast<int>(g_flTestSeconds / 4), 0, 4);  // a level every 4 s, for the pictures
#endif
#endif
    return std::clamp(g_iLevel, 0, 4);
}

} // namespace

bool Begin()
{
    g_bEnabled = false;
#if defined(DRUNK_TEST) && DRUNK_TEST == 9
    return false;  // the baseline of the tests: no effect (the target is not made either, as without the effect)
#endif
    if (!Read())
        return false;
    g_Bg.m_bValid = false;
    g_Bg.m_bFailed = false;
    g_Bg.m_flAge = 0;
    g_bEnabled = true;
    g_iLevel = 0;
    g_flClock = 0;
    g_flLastPercent = -1;
#ifdef DRUNK_TEST
    g_flTestSeconds = 0;
#endif
    return true;
}

void End()
{
    g_bBent = false;
    g_bEnabled = false;
    if (g_Bg.m_Framebuffer != 0)
        glDeleteFramebuffersEXT(1, &g_Bg.m_Framebuffer);
    if (g_Bg.m_Colour != 0)
        glDeleteTextures(1, &g_Bg.m_Colour);
    if (g_Bg.m_Depth != 0)
        glDeleteRenderbuffersEXT(1, &g_Bg.m_Depth);
    g_Bg.m_Framebuffer = g_Bg.m_Colour = g_Bg.m_Depth = 0;
    g_Bg.m_bValid = false;
}

void SetLevel(int iTo) { g_iLevel = std::clamp(iTo, 0, 4); }
void Enable(bool bOn) { g_bEnabled = bOn && g_bLoaded; }

void Update(float flSeconds, float flPercent)
{
    g_flClock += flSeconds;
    g_Bg.m_flAge += flSeconds;
#ifdef DRUNK_TEST
    g_flTestSeconds += flSeconds;
#endif
    // OnUpdateAlcohol fires when the player's alcohol changes; the script's levels stand until it does.
    if (flPercent != g_flLastPercent) {
        if (g_flLastPercent >= 0)
            g_iLevel = flPercent > PERCENT_HIGH ? 2 : flPercent > PERCENT_LOW ? 1 : 0;
        g_flLastPercent = flPercent;
    }
}

bool Active() { return g_bEnabled && g_bLoaded; }

bool BeginBackground(const float *pflMatrix, bool bStill)
{
    if (!Active() || g_Bg.m_bFailed)
        return false;
    bool bMoved = !g_Bg.m_bValid;
    for (int k = 0; k < 16 && !bMoved; k++)
        bMoved = std::fabs(pflMatrix[k] - g_Bg.m_aMatrix[k]) > 1e-4f;
    g_Bg.m_iSinceRefresh++;
    g_Bg.m_bSettled = g_Bg.m_bSettled && bStill;
    bool bDue = !g_Bg.m_bValid || (bMoved ? g_Bg.m_iSinceRefresh >= MOVING_FRAMES : g_Bg.m_flAge >= STILL_SECONDS && !g_Bg.m_bSettled);
    if (!bDue)
        return false;
    if (g_Bg.m_Framebuffer == 0) {
        glGenTextures(1, &g_Bg.m_Colour);
        glBindTexture(GL_TEXTURE_RECTANGLE_ARB, g_Bg.m_Colour);
        glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_RGBA8, BG_WIDTH, BG_HEIGHT, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
        glGenRenderbuffersEXT(1, &g_Bg.m_Depth);
        glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, g_Bg.m_Depth);
        glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_DEPTH_COMPONENT16, BG_WIDTH, BG_HEIGHT);
        glGenFramebuffersEXT(1, &g_Bg.m_Framebuffer);
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, g_Bg.m_Framebuffer);
        glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_RECTANGLE_ARB, g_Bg.m_Colour, 0);
        glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, g_Bg.m_Depth);
        GLenum status = glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT);
        if (status != GL_FRAMEBUFFER_COMPLETE_EXT) {
            std::printf("drunk: the background's framebuffer is not complete (0x%x): no water bending\n", status);
            glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
            End();
            g_Bg.m_bFailed = true;
            return false;
        }
    } else {
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, g_Bg.m_Framebuffer);
    }
    glViewport(0, 0, BG_WIDTH, BG_HEIGHT);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    std::memcpy(g_Bg.m_aMatrix, pflMatrix, sizeof(g_Bg.m_aMatrix));
    g_Bg.m_iSinceRefresh = 0;
    g_Bg.m_flAge = 0;
    g_Bg.m_bSettled = bStill;
    g_Bg.m_iRefreshes++;
    return true;
}

void EndBackground()
{
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    glViewport(0, 0, screen::WIDE, screen::TALL);
    g_Bg.m_bValid = true;
}

void Draw()
{
    g_bBent = false;
    if (!Active() || !g_Bg.m_bValid)
        return;
    const Level &values = LEVELS[ShownLevel()];
    // The mask breathes in size: Sine_Remapped (0 to 1) of time x BreathingSpeed between MaskMinSize and MaskMaxSize [INF: as a
    // factor on the texture's coordinates about the middle, the size the black middle is scaled to].
    float flBreath = 0.5f + 0.5f * std::sin(g_flClock * BREATH_SPEED * static_cast<float>(2 * M_PI));
    float flSize = MASK_MIN + (MASK_MAX - MASK_MIN) * flBreath;
    // The water scrolls by Speed X, Speed Y a second (in tiles) [INF: both layers' speed is one pair, so one layer].
    float flScroll = values.m_flSpeed * g_flClock;
    float flAcross = 640 + 2 * g_flSideRoom;  // the mask is stretched over the whole picture, 4:3 or 16:9

    struct Vertex {
        float m_flX, m_flY, m_flS, m_flT;
        uint8_t m_aColour[4], m_u8Lift;
        bool m_bUsed;
    };
    static Vertex s_aGrid[(GX + 1) * (GY + 1)];
    for (int j = 0; j <= GY; j++)
        for (int i = 0; i <= GX; i++) {
            float u = static_cast<float>(i) / GX, v = static_cast<float>(j) / GY;
            float flMask = MaskAt((u - 0.5f) / flSize + 0.5f, (v - 0.5f) / flSize + 0.5f);
            // FullScreenAmount lifts the mask to the whole screen for the distortion (a guess); the darkness follows the mask alone.
            float flArea = std::min(1.0f, flMask + values.m_flFull);
            Vertex &vertex = s_aGrid[j * (GX + 1) + i];
            vertex.m_flX = -g_flSideRoom + u * flAcross;
            vertex.m_flY = v * 480;
            float flNx, flNy;
            NormalAt(u * TILE + flScroll, v * TILE * 0.75f + flScroll, flNx, flNy);
            float flBend = values.m_flWave * BEND * flArea;
            // The texture's rows run up from the bottom; the screen's down from the top.
            vertex.m_flS = std::clamp(u + flNx * flBend, 0.0f, 1.0f) * BG_WIDTH;
            vertex.m_flT = (1.0f - std::clamp(v + flNy * flBend, 0.0f, 1.0f)) * BG_HEIGHT;
            float flShade = 1 - DARKEN * values.m_flVignette * flMask;
            for (int c = 0; c < 3; c++)
                vertex.m_aColour[c] = static_cast<uint8_t>(flShade * 255 + 0.5f);
            float flBlend = std::min(1.0f, flArea * BLEND_GAIN);
            vertex.m_aColour[3] = static_cast<uint8_t>(flBlend * 255 + 0.5f);
            g_aMoved[j * (GX + 1) + i][0] = -flNx * flBend * flBlend;
            g_aMoved[j * (GX + 1) + i][1] = -flNy * flBend * flBlend;
            vertex.m_u8Lift = static_cast<uint8_t>(std::min(1.0f, (values.m_flBright - 1) * flArea) * 255 + 0.5f);
            vertex.m_bUsed = flArea > 0.01f;
        }

    g_bBent = true;

    // The scene's state that Begin2D / End2D change and the 3D draws after do not all set (culling, the alpha test) is put back.
    bool bCulling = glIsEnabled(GL_CULL_FACE) == GL_TRUE, bAlphaTest = glIsEnabled(GL_ALPHA_TEST) == GL_TRUE;
    Begin2D();
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_TEXTURE_RECTANGLE_ARB);
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, g_Bg.m_Colour);
    // One draw from client arrays: the cells the effect touches, two triangles each (immediate mode costs a call a vertex).
    static float s_aPositions[(GX + 1) * (GY + 1)][2], s_aCoordinates[(GX + 1) * (GY + 1)][2];
    static uint8_t s_aColours[(GX + 1) * (GY + 1)][4], s_aLifts[(GX + 1) * (GY + 1)][4];
    static uint16_t s_aIndices[GX * GY * 6];
    int iCount = 0;
    for (int k = 0; k < (GX + 1) * (GY + 1); k++) {
        s_aPositions[k][0] = s_aGrid[k].m_flX;
        s_aPositions[k][1] = s_aGrid[k].m_flY;
        s_aCoordinates[k][0] = s_aGrid[k].m_flS;
        s_aCoordinates[k][1] = s_aGrid[k].m_flT;
        std::memcpy(s_aColours[k], s_aGrid[k].m_aColour, 4);
        s_aLifts[k][0] = s_aLifts[k][1] = s_aLifts[k][2] = s_aGrid[k].m_u8Lift;
        s_aLifts[k][3] = 255;
    }
    for (int j = 0; j < GY; j++)
        for (int i = 0; i < GX; i++) {
            int a = j * (GX + 1) + i, b = a + 1, c = a + GX + 2, d = a + GX + 1;
            if (!s_aGrid[a].m_bUsed && !s_aGrid[b].m_bUsed && !s_aGrid[c].m_bUsed && !s_aGrid[d].m_bUsed)
                continue;  // the middle, where the effect is nothing
            const int aCell[6] = {a, b, c, a, c, d};
            for (int k : aCell)
                s_aIndices[iCount++] = static_cast<uint16_t>(k);
        }
    if (iCount > 0) {
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glEnableClientState(GL_COLOR_ARRAY);
        glVertexPointer(2, GL_FLOAT, 0, s_aPositions);
        glTexCoordPointer(2, GL_FLOAT, 0, s_aCoordinates);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, s_aColours);
        glDrawRangeElements(GL_TRIANGLES, 0, (GX + 1) * (GY + 1) - 1, iCount, GL_UNSIGNED_SHORT, s_aIndices);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        // BrightScale: the picture times (1 + (BrightScale - 1) x the area) where the effect shows, as dst + dst x lift.
        glDisable(GL_TEXTURE_RECTANGLE_ARB);
        glBlendFunc(GL_DST_COLOR, GL_ONE);
        glColorPointer(4, GL_UNSIGNED_BYTE, 0, s_aLifts);
        glDrawRangeElements(GL_TRIANGLES, 0, (GX + 1) * (GY + 1) - 1, iCount, GL_UNSIGNED_SHORT, s_aIndices);
        glDisableClientState(GL_COLOR_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
    }
    glDisable(GL_TEXTURE_RECTANGLE_ARB);
    glEnable(GL_TEXTURE_2D);
    End2D();
    if (bCulling)
        glEnable(GL_CULL_FACE);
    if (bAlphaTest)
        glEnable(GL_ALPHA_TEST);
    std::snprintf(g_szDebug, sizeof(g_szDebug), "drunk L%d bg %d", ShownLevel(), g_Bg.m_iRefreshes);
}

void BentQuad(const float *pflViewProjection, float flLeft, float flTop, float flRight, float flBottom, float z, float *pflBox)
{
    if (pflBox != nullptr) {
        pflBox[0] = pflBox[1] = 1;
        pflBox[2] = pflBox[3] = 0;
    }
    constexpr int CELLS = 16;
    const float *m = pflViewProjection;
    int iCells = g_bBent ? CELLS : 1;
    auto corner = [&](int i, int j) {
        float s = static_cast<float>(i) / static_cast<float>(iCells), t = static_cast<float>(j) / static_cast<float>(iCells);
        float x = flLeft + (flRight - flLeft) * s, y = flTop + (flBottom - flTop) * t;
        glTexCoord2f(s, t);
        float w = m[3] * x + m[7] * y + m[11] * z + m[15];
        if (w > 0.01f) {
            float u = 0.5f + 0.5f * (m[0] * x + m[4] * y + m[8] * z + m[12]) / w, v = 0.5f - 0.5f * (m[1] * x + m[5] * y + m[9] * z + m[13]) / w;
            if (g_bBent) {
                float flDu, flDv;
                MovedAt(u, v, flDu, flDv);
                MovedAt(u + flDu, v + flDv, flDu, flDv);  // (the bend is the one of the place it comes to)
                x += 2 * flDu * w / m[0];
                y -= 2 * flDv * w / m[5];
                u += flDu;
                v += flDv;
            }
            if (pflBox != nullptr) {
                pflBox[0] = std::min(pflBox[0], u);
                pflBox[1] = std::min(pflBox[1], v);
                pflBox[2] = std::max(pflBox[2], u);
                pflBox[3] = std::max(pflBox[3], v);
            }
        }
        glVertex3f(x, y, z);
    };
    for (int j = 0; j < iCells; j++) {
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= iCells; i++) {
            corner(i, j + 1);
            corner(i, j);
        }
        glEnd();
    }
}

const char *Debug() { return g_szDebug; }

} // namespace drunk
