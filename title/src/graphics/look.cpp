// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "graphics/look.hpp"
#include "maths.hpp"
#include "graphics/screen.hpp"

#include "system/audio.hpp"

#include <GL/gl.h>
#include <GL/glext.h>
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "graphics/post.hpp"
#include "graphics/ui.hpp"

namespace look {
namespace {
constexpr int SIZE = 32, SMALL = 16, TABLE_BYTES = SIZE * SIZE * SIZE * 4, SMALL_BYTES = SMALL * SMALL * SMALL * 4, SMOKE_W = 256, SMOKE_H = 128, GRAIN = 128, EDGE = 256;
constexpr int COLUMNS = 32, ROWS = 18, WEIGHTS = (COLUMNS + 1) * (ROWS + 1);  // the grid the weights are on, and the warps
constexpr float TURN = static_cast<float>(2 * M_PI);
// Smoke at level 2 and Smoke2 at levels 3 and 4 (make_look.py prints them), walking and in a match: the tint x the amount at the picture's
// brightest; the picture's mean there; how fast it warps and how far.
constexpr float SMOKE_TINT[3][2][3] = {{{0.1065f, 0.0060f, 0.0253f}, {0.1065f, 0.0060f, 0.0253f}},
                                       {{0.0837f, 0.0101f, 0.0555f}, {0.1942f, 0.0110f, 0.0461f}},
                                       {{0.1535f, 0.0244f, 0.1325f}, {0, 0, 0}}};
constexpr float SMOKE_MEAN = 0.3566f, SMOKE_SPEED = 0.5f, SMOKE_WARP = 0.07f;
constexpr float SMOKE2_MASK[4] = {0.497f, 0.47f, 0.42f, 0.62f}, SMOKE2_CUT = 0.35f, SMOKE2_BEHIND = -2.5f;  // its ellipse; the depth it starts at
constexpr float EDGE_SPEED = 0.28f, EDGE_WARP = 0.018f, EDGE_PULSE = 0.2f;
constexpr float MOSAIC_ELLIPSE[4] = {0.5156f, 0.5111f, 0.3229f, 0.4444f}, MOSAIC_FEATHER = 0.5f;
constexpr int MOSAIC_TALL = 54;  // 20 of 1080 lines each

// The tables in the file, from each level's first (walking, in a match): the place's, then Femme's.
enum { TABLE_PLACE, TABLE_FEMME, TABLE_MOST };
constexpr int FIRST[3][2] = {{2, 0}, {6, 4}, {8, 8}}, ALL = 10;

// The stencil's values while the scene is drawn.
enum { MARK_NONE, MARK_OTHER, MARK_FEMME, MARK_FRONT, MARK_GLASSES };

GLuint g_aTables[TABLE_MOST] = {}, g_Smoke = 0, g_Grain = 0, g_Edge = 0, g_Mosaic = 0, g_MosaicTarget = 0, g_Plain = 0, g_PlainTarget = 0, g_Overlaid = 0, g_OverlaidTarget = 0;
int g_iShownLevel = 0, g_iMosaicWide = 0;
bool g_bShownMatch = false, g_bShownLarge = false, g_bSplit = false;
bool g_bFemmeMarked = false;  // a part of this frame was hers
bool g_bStraight = false;     // this frame's passes go to the screen, not into the plain picture

// A part of the screen, in fractions of it.
struct Area {
    float m_flLeft = 1, m_flTop = 1, m_flRight = 0, m_flBottom = 0;

    bool Empty() const { return m_flRight <= m_flLeft; }
    void Add(const float flBox[4])
    {
        m_flLeft = std::min(m_flLeft, flBox[0]);
        m_flTop = std::min(m_flTop, flBox[1]);
        m_flRight = std::max(m_flRight, flBox[2]);
        m_flBottom = std::max(m_flBottom, flBox[3]);
    }
};
Area g_FemmeArea, g_GlassesArea;

// The 2D view as a grid of cells. Its corners are arrays, for one draw call: glBegin takes about 3 microseconds a vertex on the console.
struct Grid {
    float m_aPlace[WEIGHTS][2];
    float m_aAt[3][WEIGHTS][2];  // the coordinates in the pictures on units 0 to 2
    float m_aColour[WEIGHTS][4];
    std::vector<uint16_t> m_Cells;  // four corners each, only the cells that show something
};
std::unique_ptr<Grid> g_OverlayGrid, g_BesideGrid, g_SmokeGrid, g_EdgeGrid, g_MosaicGrid;  // (g_BesideGrid: the cells the overlay leaves as they are)

// Where the picture of the edges has anything: how many of its blocks do, in the rectangle from the first to each.
constexpr int BLOCK = 4, BLOCKS = EDGE / BLOCK;
std::vector<uint16_t> g_EdgeBlocks;

void Free()
{
    for (GLuint *pTarget : {&g_MosaicTarget, &g_PlainTarget, &g_OverlaidTarget}) {
        if (*pTarget != 0)
            glDeleteFramebuffersEXT(1, pTarget);
        *pTarget = 0;
    }
    for (GLuint &table : g_aTables) {
        if (table != 0)
            glDeleteTextures(1, &table);
        table = 0;
    }
    for (GLuint *pTexture : {&g_Smoke, &g_Grain, &g_Edge, &g_Mosaic, &g_Plain, &g_Overlaid}) {
        if (*pTexture != 0)
            glDeleteTextures(1, pTexture);
        *pTexture = 0;
    }
    for (std::unique_ptr<Grid> *grid : {&g_OverlayGrid, &g_BesideGrid, &g_SmokeGrid, &g_EdgeGrid, &g_MosaicGrid})
        grid->reset();
    std::vector<uint16_t>().swap(g_EdgeBlocks);
    g_bSplit = false;
}

void Picture(GLuint &texture, GLint format, GLenum from, int iWide, int iTall, const uint8_t *pu8Pixels, GLint filter, GLint wrap)
{
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    glTexImage2D(GL_TEXTURE_2D, 0, format, iWide, iTall, 0, from, GL_UNSIGNED_BYTE, pu8Pixels);
}

// A picture to draw into, without antialiasing.
void Target(GLuint &texture, GLuint &target, int iWide, int iTall)
{
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, texture);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_RGBA8, iWide, iTall, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
    glGenFramebuffersEXT(1, &target);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, target);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_RECTANGLE_ARB, texture, 0);
    GLenum status = glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE_EXT) {
        std::printf("look: a %d x %d framebuffer is not complete (0x%x)\n", iWide, iTall, status);
        glDeleteFramebuffersEXT(1, &target);
        glDeleteTextures(1, &texture);
        target = texture = 0;
    }
}

