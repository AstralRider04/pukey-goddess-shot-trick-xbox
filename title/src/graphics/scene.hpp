// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The cooked bar (tools/cook.py's scene file): its textures, materials, lightmap pages and geometry in GL, its collision
// triangles and where the player starts, and drawing it.
#pragma once

#include <GL/gl.h>
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

struct Material {
    int16_t m_i16Texture;  // into Scene::m_Textures, -1 for none
    uint16_t m_u16Flags;   // MATERIAL_MASKED, MATERIAL_TWO_SIDED, MATERIAL_ADDED
    float m_flCut;         // the alpha below which a masked material shows nothing
    uint8_t m_aColour[4];  // for a material without a texture
};
constexpr uint16_t MATERIAL_MASKED = 1;
constexpr uint16_t MATERIAL_TWO_SIDED = 2;
constexpr uint16_t MATERIAL_ADDED = 4;  // light added over what is drawn already (tools/glow.py: the stool's pool on the black tiles)

struct Draw {
    uint16_t m_u16Material;
    int16_t m_i16Page;      // lightmap page, -1: no capture saw these triangles (the scene's constant light instead)
    uint32_t m_u32FirstVertex;
    uint32_t m_u32VertexCount;
    uint32_t m_u32FirstIndex;
    uint32_t m_u32IndexCount;
    float m_aLow[3];
    float m_aHigh[3];
    // Vertices hold 16-bit numbers: each value is origin + number x scale (positions, colour UVs, lightmap UVs).
    float m_aPositionOrigin[3];
    float m_aPositionScale[3];
    float m_aUvOrigin[2];
    float m_aUvScale[2];
    float m_aLightOrigin[2];
    float m_aLightScale[2];
    uint32_t m_u32Buffer;  // which of Scene::m_VertexBuffers m_u32FirstVertex counts in
    uint32_t m_u32Number;  // its place in the file
};

struct Spawn {
    float m_aEye[3];
    float m_flYaw;         // radians about +Y, 0 looking down -Z
    float m_flEyeHeight;
    float m_flRadius;
};

// Something that can be used, as one light mesh for the outline round it (tools/make_glow.py).
struct GlowMesh {
    float m_aLow[3], m_aHigh[3];      // the box that names it (search.cpp)
    float m_aOrigin[3], m_aScale[3];  // its vertices' 16-bit numbers: origin + number x scale
    static constexpr int VIEWS = 12;
    uint32_t m_u32VertexCount, m_u32IndexCount, m_u32PartCount;
    uint32_t m_aViews[VIEWS][2];        // for the eye in each twelfth of the circle round it, the parts to be seen: the first, how many
    uint32_t m_u32FirstVertex, m_u32FirstIndex, m_u32FirstPart;
};
struct GlowPart {
    float m_aLow[3], m_aHigh[3];
    uint32_t m_u32FirstIndex, m_u32IndexCount;  // in its mesh's
};

// What can be seen from each square of the floor (tools/see_from.py). A scene without it has no squares.
struct Floor {
    static constexpr uint16_t NOWHERE = 0xFFFF;
    uint32_t m_u32Columns = 0, m_u32Rows = 0;
    float m_flX = 0, m_flZ = 0;
    float m_flSide = 1;                // of a square, metres
    std::vector<uint16_t> m_Places;    // each square's number among those one can stand in, or NOWHERE
    std::vector<float> m_Heights;      // for each of those, the lowest and the highest eye it was looked from
    std::vector<uint32_t> m_Ends;      // the triangles are in parts: the index each ends before
    std::vector<uint32_t> m_DrawEnds;  // the same for the draws, in the file's order
    std::vector<uint32_t> m_Seen;      // a bit for each part, for each place
};
// The indices of what can be seen from one place, each draw's in one run.
struct Sight {
    struct Run {
        uint32_t m_u32First, m_u32Count;
    };
    uint16_t m_u16Place = Floor::NOWHERE;
    std::vector<uint16_t> m_Indices;
    std::vector<Run> m_Runs;           // by Draw::m_u32Number
};

struct Scene {
    std::vector<GLuint> m_Textures;
    std::vector<Material> m_Materials;
    std::vector<int16_t> m_Pages;    // each lightmap page's texture
    bool m_bSquared = false;         // the pages hold the light's square root, squared as it is drawn (finer steps in the dark)
    GLuint m_aPlain[2] = {0, 0};     // with m_bSquared: white, and the light that leaves a colour as it is (draws without a texture or page)
    float m_flUnseenLight = 0.5f;    // lightmap value (x2) for triangles no capture saw
    float m_aTint[3] = {1, 1, 1};    // the light on a prop without lightmaps (multiplies what m_flUnseenLight lights)
    std::vector<GLuint> m_VertexBuffers;  // pieces of up to PIECE_VERTICES (scene.cpp)
    std::vector<uint16_t> m_Indices;  // in ordinary memory (see LoadScene)
    std::vector<Draw> m_Draws;        // sorted by state
    std::vector<GlowMesh> m_Glows;    // from the .glow file beside the scene's; none without one
    GLuint m_GlowBuffer = 0;
    std::vector<uint16_t> m_GlowIndices;
    std::vector<GlowPart> m_GlowParts;
    Floor m_Floor;
    Sight m_Sight;
    bool m_bSighted = false;         // LookFrom put the eye where the sight is from; otherwise everything is drawn
    std::vector<float> m_Collision;  // 9 floats a triangle
    Spawn m_Spawn{};
    bool m_bHiding = false;             // the draws inside this box are black (the canvas of a painting not to be seen yet)
    float m_aHiddenLow[3] = {}, m_aHiddenHigh[3] = {};
    size_t m_nTextureBytes = 0;
    size_t m_nFileBytes = 0;
};

