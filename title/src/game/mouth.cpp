// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "game/mouth.hpp"

#include <GL/gl.h>
#include <SDL3/SDL.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "system/audio.hpp"
#include "graphics/drunk.hpp"
#include "graphics/ui.hpp"

namespace mouth {
namespace {
constexpr int SIZE = 64, FRAMES = 48;
constexpr float SOURCE_W = 3840, SOURCE_H = 2160;

// As the file has them.
struct Shape {
    uint16_t m_u16X, m_u16W, m_u16H, m_u16Unused;
    uint16_t m_aY[FRAMES];
    uint8_t m_aPicture[FRAMES];
};
struct Clip {
    char m_szName[8];
    Shape m_aShapes[2];  // small, large
};
static_assert(sizeof(Shape) == 8 + 3 * FRAMES && sizeof(Clip) == 8 + 2 * sizeof(Shape));

std::vector<Clip> g_Clips;
std::vector<GLuint> g_Textures;
std::map<std::string, std::vector<uint16_t>> g_Lines;  // the changes: hundredths of a second << 2 | the shape from then on (0 closed)
bool g_bFailed = false;

bool Load()
{
    if (!g_Textures.empty() || g_bFailed)
        return !g_bFailed;
    audio::LockDisc();
    SDL_IOStream *pIn = SDL_IOFromFile(DataPath("mouth.bin").c_str(), "rb");
    auto read = [pIn](void *pTo, size_t nBytes) { return SDL_ReadIO(pIn, pTo, nBytes) == nBytes; };
    char szMagic[4];
    uint32_t aCounts[3] = {};
    bool bOk = pIn != nullptr && read(szMagic, 4) && std::memcmp(szMagic, "MTH1", 4) == 0 && read(aCounts, sizeof aCounts) && aCounts[0] <= 64 && aCounts[1] <= 16 && aCounts[2] <= 1000;
    std::vector<uint8_t> pixels(SIZE * SIZE * 4);
    for (uint32_t i = 0; bOk && i < aCounts[0]; i++) {
        bOk = read(pixels.data(), pixels.size());
        GLuint texture = 0;
        glGenTextures(1, &texture);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        g_Textures.push_back(texture);
    }
    if (bOk) {
        g_Clips.resize(aCounts[1]);
        bOk = read(g_Clips.data(), g_Clips.size() * sizeof(Clip));
        for (const Clip &clip : g_Clips)
            for (const Shape &shape : clip.m_aShapes)
                for (uint8_t u8Picture : shape.m_aPicture)
                    bOk = bOk && u8Picture < g_Textures.size();
    }
    if (g_Lines.empty())  // (they stay when the pictures go)
        for (uint32_t i = 0; bOk && i < aCounts[2]; i++) {
            char szName[41] = {};
            uint32_t u32Count = 0;
            bOk = read(szName, 40) && read(&u32Count, 4) && u32Count < 4096;
            if (bOk) {
                std::vector<uint16_t> &changes = g_Lines[szName];
                changes.resize(u32Count);
                bOk = read(changes.data(), u32Count * 2);
            }
        }
    if (pIn != nullptr)
        SDL_CloseIO(pIn);
    audio::UnlockDisc();
    if (!bOk) {
        std::printf("mouth: data/mouth.bin is missing or wrong: no lip sync\n");
        Free();
        g_bFailed = true;
    }
    return bOk;
}

// The shape of the line that sounds now: 0 closed, 1 small, 2 large.
int ShapeNow()
{
#ifdef MOUTH_TEST
    return static_cast<int>(SDL_GetTicks() / 1000 % 3);
#endif
    std::string name;
    float flSeconds = audio::Speaking(name);
    auto line = flSeconds >= 0 ? g_Lines.find(name) : g_Lines.end();
    if (line == g_Lines.end())
        return 0;
    int iShape = 0;
    for (uint16_t u16Change : line->second) {
        if (static_cast<float>(u16Change >> 2) > flSeconds * 100)
            break;
        iShape = u16Change & 3;
    }
    return iShape < 3 ? iShape : 0;
}
} // namespace

void Preload() { Load(); }

void Draw(const float *pflViewProjection, const char *pszName, int iFrame, float flLeft, float flTop, float flWidth, float flHeight, float z)
{
    if (!Load())
        return;
    const Clip *pClip = nullptr;
    for (const Clip &c : g_Clips)
        if (std::strncmp(c.m_szName, pszName, sizeof c.m_szName) == 0)
            pClip = &c;
    int iNow = pClip != nullptr ? ShapeNow() : 0;
    if (iNow == 0)
        return;
    const Shape &shape = pClip->m_aShapes[iNow - 1];
    iFrame = (iFrame % FRAMES + FRAMES) % FRAMES;
    float flX0 = flLeft + static_cast<float>(shape.m_u16X) / SOURCE_W * flWidth, flX1 = flX0 + static_cast<float>(shape.m_u16W) / SOURCE_W * flWidth;
    float flY0 = flTop - static_cast<float>(shape.m_aY[iFrame]) / SOURCE_H * flHeight, flY1 = flY0 - static_cast<float>(shape.m_u16H) / SOURCE_H * flHeight;
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.02f);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);  // (premultiplied)
    glDepthMask(GL_FALSE);
    glEnable(GL_POLYGON_OFFSET_FILL);  // it lies in her picture's own plane
    glPolygonOffset(-1, -4);
    glBindTexture(GL_TEXTURE_2D, g_Textures[shape.m_aPicture[iFrame]]);
    drunk::BentQuad(pflViewProjection, flX0, flY0, flX1, flY1, z);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void Free()
{
    if (!g_Textures.empty())
        glDeleteTextures(static_cast<GLsizei>(g_Textures.size()), g_Textures.data());
    g_Textures.clear();
    g_Clips.clear();
}

} // namespace mouth