// each(corner, u, v) sets a corner's coordinates and colour, u and v from the top left.
template <typename Each> void SetCorners(Grid &grid, Each each)
{
    for (int iCorner = 0; iCorner < WEIGHTS; iCorner++)
        each(iCorner, static_cast<float>(iCorner % (COLUMNS + 1)) / COLUMNS, static_cast<float>(iCorner / (COLUMNS + 1)) / ROWS);
}

// The cells where shows(its four corners) is true.
template <typename Shows> void SetCells(Grid &grid, Shows shows)
{
    grid.m_Cells.clear();
    for (int iRow = 0; iRow < ROWS; iRow++)
        for (int iColumn = 0; iColumn < COLUMNS; iColumn++) {
            const int iFirst = iRow * (COLUMNS + 1) + iColumn;
            const int aCorners[4] = {iFirst, iFirst + 1, iFirst + COLUMNS + 2, iFirst + COLUMNS + 1};
            if (!shows(aCorners))
                continue;
            for (int iCorner : aCorners)
                grid.m_Cells.push_back(static_cast<uint16_t>(iCorner));
        }
}

std::unique_ptr<Grid> MakeGrid()
{
    auto grid = std::make_unique<Grid>();
    SetCorners(*grid, [&](int iCorner, float u, float v) {
        grid->m_aPlace[iCorner][0] = -g_flSideRoom + u * (640 + 2 * g_flSideRoom);
        grid->m_aPlace[iCorner][1] = v * 480;
        std::fill_n(grid->m_aColour[iCorner], 4, 1.0f);
        for (auto &unit : grid->m_aAt) {  // (a target's pixels, its rows up from the bottom; where a pass has others, it sets them)
            unit[iCorner][0] = u * screen::WIDE;
            unit[iCorner][1] = (1 - v) * screen::TALL;
        }
    });
    SetCells(*grid, [](const int *) { return true; });
    return grid;
}

// Only the cells with a corner whose colour's channel is above a limit: the others would add nothing.
void LeaveOut(Grid &grid, int iChannel, float flLimit)
{
    SetCells(grid, [&](const int *piCorners) { return std::any_of(piCorners, piCorners + 4, [&](int iCorner) { return grid.m_aColour[iCorner][iChannel] > flLimit; }); });
}

void DrawGrid(const Grid &grid, int iUnits)
{
    if (grid.m_Cells.empty())
        return;
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(2, GL_FLOAT, 0, grid.m_aPlace);
    glEnableClientState(GL_COLOR_ARRAY);
    glColorPointer(4, GL_FLOAT, 0, grid.m_aColour);
    for (int iUnit = 0; iUnit < iUnits; iUnit++) {
        glClientActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + iUnit));
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glTexCoordPointer(2, GL_FLOAT, 0, grid.m_aAt[iUnit]);
    }
    glDrawRangeElements(GL_QUADS, 0, WEIGHTS - 1, static_cast<GLsizei>(grid.m_Cells.size()), GL_UNSIGNED_SHORT, grid.m_Cells.data());
    for (int iUnit = iUnits - 1; iUnit >= 0; iUnit--) {
        glClientActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + iUnit));
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    }
    glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glColor4f(1, 1, 1, 1);
}

void MakeOverlayGrid(const uint8_t (*u8Moves)[3])
{
    g_OverlayGrid = MakeGrid();
    g_BesideGrid = MakeGrid();
    for (int iCorner = 0; iCorner < WEIGHTS; iCorner++)
        for (int c = 0; c < 3; c++)
            g_OverlayGrid->m_aColour[iCorner][c] = static_cast<float>(u8Moves[iCorner][c]) / 255;
    auto changes = [u8Moves](const int *piCorners) {  // (a half is none: 127 or 128)
        return std::any_of(piCorners, piCorners + 4, [u8Moves](int iCorner) { return std::any_of(u8Moves[iCorner], u8Moves[iCorner] + 3, [](uint8_t u8Move) { return u8Move != 127 && u8Move != 128; }); });
    };
    SetCells(*g_OverlayGrid, changes);
    SetCells(*g_BesideGrid, [&](const int *piCorners) { return !changes(piCorners); });
}

// The smoke's tint; in level 3's matches only in an ellipse.
void MakeSmokeGrid(const float *pflTint, bool bEllipse)
{
    g_SmokeGrid = MakeGrid();
    SetCorners(*g_SmokeGrid, [&](int iCorner, float u, float v) {
        float k = 1;
        if (bEllipse) {
            float x = (u - SMOKE2_MASK[0]) / SMOKE2_MASK[2], y = (v - SMOKE2_MASK[1]) / SMOKE2_MASK[3];
            k = 1 - Smooth((std::sqrt(x * x + y * y) - SMOKE2_CUT) / (1 - SMOKE2_CUT));
        }
        for (int c = 0; c < 3; c++)
            g_SmokeGrid->m_aColour[iCorner][c] = pflTint[c] * k;
    });
    LeaveOut(*g_SmokeGrid, 0, 0);
}

// The mosaic, growing in outside an ellipse.
void MakeMosaicGrid()
{
    g_MosaicGrid = MakeGrid();
    SetCorners(*g_MosaicGrid, [](int iCorner, float u, float v) {
        g_MosaicGrid->m_aAt[0][iCorner][0] = u * static_cast<float>(g_iMosaicWide);
        g_MosaicGrid->m_aAt[0][iCorner][1] = (1 - v) * MOSAIC_TALL;
#ifndef MASK_TEST  // (there the mosaic is at its full everywhere it may be)
        float x = (u - MOSAIC_ELLIPSE[0]) / MOSAIC_ELLIPSE[2], y = (v - MOSAIC_ELLIPSE[1]) / MOSAIC_ELLIPSE[3];
        g_MosaicGrid->m_aColour[iCorner][3] = Smooth((std::sqrt(x * x + y * y) - (1 - MOSAIC_FEATHER)) / (2 * MOSAIC_FEATHER));
#endif
    });
    LeaveOut(*g_MosaicGrid, 3, 0);
}

// From the picture of the edges: which blocks have a texel with something, or lie beside one (the filter mixes neighbours).
void CountEdgeBlocks(const uint8_t *pu8Pixels)
{
    std::vector<uint8_t> used(BLOCKS * BLOCKS);
    for (int y = 0; y < EDGE; y++)
        for (int x = 0; x < EDGE; x++) {
            const uint8_t *p = pu8Pixels + (y * EDGE + x) * 4;
            if (std::max({p[0], p[1], p[2], p[3]}) == 0)
                continue;
            for (int iBeside = 0; iBeside < 9; iBeside++) {
                int iNearX = std::clamp(x + iBeside % 3 - 1, 0, EDGE - 1), iNearY = std::clamp(y + iBeside / 3 - 1, 0, EDGE - 1);
                used[static_cast<size_t>(iNearY / BLOCK * BLOCKS + iNearX / BLOCK)] = 1;
            }
        }
    g_EdgeBlocks.assign((BLOCKS + 1) * (BLOCKS + 1), 0);
    auto sum = [](int x, int y) -> uint16_t & { return g_EdgeBlocks[static_cast<size_t>(y * (BLOCKS + 1) + x)]; };
    for (int y = 0; y < BLOCKS; y++)
        for (int x = 0; x < BLOCKS; x++)
            sum(x + 1, y + 1) = static_cast<uint16_t>(sum(x, y + 1) + sum(x + 1, y) - sum(x, y) + used[static_cast<size_t>(y * BLOCKS + x)]);
}