// Reads the scene file into GL (the context current). False with the reason in error. With bTakeRoom, what KeepRoom holds goes to it.
bool LoadScene(const std::string &path, Scene &scene, std::string &error, bool bTakeRoom = false);
// The GPU's memory is the first 64 MB, and after some matches no piece of 2 MB may be left in it: room for two of the bar's three largest
// pictures is held while the match's part of the bar (which has the third) is in its place.
void KeepRoom();
void FreeRoom();
// Called by LoadScene at each step when set (a test build shows the steps and the memory left).
extern void (*g_fnSceneLoadStep)(const char *pszStep);
// How sharp floors and walls seen at a slant stay: up to so many samples (4; 1: none), for the scene held and the ones loaded after. The debug menu's.
extern float g_flSlantSamples;
void SetSlantSamples(const Scene &scene, float flSamples);
void FreeScene(Scene &scene);

// Column-major 4 x 4 matrices: pflOut = a x b (pflOut may be one of them).
inline void Multiply(const float *a, const float *b, float *pflOut)
{
    float r[16];
    for (int c = 0; c < 4; c++)
        for (int iRow = 0; iRow < 4; iRow++)
            r[c * 4 + iRow] = a[iRow] * b[c * 4] + a[4 + iRow] * b[c * 4 + 1] + a[8 + iRow] * b[c * 4 + 2] + a[12 + iRow] * b[c * 4 + 3];
    std::copy(r, r + 16, pflOut);
}

struct DrawCounts {
    int m_iDraws;
    int m_iTriangles;
};

// A light laid over the baked lighting from above: a picture of it seen from the ceiling (its texel 128 leaves the light as
// it is), covering the square of half size `m_flHalf` metres round (x, z) = m_aCentre; outside it the picture's edge holds.
struct SceneLight {
    GLuint m_Picture = 0;
    float m_aCentre[2] = {0, 0};
    float m_flHalf = 1;
};

// Makes the first event's light (LV_Sandbox_MainGame_Light_Event000): the bar dimmed and cooled, a warm pool under the
// stool's spot. Returns its texture.
GLuint MakeSpotPool(float flHalf, float flCore, float flEdge, const float flDim[3], const float flPool[3]);

// Part of the scene drawn moved: every draw whose box lies inside m_aLow..m_aHigh, by m_aOffset (metres). The battle's chain shelf
// (BP_DrinkBoard), cooked raised, comes down with it.
struct SceneShift {
    float m_aLow[3];
    float m_aHigh[3];
    float m_aOffset[3];
};
// Leaves out of the next pictures what cannot be seen from the eye, which is where the player stands. Without an eye (a match moves the shelf),
// or with one at any other height or place, nothing is left out.
void LookFrom(Scene &scene, const float *pflEye);
// Draws the scene seen through the matrix (projection x view, column-major), culling draws outside it, under the light
// when there is one, with the shifted part moved.
DrawCounts DrawScene(const Scene &scene, const float *pflViewProjection, const SceneLight *pLight = nullptr, const SceneShift *pShift = nullptr);
// The same picture and the same depth, but from the third frame that nothing changes in, the picture is one kept from then and only the depth is
// drawn: the textures and lightmaps of the bar are most of a match's frame, whose camera mostly stands still. Nothing drawn later that tests the
// depth may lie behind flFarthest (a z; in a match all look down -z): what is wholly behind it is left out of the depth.
DrawCounts DrawSceneKept(const Scene &scene, const float *pflViewProjection, const SceneLight *pLight, const SceneShift *pShift, float flFarthest);
constexpr float ALL_DEPTH = -1e9f;
// Makes the room for the picture, while nobody is looking (it takes a moment); without it DrawSceneKept is DrawScene.
void MakeKeptScene();
void FreeKeptScene();
bool SceneKept();  // the last frame had it

// The light of the outline round something that can be used: what it adds over black, 0 to 1 (outline_data.hpp). Each ring reaches
// out to its width from the edge, in pixels of 480 lines, beyond the ring before it.
struct OutlineLight {
    static constexpr int RINGS = 3;
    struct Ring {
        float m_flPixels, m_aColour[3];
    };
    float m_aTint[3];
    Ring m_aInside[RINGS], m_aOutside[RINGS];
};

// The outline (the PC's overlay materials BaseM_OverlayOutline_FocusGlow / _SoulGlow) on the thing with the box flLow..flHigh: the
// tint over it, the line and the band along the inside of its edges, and the halo round it. flAcross is the width of one pixel against
// its height (0.75 on a wide screen). The scene's matrix as DrawScene had it. Clears the stencil.
void DrawSceneGlow(const Scene &scene, const float *pflViewProjection, const float flEye[3], const float flLow[3], const float flHigh[3], const OutlineLight &light, float flAcross);