// Whether the picture of the edges has anything between these corners' coordinates on one unit.
bool EdgeShows(const float (*flAt)[2], const int *piCorners)
{
    float aLow[2] = {flAt[piCorners[0]][0], flAt[piCorners[0]][1]}, aHigh[2] = {aLow[0], aLow[1]};
    for (int i = 1; i < 4; i++)
        for (int k = 0; k < 2; k++) {
            aLow[k] = std::min(aLow[k], flAt[piCorners[i]][k]);
            aHigh[k] = std::max(aHigh[k], flAt[piCorners[i]][k]);
        }
    auto block = [](float flCoordinate) { return std::clamp(static_cast<int>(std::floor(flCoordinate * BLOCKS)), 0, BLOCKS - 1); };
    const int iX0 = block(aLow[0]), iY0 = block(aLow[1]), iX1 = block(aHigh[0]) + 1, iY1 = block(aHigh[1]) + 1;
    auto sum = [](int x, int y) { return static_cast<int>(g_EdgeBlocks[static_cast<size_t>(y * (BLOCKS + 1) + x)]); };
    return sum(iX1, iY1) - sum(iX0, iY1) - sum(iX1, iY0) + sum(iX0, iY0) > 0;
}

bool Read(int iLevel, bool bMatch)
{
    audio::DiscLock lock;
    SDL_IOStream *pFile = SDL_IOFromFile(DataPath("look.bin").c_str(), "rb");
    if (pFile == nullptr) {
        std::printf("look: data/look.bin did not open\n");
        return false;
    }
    auto part = [pFile](std::vector<uint8_t> &data, Sint64 at, size_t nBytes) {
        data.resize(nBytes);
        return SDL_SeekIO(pFile, at, SDL_IO_SEEK_SET) >= 0 && SDL_ReadIO(pFile, data.data(), nBytes) == nBytes;
    };
    constexpr Sint64 SMOKE_AT = Sint64{ALL} * TABLE_BYTES, GRAIN_AT = SMOKE_AT + SMOKE_W * SMOKE_H, EDGE_AT = GRAIN_AT + GRAIN * GRAIN * 4,
                     WEIGHTS_AT = EDGE_AT + EDGE * EDGE * 4, SMALL_AT = WEIGHTS_AT + WEIGHTS * 3 * 2;
    bool bRead = true;
    std::vector<uint8_t> data;
    for (int iWhich = 0; iWhich < TABLE_MOST && bRead; iWhich++) {
        const Sint64 number = FIRST[iLevel - 2][bMatch ? 1 : 0] + iWhich;
        const bool bLarge = g_bLargeTables || (iLevel == 4 && iWhich != TABLE_FEMME);
        const int iSize = bLarge ? SIZE : SMALL;
        bRead = bLarge ? part(data, number * TABLE_BYTES, TABLE_BYTES) : part(data, SMALL_AT + number * SMALL_BYTES, SMALL_BYTES);
        glGenTextures(1, &g_aTables[iWhich]);
        glBindTexture(GL_TEXTURE_3D, g_aTables[iWhich]);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        for (GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
            glTexParameteri(GL_TEXTURE_3D, wrap, GL_CLAMP_TO_EDGE);
        glTexImage3D(GL_TEXTURE_3D, 0, GL_RGBA8, iSize, iSize, iSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, data.data());
    }
    g_bSplit = bRead;
    if (!(bMatch && iLevel == 4) && bRead) {
        bRead = part(data, SMOKE_AT, SMOKE_W * SMOKE_H);
        Picture(g_Smoke, GL_LUMINANCE8, GL_LUMINANCE, SMOKE_W, SMOKE_H, data.data(), GL_LINEAR, GL_CLAMP_TO_EDGE);
        MakeSmokeGrid(SMOKE_TINT[iLevel - 2][bMatch ? 1 : 0], iLevel == 3 && bMatch);
    }
    if (iLevel == 2 && bRead) {
        bRead = part(data, GRAIN_AT, GRAIN * GRAIN * 4);
        Picture(g_Grain, GL_RGBA8, GL_RGBA, GRAIN, GRAIN, data.data(), GL_NEAREST, GL_REPEAT);
    }
    if (bMatch && iLevel == 3 && bRead) {
        bRead = part(data, EDGE_AT, EDGE * EDGE * 4);
        Picture(g_Edge, GL_RGBA8, GL_RGBA, EDGE, EDGE, data.data(), GL_LINEAR, GL_CLAMP_TO_EDGE);
        CountEdgeBlocks(data.data());
        g_EdgeGrid = MakeGrid();
    }
    if (iLevel >= 3 && bRead) {
        bRead = part(data, WEIGHTS_AT + (iLevel - 3) * WEIGHTS * 3, WEIGHTS * 3);
        MakeOverlayGrid(reinterpret_cast<const uint8_t(*)[3]>(data.data()));
        Target(g_Overlaid, g_OverlaidTarget, screen::WIDE, screen::TALL);
    }
    if (bMatch && iLevel == 4 && bRead) {
        Target(g_Mosaic, g_MosaicTarget, g_iMosaicWide = g_flSideRoom > 0 ? 96 : 72, MOSAIC_TALL);  // a pixel a block
        MakeMosaicGrid();
    }
    if (bRead)
        Target(g_Plain, g_PlainTarget, screen::WIDE, screen::TALL);
    SDL_CloseIO(pFile);
    if (!bRead)
        std::printf("look: data/look.bin is too short\n");
    return bRead;
}

// A quad over the 2D view or a part of it, its texture coordinates the target's pixels (its rows run up from the bottom).
void Whole(float flLeft = 0, float flTop = 0, float flRight = 1, float flBottom = 1)
{
    glBegin(GL_QUADS);
    for (const auto &c : {std::pair{flLeft, flTop}, std::pair{flRight, flTop}, std::pair{flRight, flBottom}, std::pair{flLeft, flBottom}}) {
        glMultiTexCoord2f(GL_TEXTURE0, c.first * screen::WIDE, (1 - c.second) * screen::TALL);
        glVertex2f(-g_flSideRoom + c.first * (640 + 2 * g_flSideRoom), c.second * 480);
    }
    glEnd();
}

// The part of it something was drawn in; all of it for an empty one.
void Over(const Area &area)
{
    constexpr float ROOM = 0.01f;
    if (area.Empty())
        Whole();
    else
        Whole(std::max(0.0f, area.m_flLeft - ROOM), std::max(0.0f, area.m_flTop - ROOM), std::min(1.0f, area.m_flRight + ROOM), std::min(1.0f, area.m_flBottom + ROOM));
}

void In(GLenum stage, GLenum portion, GLenum variable, GLenum input, GLenum mapping, GLenum component)
{
    glCombinerInputNV(stage, portion, variable, input, mapping, component);
}

void Out(GLenum stage, GLenum portion, GLenum ab, GLenum sum, GLenum scale = GL_NONE)
{
    glCombinerOutputNV(stage, portion, ab, GL_DISCARD_NV, sum, scale, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
}

// The final combiner's colour is a x b + d, its alpha g's.
void Final(GLenum a, GLenum b, GLenum d, GLenum g)
{
    glFinalCombinerInputNV(GL_VARIABLE_A_NV, a, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glFinalCombinerInputNV(GL_VARIABLE_B_NV, b, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glFinalCombinerInputNV(GL_VARIABLE_D_NV, d, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    for (GLenum variable : {GL_VARIABLE_C_NV, GL_VARIABLE_E_NV, GL_VARIABLE_F_NV})
        glFinalCombinerInputNV(variable, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glFinalCombinerInputNV(GL_VARIABLE_G_NV, g, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
}

// The marks in the target's alpha: 1 is Femme, a half the "other" part (level 3: what is behind her; level 4: the scoreboard), 0 the rest. Level 4's
// glasses are three quarters: they get half of Femme's table, which is nearly the picture itself, as the PC gives them half of the look.
// spare0's alpha gets the other part's, 4 a (1 - a): 1 at a half and 0 at both ends.
void OtherPart(GLenum stage, GLenum unit)
{
    In(stage, GL_ALPHA, GL_VARIABLE_A_NV, unit, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
    In(stage, GL_ALPHA, GL_VARIABLE_B_NV, unit, GL_UNSIGNED_INVERT_NV, GL_ALPHA);
    Out(stage, GL_ALPHA, GL_SPARE0_NV, GL_DISCARD_NV, GL_SCALE_BY_FOUR_NV);
}

// Level 3's pink of the windows and level 4's coloured blobs over the picture before the place's table, as the PC has them: the "overlay" blend of a
// colour by its alpha, which is c + min(c, 1 - c) x move, the move (-1 to 1) being alpha x (2 x colour - 1). It comes as the grid's colours, half
// being none.
void DrawOverlay()
{
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_RECTANGLE_ARB);
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, post::Colour());
    glEnable(GL_REGISTER_COMBINERS_NV);
    glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, 3);
    auto colour = [](GLenum stage, GLenum variable, GLenum input, GLenum mapping) { In(stage, GL_RGB, variable, input, mapping, GL_RGB); };
    auto one = [&](GLenum stage, GLenum variable) { colour(stage, variable, GL_ZERO, GL_UNSIGNED_INVERT_NV); };
    // spare0 = 2 c - 1
    colour(GL_COMBINER0_NV, GL_VARIABLE_A_NV, GL_TEXTURE0_ARB, GL_EXPAND_NORMAL_NV);
    one(GL_COMBINER0_NV, GL_VARIABLE_B_NV);
    colour(GL_COMBINER0_NV, GL_VARIABLE_C_NV, GL_ZERO, GL_UNSIGNED_IDENTITY_NV);
    colour(GL_COMBINER0_NV, GL_VARIABLE_D_NV, GL_ZERO, GL_UNSIGNED_IDENTITY_NV);
    Out(GL_COMBINER0_NV, GL_RGB, GL_SPARE0_NV, GL_DISCARD_NV);
    // spare1 = min(c, 1 - c) = c - max(0, 2 c - 1)
    colour(GL_COMBINER1_NV, GL_VARIABLE_A_NV, GL_TEXTURE0_ARB, GL_UNSIGNED_IDENTITY_NV);
    one(GL_COMBINER1_NV, GL_VARIABLE_B_NV);
    colour(GL_COMBINER1_NV, GL_VARIABLE_C_NV, GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV);
    colour(GL_COMBINER1_NV, GL_VARIABLE_D_NV, GL_ZERO, GL_EXPAND_NORMAL_NV);
    Out(GL_COMBINER1_NV, GL_RGB, GL_DISCARD_NV, GL_SPARE1_NV);
    // spare0 = c + spare1 x move
    colour(GL_COMBINER2_NV, GL_VARIABLE_A_NV, GL_TEXTURE0_ARB, GL_UNSIGNED_IDENTITY_NV);
    one(GL_COMBINER2_NV, GL_VARIABLE_B_NV);
    colour(GL_COMBINER2_NV, GL_VARIABLE_C_NV, GL_SPARE1_NV, GL_UNSIGNED_IDENTITY_NV);
    colour(GL_COMBINER2_NV, GL_VARIABLE_D_NV, GL_PRIMARY_COLOR_NV, GL_EXPAND_NORMAL_NV);
    Out(GL_COMBINER2_NV, GL_RGB, GL_DISCARD_NV, GL_SPARE0_NV);
    for (GLenum stage : {GL_COMBINER0_NV, GL_COMBINER1_NV, GL_COMBINER2_NV})
        Out(stage, GL_ALPHA, GL_DISCARD_NV, GL_DISCARD_NV);
    Final(GL_ZERO, GL_ZERO, GL_SPARE0_NV, GL_TEXTURE0_ARB);
    DrawGrid(*g_OverlayGrid, 1);
    glDisable(GL_REGISTER_COMBINERS_NV);
    glDisable(GL_TEXTURE_RECTANGLE_ARB);
}

// The state of a pass through a table, then what it leaves.
void BeginTables()
{
    // Unit 0: the picture. Units 1 to 3: its red, green and blue as the place in the table (three dot products with the axes).
    static const GLenum OPERATIONS[4] = {GL_TEXTURE_RECTANGLE_NV, GL_DOT_PRODUCT_NV, GL_DOT_PRODUCT_NV, GL_DOT_PRODUCT_TEXTURE_3D_NV};
    glDisable(GL_TEXTURE_2D);
    for (int iUnit = 0; iUnit < 4; iUnit++) {
        glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + iUnit));
        glTexEnvi(GL_TEXTURE_SHADER_NV, GL_SHADER_OPERATION_NV, static_cast<GLint>(OPERATIONS[iUnit]));
        if (iUnit > 0) {
            glMatrixMode(GL_TEXTURE);
            glPushMatrix();
            glLoadIdentity();
            glTexEnvi(GL_TEXTURE_SHADER_NV, GL_PREVIOUS_TEXTURE_INPUT_NV, GL_TEXTURE0_ARB);
            glMultiTexCoord3f(static_cast<GLenum>(GL_TEXTURE0 + iUnit), iUnit == 1 ? 1.0f : 0.0f, iUnit == 2 ? 1.0f : 0.0f, iUnit == 3 ? 1.0f : 0.0f);
        }
    }
    glEnable(GL_TEXTURE_3D);  // (unit 3)
    glActiveTexture(GL_TEXTURE0);
    glEnable(GL_TEXTURE_RECTANGLE_ARB);
    glEnable(GL_TEXTURE_SHADER_NV);
    glEnable(GL_REGISTER_COMBINERS_NV);
    glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, 1);
    Out(GL_COMBINER0_NV, GL_RGB, GL_DISCARD_NV, GL_DISCARD_NV);
    Final(GL_ZERO, GL_ZERO, GL_TEXTURE3_ARB, GL_SPARE0_NV);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void EndTables()
{
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_REGISTER_COMBINERS_NV);
    glDisable(GL_TEXTURE_SHADER_NV);
    glDisable(GL_TEXTURE_RECTANGLE_ARB);
    for (int iUnit = 3; iUnit >= 0; iUnit--) {
        glActiveTexture(static_cast<GLenum>(GL_TEXTURE0 + iUnit));
        glTexEnvi(GL_TEXTURE_SHADER_NV, GL_SHADER_OPERATION_NV, GL_NONE);
        if (iUnit == 3)
            glDisable(GL_TEXTURE_3D);
        if (iUnit > 0)
            glPopMatrix();
    }
    glMatrixMode(GL_MODELVIEW);
    glEnable(GL_BLEND);
    glEnable(GL_TEXTURE_2D);
}

// One of the tables, from here on, and the picture that goes through it.
void Through(int iWhich, GLuint picture)
{
    // The alpha: for the place's the grid's, for hers nothing but where the mark is 1 (2 x mark - 1).
    const bool bFemme = iWhich == TABLE_FEMME;
    In(GL_COMBINER0_NV, GL_ALPHA, GL_VARIABLE_A_NV, bFemme ? GL_TEXTURE0_ARB : GL_ZERO, bFemme ? GL_EXPAND_NORMAL_NV : GL_UNSIGNED_INVERT_NV, GL_ALPHA);
    In(GL_COMBINER0_NV, GL_ALPHA, GL_VARIABLE_B_NV, GL_PRIMARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
    Out(GL_COMBINER0_NV, GL_ALPHA, GL_SPARE0_NV, GL_DISCARD_NV);
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_3D, g_aTables[iWhich]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, picture);
    glColor4f(1, 1, 1, 1);
}

// Her table over an area, where the marks let more than least of it through.
void DrawHers(const Area &area, float flLeast)
{
    Through(TABLE_FEMME, post::Colour());
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, flLeast);
    Over(area);
    glDisable(GL_ALPHA_TEST);
}

// The picture through the tables: the place's over all of it, hers where she is.
void DrawTables()
{
    constexpr float WHOLLY = 0.9f, AT_ALL = 0.02f;  // (eight bits cannot hold a half: 127 or 128 of 255)
    if (g_aTables[TABLE_PLACE] == 0)
        return;
    const bool bHers = g_bFemmeMarked && g_aTables[TABLE_FEMME] != 0;
    const bool bGlasses = g_iShownLevel == 4 && g_bShownMatch && !g_GlassesArea.Empty() && g_aTables[TABLE_FEMME] != 0;  // they have a part of her table too
    const bool bHersFirst = bHers && g_bStraight;  // into the screen's depth as well, which is still empty: the place's leaves out what she covers
    BeginTables();
    glDisable(GL_BLEND);
    if (bHersFirst) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_ALWAYS);
        glDepthMask(GL_TRUE);
        DrawHers(g_FemmeArea, WHOLLY);
        glDepthMask(GL_FALSE);
        glDepthFunc(GL_LESS);
    }
    if (g_Overlaid != 0) {
        Through(TABLE_PLACE, g_Overlaid);
        DrawGrid(*g_OverlayGrid, 1);
        Through(TABLE_PLACE, post::Colour());
        DrawGrid(*g_BesideGrid, 1);
    } else {
        Through(TABLE_PLACE, post::Colour());
        Whole();
    }
    glEnable(GL_BLEND);
    if (bHers && !bHersFirst)
        DrawHers(g_FemmeArea, AT_ALL);
    if (bGlasses)
        DrawHers(g_GlassesArea, AT_ALL);
    glDisable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    EndTables();
}

#ifdef _DEBUG
bool g_bMeasuring = false;
std::string g_Measured;

// Times a pass over the whole screen of each kind, to see which part of the tables' is slow. What it draws is drawn over right after.
void TimePasses()
{
    constexpr int TIMES = 4;
    struct Timed {
        const char *m_pszName;
        GLuint m_aStamps[2];
    };
    std::vector<Timed> timed;
    auto time = [&](const char *pszName, GLuint target, auto draw) {
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, target);
        Timed one{pszName, {}};
        glGenQueries(2, one.m_aStamps);
        glQueryCounter(one.m_aStamps[0], GL_TIMESTAMP);
        for (int i = 0; i < TIMES; i++)
            draw();
        glQueryCounter(one.m_aStamps[1], GL_TIMESTAMP);
        timed.push_back(one);
    };
    // A table of any colours: the time is asked, not the picture.
    auto table = [](int iSize, GLint format, GLint filter) {
        GLuint made = 0;
        glGenTextures(1, &made);
        glBindTexture(GL_TEXTURE_3D, made);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MIN_FILTER, filter);
        glTexParameteri(GL_TEXTURE_3D, GL_TEXTURE_MAG_FILTER, filter);
        for (GLenum wrap : {GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T, GL_TEXTURE_WRAP_R})
            glTexParameteri(GL_TEXTURE_3D, wrap, GL_CLAMP_TO_EDGE);
        std::vector<uint8_t> any(static_cast<size_t>(iSize * iSize * iSize * 4), 128);
        glTexImage3D(GL_TEXTURE_3D, 0, format, iSize, iSize, iSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, any.data());
        return made;
    };
    const GLuint small = table(16, GL_RGBA8, GL_LINEAR), large = table(32, GL_RGBA8, GL_LINEAR), nearest = table(32, GL_RGBA8, GL_NEAREST),
                 half = table(16, GL_RGB5, GL_LINEAR);
    auto whole = [] { Whole(); };
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_RECTANGLE_ARB);
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, post::Colour());
    glColor4f(1, 1, 1, 1);
    time("copy", 0, whole);
    time("copy to a texture", g_PlainTarget, whole);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    time("blended copy", 0, whole);
    if (g_Overlaid != 0)
        time("overlay", g_OverlaidTarget, DrawOverlay);
    BeginTables();
    glDisable(GL_BLEND);
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, post::Colour());
    glColor4f(1, 1, 1, 1);
    auto through = [&](const char *pszName, GLuint used, GLuint target, auto draw) {
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_3D, used);
        glActiveTexture(GL_TEXTURE0);
        time(pszName, target, draw);
    };
    through("table 16", small, 0, whole);
    through("table 32", large, 0, whole);
    through("table 32 nearest", nearest, 0, whole);
    through("table 16 of 16 bits", half, 0, whole);
    through("table 16 to a texture", small, g_PlainTarget, whole);
    // The same pixel of the picture everywhere: the pipeline's own time, with next to nothing read from memory.
    glMatrixMode(GL_TEXTURE);
    glPushMatrix();
    glScalef(0, 0, 1);
    through("table 16 at one colour", small, 0, whole);
    glPopMatrix();
    EndTables();
    glFinish();
    g_Measured = "one pass over the screen, ms:";
    for (Timed &one : timed) {
        GLuint64 aTimes[2] = {};
        for (int i = 0; i < 2; i++)
            glGetQueryObjectui64v(one.m_aStamps[i], GL_QUERY_RESULT, &aTimes[i]);
        glDeleteQueries(2, one.m_aStamps);
        char szText[64];
        std::snprintf(szText, sizeof szText, " %s %.2f,", one.m_pszName, static_cast<double>(aTimes[1] - aTimes[0]) / 1e6 / TIMES);
        g_Measured += szText;
    }
    g_Measured.pop_back();
    for (GLuint made : {small, large, nearest, half})
        glDeleteTextures(1, &made);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
}
#endif

// The same picture on units 0 and 1, mixed by two weights: spare0 = picture 0 x one + picture 1 x two, and from the second stage on - less.
void Crossfade(GLuint texture, float flOne, float flTwo, float flLess, int iStages)
{
    const GLfloat aFirst[4] = {flOne, flOne, flOne, flOne}, aSecond[4] = {flTwo, flTwo, flTwo, flTwo}, aTaken[4] = {flLess, flLess, flLess, flLess};
    for (GLenum unit : {GL_TEXTURE1, GL_TEXTURE0}) {
        glActiveTexture(unit);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, texture);
    }
    glEnable(GL_REGISTER_COMBINERS_NV);
    glEnable(GL_PER_STAGE_CONSTANTS_NV);
    glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, iStages);
    glCombinerStageParameterfvNV(GL_COMBINER0_NV, GL_CONSTANT_COLOR0_NV, aFirst);
    glCombinerStageParameterfvNV(GL_COMBINER0_NV, GL_CONSTANT_COLOR1_NV, aSecond);
    glCombinerStageParameterfvNV(GL_COMBINER1_NV, GL_CONSTANT_COLOR0_NV, aTaken);
    for (GLenum portion : {GL_RGB, GL_ALPHA}) {
        In(GL_COMBINER0_NV, portion, GL_VARIABLE_A_NV, GL_TEXTURE0_ARB, GL_UNSIGNED_IDENTITY_NV, portion);
        In(GL_COMBINER0_NV, portion, GL_VARIABLE_B_NV, GL_CONSTANT_COLOR0_NV, GL_UNSIGNED_IDENTITY_NV, portion);
        In(GL_COMBINER0_NV, portion, GL_VARIABLE_C_NV, GL_TEXTURE1_ARB, GL_UNSIGNED_IDENTITY_NV, portion);
        In(GL_COMBINER0_NV, portion, GL_VARIABLE_D_NV, GL_CONSTANT_COLOR1_NV, GL_UNSIGNED_IDENTITY_NV, portion);
        Out(GL_COMBINER0_NV, portion, GL_DISCARD_NV, GL_SPARE0_NV);
    }
    In(GL_COMBINER1_NV, GL_RGB, GL_VARIABLE_A_NV, GL_SPARE0_NV, GL_SIGNED_IDENTITY_NV, GL_RGB);
    In(GL_COMBINER1_NV, GL_RGB, GL_VARIABLE_B_NV, GL_ZERO, GL_UNSIGNED_INVERT_NV, GL_RGB);
    In(GL_COMBINER1_NV, GL_RGB, GL_VARIABLE_C_NV, GL_CONSTANT_COLOR0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    In(GL_COMBINER1_NV, GL_RGB, GL_VARIABLE_D_NV, GL_ZERO, GL_EXPAND_NORMAL_NV, GL_RGB);
    Out(GL_COMBINER1_NV, GL_RGB, GL_DISCARD_NV, GL_SPARE0_NV);
    Out(GL_COMBINER1_NV, GL_ALPHA, GL_DISCARD_NV, GL_DISCARD_NV);
}

void CrossfadeDone()
{
    glDisable(GL_REGISTER_COMBINERS_NV);
    glDisable(GL_PER_STAGE_CONSTANTS_NV);
    glActiveTexture(GL_TEXTURE1);
    glDisable(GL_TEXTURE_2D);
    glActiveTexture(GL_TEXTURE0);
}

// The smoke, added: two copies of the picture pushed along a slow flow, each fading out before it starts over. In level 3's matches in an
// ellipse and behind Femme only.
void DrawSmoke(double dblSeconds)
{
    auto phase = [&](double dblRate, double dblPeriod) { return static_cast<float>(std::fmod(dblSeconds * SMOKE_SPEED * dblRate, dblPeriod)); };
    float flFirst = phase(1, 1), flSecond = std::fmod(flFirst + 0.5f, 1.0f), flSway = phase(0.7, 2 * M_PI), flSwing = phase(0.5, 2 * M_PI);
    float flOne = 1 - std::fabs(2 * flFirst - 1), flTwo = 1 - flOne, flLength = std::sqrt(flOne * flOne + flTwo * flTwo);
    flOne /= flLength;
    flTwo /= flLength;
    bool bBehind = g_iShownLevel == 3 && g_bShownMatch;
    Crossfade(g_Smoke, flOne, flTwo, SMOKE_MEAN * (flOne + flTwo - 1), bBehind ? 3 : 2);
    if (bBehind) {
        // Unit 2: the marks. Stage 2: spare0 x where it is behind her.
        glActiveTexture(GL_TEXTURE2);
        glEnable(GL_TEXTURE_RECTANGLE_ARB);
        glBindTexture(GL_TEXTURE_RECTANGLE_ARB, post::Colour());
        glActiveTexture(GL_TEXTURE0);
        OtherPart(GL_COMBINER1_NV, GL_TEXTURE2_ARB);
        In(GL_COMBINER2_NV, GL_RGB, GL_VARIABLE_A_NV, GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
        In(GL_COMBINER2_NV, GL_RGB, GL_VARIABLE_B_NV, GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
        Out(GL_COMBINER2_NV, GL_RGB, GL_SPARE0_NV, GL_DISCARD_NV);
        Out(GL_COMBINER2_NV, GL_ALPHA, GL_DISCARD_NV, GL_DISCARD_NV);
    }
    Final(GL_SPARE0_NV, GL_PRIMARY_COLOR_NV, GL_ZERO, GL_PRIMARY_COLOR_NV);
    glBlendFunc(GL_ONE, GL_ONE);
    float aAlong[COLUMNS + 1], aDown[ROWS + 1];  // the flow: its y by the column, its x by the row
    for (int i = 0; i <= COLUMNS; i++)
        aAlong[i] = std::sin(TURN * static_cast<float>(i) / COLUMNS - flSwing);
    for (int i = 0; i <= ROWS; i++)
        aDown[i] = std::sin(TURN * static_cast<float>(i) / ROWS + flSway);
    SetCorners(*g_SmokeGrid, [&](int iCorner, float u, float v) {
        const float x = SMOKE_WARP * aDown[iCorner / (COLUMNS + 1)], y = SMOKE_WARP * aAlong[iCorner % (COLUMNS + 1)];
        const float aAges[2] = {flFirst, flSecond};
        for (int iUnit = 0; iUnit < 2; iUnit++) {
            g_SmokeGrid->m_aAt[iUnit][iCorner][0] = u + aAges[iUnit] * x;
            g_SmokeGrid->m_aAt[iUnit][iCorner][1] = v + aAges[iUnit] * y;
        }
    });
    DrawGrid(*g_SmokeGrid, bBehind ? 3 : 2);
    if (bBehind) {
        glActiveTexture(GL_TEXTURE2);
        glDisable(GL_TEXTURE_RECTANGLE_ARB);
    }
    CrossfadeDone();
}

// Level 3's marbled edges: the picture swaying along the nearest edge (and a little across it), in two copies that change places.
void DrawEdges(double dblSeconds)
{
    auto at = [&](double dblRate) { return static_cast<float>(std::fmod(dblSeconds * EDGE_SPEED * dblRate, 2 * M_PI)); };
    float flTwo = 0.5f - 0.5f * std::cos(at(1.7)), flOne = 1 - flTwo, flLength = std::sqrt(flOne * flOne + flTwo * flTwo);
    float flPulse = 1 + EDGE_PULSE * std::sin(at(1.5)), flSlow = 4 * std::sin(at(1)), flRun = at(0.6), flBack = at(0.4);
    Crossfade(g_Edge, std::min(1.0f, flOne / flLength * flPulse), std::min(1.0f, flTwo / flLength * flPulse), 0, 1);
    Final(GL_ZERO, GL_ZERO, GL_SPARE0_NV, GL_SPARE0_NV);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(1, 1, 1, 1);
    SetCorners(*g_EdgeGrid, [&](int iCorner, float u, float v) {
        float k = Smooth((std::min(u, 1 - u) - std::min(v, 1 - v) + 0.08f) * 6.25f);  // 1 where the nearest edge is the top's or the bottom's
        float s = u * k + v * (1 - k);
        float flPush = flSlow + std::sin(2 * TURN * s + flRun), flAcross = 0.4f * std::sin(TURN * s - flBack);
        g_EdgeGrid->m_aAt[0][iCorner][0] = u + EDGE_WARP * (k * flPush + (1 - k) * flAcross);
        g_EdgeGrid->m_aAt[0][iCorner][1] = v + EDGE_WARP * ((1 - k) * flPush + k * flAcross);
        flPush = flSlow + 3 + std::sin(2 * TURN * s + flRun + 1.4f);
        flAcross = 0.4f * std::sin(TURN * s - flBack + 1.7f);
        g_EdgeGrid->m_aAt[1][iCorner][0] = u + EDGE_WARP * (k * flPush + (1 - k) * flAcross);
        g_EdgeGrid->m_aAt[1][iCorner][1] = v + EDGE_WARP * ((1 - k) * flPush + k * flAcross);
    });
    SetCells(*g_EdgeGrid, [](const int *piCorners) { return EdgeShows(g_EdgeGrid->m_aAt[0], piCorners) || EdgeShows(g_EdgeGrid->m_aAt[1], piCorners); });
    DrawGrid(*g_EdgeGrid, 2);
    CrossfadeDone();
}

// The grain: 2 x the screen x the noise about half grey, a texel a pixel.
void DrawGrain()
{
    glBindTexture(GL_TEXTURE_2D, g_Grain);
    glBlendFunc(GL_DST_COLOR, GL_SRC_COLOR);
    glColor4f(1, 1, 1, 1);
    glBegin(GL_QUADS);
    for (const auto &c : {std::pair{0.0f, 0.0f}, std::pair{1.0f, 0.0f}, std::pair{1.0f, 1.0f}, std::pair{0.0f, 1.0f}}) {
        glTexCoord2f(c.first * 640 / GRAIN, c.second * 480 / GRAIN);
        glVertex2f(-g_flSideRoom + c.first * (640 + 2 * g_flSideRoom), c.second * 480);
    }
    glEnd();
}

// Level 4's mosaic: the picture as it was before the tables, in blocks, growing in outside an ellipse; not on the scoreboard.
void DrawMosaic()
{
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_BLEND);
    glEnable(GL_TEXTURE_RECTANGLE_ARB);
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, post::Colour());
    glColor4f(1, 1, 1, 1);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, g_MosaicTarget);
    glViewport(0, 0, g_iMosaicWide, MOSAIC_TALL);
    Whole();
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, g_bStraight ? 0 : g_PlainTarget);
    glViewport(0, 0, screen::WIDE, screen::TALL);
    glActiveTexture(GL_TEXTURE1);
    glEnable(GL_TEXTURE_RECTANGLE_ARB);
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, post::Colour());
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, g_Mosaic);
    glEnable(GL_REGISTER_COMBINERS_NV);
    glEnable(GL_PER_STAGE_CONSTANTS_NV);
    glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, 2);
    static const GLfloat GAIN[4] = {0.1f, 0.1f, 0.1f, 1};  // (BasePreGain 1.1)
    glCombinerStageParameterfvNV(GL_COMBINER0_NV, GL_CONSTANT_COLOR0_NV, GAIN);
    In(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_A_NV, GL_TEXTURE0_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    In(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_B_NV, GL_ZERO, GL_UNSIGNED_INVERT_NV, GL_RGB);
    In(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_C_NV, GL_TEXTURE0_ARB, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    In(GL_COMBINER0_NV, GL_RGB, GL_VARIABLE_D_NV, GL_CONSTANT_COLOR0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    Out(GL_COMBINER0_NV, GL_RGB, GL_DISCARD_NV, GL_SPARE1_NV);
    OtherPart(GL_COMBINER0_NV, GL_TEXTURE1_ARB);
    Out(GL_COMBINER1_NV, GL_RGB, GL_DISCARD_NV, GL_DISCARD_NV);
    In(GL_COMBINER1_NV, GL_ALPHA, GL_VARIABLE_A_NV, GL_SPARE0_NV, GL_UNSIGNED_INVERT_NV, GL_ALPHA);
    In(GL_COMBINER1_NV, GL_ALPHA, GL_VARIABLE_B_NV, GL_PRIMARY_COLOR_NV, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
    Out(GL_COMBINER1_NV, GL_ALPHA, GL_SPARE0_NV, GL_DISCARD_NV);
    Final(GL_ZERO, GL_ZERO, GL_SPARE1_NV, GL_SPARE0_NV);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    DrawGrid(*g_MosaicGrid, 2);
    glDisable(GL_REGISTER_COMBINERS_NV);
    glDisable(GL_PER_STAGE_CONSTANTS_NV);
    glActiveTexture(GL_TEXTURE1);
    glDisable(GL_TEXTURE_RECTANGLE_ARB);
    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_TEXTURE_RECTANGLE_ARB);
    glEnable(GL_TEXTURE_2D);
}
} // namespace

bool g_bLargeTables = false;

bool Update(int iLevel, bool bMatch)
{
    if (iLevel < 2 || iLevel > 4)
        iLevel = 0;
    if (iLevel != g_iShownLevel || (iLevel != 0 && (bMatch != g_bShownMatch || g_bLargeTables != g_bShownLarge))) {
        g_iShownLevel = iLevel;
        g_bShownLarge = g_bLargeTables;
        g_bShownMatch = bMatch;
        Free();
        if (iLevel != 0 && !Read(iLevel, bMatch))
            Free();
    }
    g_FemmeArea = g_GlassesArea = Area{};
    g_bFemmeMarked = false;
    return g_aTables[0] != 0;
}

void FemmeBox(const float flBox[4]) { g_FemmeArea.Add(flBox); }
void GlassesBox(const float flBox[4]) { g_GlassesArea.Add(flBox); }

void Release()
{
    Free();
    g_iShownLevel = 0;
}

void Subject(Part part)
{
    if (!g_bSplit)
        return;
    if (part == Part::SEEN_THROUGH) {  // sparks and flames leave the marks of what they are over, as the PC's translucent materials do
        glDisable(GL_STENCIL_TEST);
        return;
    }
    int iMark = part == Part::FEMME ? MARK_FEMME : part == Part::PLACE ? MARK_NONE : MARK_FRONT;
    if (g_iShownLevel == 4 && part == Part::BOARD)
        iMark = MARK_OTHER;
    if (g_iShownLevel == 4 && part == Part::GLASSES)
        iMark = MARK_GLASSES;
    g_bFemmeMarked |= part == Part::FEMME;
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_ALWAYS, iMark, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
}

void SubjectsDone(const float *pflViewProjection)
{
    if (!g_bSplit || (!g_bShownMatch && !g_bFemmeMarked))  // (nothing asks for the marks)
        return;
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_STENCIL_TEST);
    if (g_iShownLevel == 3 && g_bShownMatch) {
        // What nothing marked and lies behind a plane at the back of the counter: the plane is in front of it.
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
        glLoadMatrixf(pflViewProjection);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_FALSE);
        glEnable(GL_DEPTH_TEST);
        glStencilFunc(GL_GREATER, MARK_OTHER, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        glBegin(GL_QUADS);
        glVertex3f(-20, -10, SMOKE2_BEHIND);
        glVertex3f(20, -10, SMOKE2_BEHIND);
        glVertex3f(20, 12, SMOKE2_BEHIND);
        glVertex3f(-20, 12, SMOKE2_BEHIND);
        glEnd();
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_TRUE);
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopMatrix();
    }
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
#ifdef MASK_TEST
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);  // the parts seen: black, grey, white
#endif
#ifdef MASK_TEST
    glStencilFunc(GL_ALWAYS, MARK_NONE, 0xFF);
    glColor4f(0, 0, 0, 0);
    Whole();
#endif
    // (DrawPostVignette has made the alpha 0 everywhere.)
    for (const auto &c : {std::pair{MARK_OTHER, 0.5f}, std::pair{MARK_GLASSES, 0.75f}, std::pair{MARK_FEMME, 1.0f}}) {
        if ((c.first == MARK_OTHER && !(g_iShownLevel >= 3 && g_bShownMatch)) || (c.first == MARK_GLASSES && (!(g_iShownLevel == 4 && g_bShownMatch) || g_GlassesArea.Empty())) ||
            (c.first == MARK_FEMME && !g_bFemmeMarked))
            continue;
        glStencilFunc(GL_EQUAL, c.first, 0xFF);
#ifdef MASK_TEST
        glColor4f(c.second, c.second, c.second, c.second);
#else
        glColor4f(1, 1, 1, c.second);
#endif
        Over(c.first == MARK_FEMME ? g_FemmeArea : c.first == MARK_GLASSES ? g_GlassesArea : Area{});
    }
    glDisable(GL_STENCIL_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glColor4f(1, 1, 1, 1);
}

void Draw(bool bToScreen)
{
#ifdef _DEBUG
    if (g_bMeasuring)
        TimePasses();
    g_bMeasuring = false;
#endif
    g_bStraight = bToScreen;
    if (g_Overlaid != 0) {
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, g_OverlaidTarget);
        DrawOverlay();
    }
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, g_bStraight ? 0 : g_PlainTarget);
    DrawTables();
}

void DrawOver(double dblSeconds)
{
    if (g_Smoke != 0)
        DrawSmoke(dblSeconds);
    if (g_Edge != 0)
        DrawEdges(dblSeconds);
    if (g_Grain != 0)
        DrawGrain();
    if (g_Mosaic != 0)
        DrawMosaic();
    glColor4f(1, 1, 1, 1);
    if (!g_bStraight) {
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
        glDisable(GL_BLEND);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_TEXTURE_RECTANGLE_ARB);
        glBindTexture(GL_TEXTURE_RECTANGLE_ARB, g_Plain);
        Whole();
        glDisable(GL_TEXTURE_RECTANGLE_ARB);
        glEnable(GL_TEXTURE_2D);
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

#ifdef _DEBUG
void Measure() { g_bMeasuring = true; }
std::string Measured() { return std::exchange(g_Measured, {}); }
#endif

GLuint Picture() { return g_Plain; }

} // namespace look
