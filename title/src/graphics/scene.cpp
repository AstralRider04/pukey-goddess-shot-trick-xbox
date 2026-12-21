// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "system/audio.hpp"
#include "maths.hpp"
#include "graphics/scene.hpp"
#include "graphics/post.hpp"
#include "graphics/ui.hpp"

#include <GL/glext.h>
#include <SDL3/SDL.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <numeric>
#include <optional>
#include <span>

namespace {

struct Section {
    uint32_t m_u32Offset = 0;
    uint32_t m_u32Size = 0;
};

uint32_t Tag(const char *pszName)
{
    uint32_t u32Tag;
    std::memcpy(&u32Tag, pszName, 4);
    return u32Tag;
}

// Reads nSize bytes at u32Offset; false at a short read. The disc is held a piece at a time: music and sounds may play on through a load.
bool ReadAt(SDL_IOStream *pFile, uint32_t u32Offset, void *pInto, size_t nSize)
{
    return audio::ReadAtInPieces(pFile, u32Offset, pInto, nSize);
}

SDL_IOStream *Open(const std::string &path)
{
    audio::DiscLock lock;
    return SDL_IOFromFile(path.c_str(), "rb");
}

bool Close(SDL_IOStream *pFile)
{
    audio::DiscLock lock;
    return SDL_CloseIO(pFile);
}

// The bytes of a DXT level of this size.
size_t LevelBytes(uint32_t u32Format, int iWidth, int iHeight)
{
    size_t nBlocks = static_cast<size_t>((iWidth + 3) / 4) * static_cast<size_t>((iHeight + 3) / 4);
    return nBlocks * (u32Format == 5 ? 16 : 8);
}

// The outlines' meshes, from the .glow file beside the scene's. Without one the scene has no outlines.
void LoadGlows(const std::string &path, Scene &scene)
{
    SDL_IOStream *pFile = Open(path);
    if (pFile == nullptr)
        return;
    std::unique_ptr<SDL_IOStream, bool (*)(SDL_IOStream *)> closer(pFile, Close);
    std::vector<uint8_t> bytes(static_cast<size_t>(std::max<Sint64>(SDL_GetIOSize(pFile), 0)));
    constexpr size_t HEAD = 60 + GlowMesh::VIEWS * 8;
    uint32_t u32Count = 0;
    if (bytes.size() < 8 || !ReadAt(pFile, 0, bytes.data(), bytes.size()) || std::memcmp(bytes.data(), "GLW3", 4) != 0)
        return;
    std::memcpy(&u32Count, bytes.data() + 4, 4);
    std::vector<uint8_t> vertices;
    size_t nAt = 8;
    for (uint32_t i = 0; i < u32Count && nAt + HEAD <= bytes.size(); i++) {
        GlowMesh glow;
        std::memcpy(&glow, bytes.data() + nAt, HEAD);  // (the struct's order is the file's)
        size_t nVertexBytes = static_cast<size_t>(glow.m_u32VertexCount) * 8, nIndexBytes = static_cast<size_t>(glow.m_u32IndexCount) * 2,
               nPartBytes = static_cast<size_t>(glow.m_u32PartCount) * sizeof(GlowPart);
        nAt += HEAD;
        if (nAt + nPartBytes + nVertexBytes + nIndexBytes > bytes.size())
            break;
        glow.m_u32FirstPart = static_cast<uint32_t>(scene.m_GlowParts.size());
        scene.m_GlowParts.resize(glow.m_u32FirstPart + glow.m_u32PartCount);
        std::memcpy(scene.m_GlowParts.data() + glow.m_u32FirstPart, bytes.data() + nAt, nPartBytes);
        nAt += nPartBytes;
        glow.m_u32FirstVertex = static_cast<uint32_t>(vertices.size() / 8);
        glow.m_u32FirstIndex = static_cast<uint32_t>(scene.m_GlowIndices.size());
        vertices.insert(vertices.end(), bytes.data() + nAt, bytes.data() + nAt + nVertexBytes);
        nAt += nVertexBytes;
        scene.m_GlowIndices.resize(glow.m_u32FirstIndex + glow.m_u32IndexCount);
        std::memcpy(scene.m_GlowIndices.data() + glow.m_u32FirstIndex, bytes.data() + nAt, nIndexBytes);
        nAt += (nIndexBytes + 3) / 4 * 4;
        scene.m_Glows.push_back(glow);
    }
    glGenBuffers(1, &scene.m_GlowBuffer);
    glBindBuffer(GL_ARRAY_BUFFER, scene.m_GlowBuffer);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size()), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

} // namespace

void (*g_fnSceneLoadStep)(const char *pszStep) = nullptr;
float g_flSlantSamples = 4;

constexpr uint32_t PIECE_VERTICES = 256 * 1024 / 16;
constexpr GLsizeiptr ROOM_BYTES = 2 * 1024 * 1024;
static GLuint g_aRoom[2] = {0, 0};

void KeepRoom()
{
    FreeRoom();
    glGenBuffers(2, g_aRoom);
    for (GLuint buffer : g_aRoom) {
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glBufferData(GL_ARRAY_BUFFER, ROOM_BYTES, nullptr, GL_STATIC_DRAW);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void FreeRoom()
{
    if (g_aRoom[0] != 0)
        glDeleteBuffers(2, g_aRoom);
    g_aRoom[0] = g_aRoom[1] = 0;
}

// The SEEN section; the draws and the indices are read already.
static bool ReadFloor(SDL_IOStream *pFile, const Section &section, Scene &scene)
{
    struct {
        uint32_t m_u32Columns, m_u32Rows;
        float m_flX, m_flZ, m_flSide;
        uint32_t m_u32Places, m_u32Parts;
    } header;
    if (section.m_u32Size < sizeof header || !ReadAt(pFile, section.m_u32Offset, &header, sizeof header))
        return false;
    Floor &floor = scene.m_Floor;
    floor.m_u32Columns = header.m_u32Columns;
    floor.m_u32Rows = header.m_u32Rows;
    floor.m_flX = header.m_flX;
    floor.m_flZ = header.m_flZ;
    floor.m_flSide = header.m_flSide;
    const size_t nSquares = static_cast<size_t>(header.m_u32Columns) * header.m_u32Rows, nWords = (static_cast<size_t>(header.m_u32Parts) + 31) / 32;
    if (section.m_u32Size != sizeof header + (nSquares + 1) / 2 * 4 + (header.m_u32Places * (2 + nWords) + header.m_u32Parts) * 4)
        return false;
    floor.m_Places.resize(nSquares);
    floor.m_Heights.resize(static_cast<size_t>(header.m_u32Places) * 2);
    floor.m_Ends.resize(header.m_u32Parts);
    floor.m_Seen.resize(header.m_u32Places * nWords);
    size_t nAt = section.m_u32Offset + sizeof header;
    auto read = [&](void *pTo, size_t nBytes) {
        const size_t nFrom = nAt;
        nAt += (nBytes + 3) / 4 * 4;
        return ReadAt(pFile, nFrom, pTo, nBytes);
    };
    if (!read(floor.m_Places.data(), nSquares * 2) || !read(floor.m_Heights.data(), floor.m_Heights.size() * 4) || !read(floor.m_Ends.data(), floor.m_Ends.size() * 4) ||
        !read(floor.m_Seen.data(), floor.m_Seen.size() * 4))
        return false;
    size_t nPart = 0;
    for (const Draw &draw : scene.m_Draws) {  // (still in the file's order; each has to end where a part does)
        floor.m_DrawEnds.push_back(draw.m_u32FirstIndex + draw.m_u32IndexCount);
        while (nPart < floor.m_Ends.size() && floor.m_Ends[nPart] < floor.m_DrawEnds.back())
            nPart++;
        if (nPart == floor.m_Ends.size() || floor.m_Ends[nPart] != floor.m_DrawEnds.back())
            return false;
    }
    scene.m_Sight.m_Runs.resize(scene.m_Draws.size());
    scene.m_Sight.m_Indices.reserve(scene.m_Indices.size() / 2);
    return nPart + 1 == floor.m_Ends.size();
}

bool LoadScene(const std::string &path, Scene &scene, std::string &error, bool bTakeRoom)
{
    while (glGetError() != GL_NO_ERROR) {  // (what failed before is not this scene's)
    }
    SDL_IOStream *pFile = Open(path);
    if (pFile == nullptr) {
        error = "cannot open " + path + ": " + SDL_GetError();
        return false;
    }
    std::unique_ptr<SDL_IOStream, bool (*)(SDL_IOStream *)> closer(pFile, Close);
    scene.m_nFileBytes = static_cast<size_t>(SDL_GetIOSize(pFile));
    uint32_t aHeader[3];
    if (!ReadAt(pFile, 0, aHeader, sizeof(aHeader)) || aHeader[0] != Tag("PKL1") || aHeader[1] != 2) {
        error = path + " is not a version 2 scene file";
        return false;
    }
    std::vector<uint32_t> table(aHeader[2] * 3);
    if (!ReadAt(pFile, 12, table.data(), table.size() * 4)) {
        error = "the scene file's table is short";
        return false;
    }
    auto find = [&](const char *pszName) {
        for (size_t i = 0; i < aHeader[2]; i++)
            if (table[i * 3] == Tag(pszName))
                return Section{table[i * 3 + 1], table[i * 3 + 2]};
        return Section{};
    };
    auto read = [&](const char *pszName, std::vector<uint8_t> &bytes) {
        Section section = find(pszName);
        bytes.resize(section.m_u32Size);
        return section.m_u32Size > 0 && ReadAt(pFile, section.m_u32Offset, bytes.data(), section.m_u32Size);
    };

    auto step = [](const char *pszName) {
        if (g_fnSceneLoadStep != nullptr)
            g_fnSceneLoadStep(pszName);
    };
    step("textures");
    // Textures: each level's blocks as they are.
    std::vector<uint8_t> records, blob;
    // A file may have no textures at all (make_props.py's liquids are vertex colour alone): an empty TEXR is fine.
    Section texr = find("TEXR");
    records.resize(texr.m_u32Size);
    if (texr.m_u32Offset == 0 || (texr.m_u32Size > 0 && !ReadAt(pFile, texr.m_u32Offset, records.data(), texr.m_u32Size))) {
        error = "the scene file has no texture table";
        return false;
    }
    size_t nCount = records.size() / 20;
    scene.m_Textures.resize(nCount);
    glGenTextures(static_cast<GLsizei>(nCount), scene.m_Textures.data());
    // The large ones first, while there is room in one piece.
    std::vector<size_t> order(nCount);
    std::iota(order.begin(), order.end(), size_t{0});
    auto largeBytes = [&](size_t i) {
        uint32_t u32Bytes;
        std::memcpy(&u32Bytes, records.data() + i * 20 + 16, 4);
        return u32Bytes >= 1024 * 1024 ? u32Bytes : 0;
    };
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return largeBytes(a) > largeBytes(b); });
    for (size_t n = 0; n < nCount; n++) {
        const size_t i = order[n];
        const uint8_t *pu8Record = records.data() + i * 20;
        uint32_t u32Format, u32Offset, u32Size;
        uint16_t u16Width, u16Height, u16Levels;
        std::memcpy(&u32Format, pu8Record, 4);
        std::memcpy(&u16Width, pu8Record + 4, 2);
        std::memcpy(&u16Height, pu8Record + 6, 2);
        std::memcpy(&u16Levels, pu8Record + 8, 2);
        std::memcpy(&u32Offset, pu8Record + 12, 4);
        std::memcpy(&u32Size, pu8Record + 16, 4);
        if (g_fnSceneLoadStep != nullptr && n % 10 == 0) {
            char szText[48];
            std::snprintf(szText, sizeof(szText), "texture %zu of %zu (%u KB)", n, nCount, u32Size / 1024);
            g_fnSceneLoadStep(szText);
        }
        if (g_fnLoadTick != nullptr)
            g_fnLoadTick();
        blob.resize(u32Size);
        if (!ReadAt(pFile, u32Offset, blob.data(), u32Size)) {
            error = "a texture of the scene file is short";
            return false;
        }
        GLenum internal = u32Format == 5 ? GL_COMPRESSED_RGBA_S3TC_DXT5_EXT : GL_COMPRESSED_RGB_S3TC_DXT1_EXT;
        if (bTakeRoom && n == 0)
            FreeRoom();
        glBindTexture(GL_TEXTURE_2D, scene.m_Textures[i]);
        // (Before the picture: the default filter asks for the room of every smaller level, also where there is only one.)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, u16Levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        size_t nAt = 0;
        for (int iLevel = 0; iLevel < u16Levels; iLevel++) {
            int w = std::max(1, u16Width >> iLevel), h = std::max(1, u16Height >> iLevel);
            size_t nBytes = LevelBytes(u32Format, w, h);
            if (nAt + nBytes > blob.size()) {
                error = "a texture's levels run past its data";
                return false;
            }
            glCompressedTexImage2D(GL_TEXTURE_2D, iLevel, internal, w, h, 0, static_cast<GLsizei>(nBytes), blob.data() + nAt);
            nAt += nBytes;
        }
        scene.m_nTextureBytes += nAt;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, u16Levels - 1);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        // Floors and walls seen at a slant stay sharp at 480p.
        if (u16Levels > 1)
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, g_flSlantSamples);
    }

    std::vector<uint8_t>().swap(blob);
    step("materials");
    std::vector<uint8_t> bytes;
    if (!read("MATL", bytes)) {
        error = "the scene file has no materials";
        return false;
    }
    scene.m_Materials.resize(bytes.size() / sizeof(Material));
    std::memcpy(scene.m_Materials.data(), bytes.data(), scene.m_Materials.size() * sizeof(Material));

    if (!read("LMAP", bytes)) {
        error = "the scene file has no lightmap table";
        return false;
    }
    uint32_t u32Pages;
    std::memcpy(&u32Pages, bytes.data(), 4);
    scene.m_Pages.resize(u32Pages);
    std::memcpy(scene.m_Pages.data(), bytes.data() + 4, u32Pages * 2);
    size_t nTail = 4 + u32Pages * 2 + (u32Pages % 2 ? 2 : 0);
    std::memcpy(&scene.m_flUnseenLight, bytes.data() + nTail, 4);
    uint32_t u32Root = 0;  // (older files end before it)
    if (bytes.size() >= nTail + 8)
        std::memcpy(&u32Root, bytes.data() + nTail + 4, 4);
    scene.m_bSquared = u32Root == 1;
    if (scene.m_bSquared) {
        glGenTextures(2, scene.m_aPlain);
        for (int i = 0; i < 2; i++) {
            std::vector<uint8_t> pixels(4 * 4 * 4, i == 0 ? 255 : 180);  // 180 / 255 squared is a half
            glBindTexture(GL_TEXTURE_2D, scene.m_aPlain[i]);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 4, 4, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        }
    }
    for (int16_t i16Page : scene.m_Pages) {  // lightmaps stop at their pages' edges
        glBindTexture(GL_TEXTURE_2D, scene.m_Textures[static_cast<size_t>(i16Page)]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    step("draws");
    std::vector<uint8_t> draws;
    if (!read("DRAW", draws)) {
        error = "the scene file has no draws";
        return false;
    }
    constexpr size_t DRAW_BYTES = 100;
    scene.m_Draws.resize(draws.size() / DRAW_BYTES);
    for (size_t i = 0; i < scene.m_Draws.size(); i++) {
        const uint8_t *d = draws.data() + i * DRAW_BYTES;
        Draw &draw = scene.m_Draws[i];
        std::memcpy(&draw.m_u16Material, d, 2);
        std::memcpy(&draw.m_i16Page, d + 2, 2);
        std::memcpy(&draw.m_u32FirstVertex, d + 4, 16);
        std::memcpy(draw.m_aLow, d + 20, 24);
        std::memcpy(draw.m_aPositionOrigin, d + 44, 56);
        draw.m_u32Number = static_cast<uint32_t>(i);
    }
    // The vertices in pieces, none with a part of a draw, so that the GPU's memory needs no large one in one block.
    step("vertices");
    Section vertices = find("VERT");
    std::vector<Draw *> inFile;
    for (Draw &draw : scene.m_Draws)
        inFile.push_back(&draw);
    std::sort(inFile.begin(), inFile.end(), [](const Draw *a, const Draw *b) { return a->m_u32FirstVertex < b->m_u32FirstVertex; });
    std::vector<uint8_t> piece;
    bool bUploaded = vertices.m_u32Size > 0 && !inFile.empty();
    for (size_t nFrom = 0; bUploaded && nFrom < inFile.size();) {
        const uint32_t u32First = inFile[nFrom]->m_u32FirstVertex;
        uint32_t u32End = u32First;
        size_t nTo = nFrom;
        while (nTo < inFile.size() && (nTo == nFrom || inFile[nTo]->m_u32FirstVertex + inFile[nTo]->m_u32VertexCount - u32First <= PIECE_VERTICES)) {
            Draw &draw = *inFile[nTo++];
            u32End = std::max(u32End, draw.m_u32FirstVertex + draw.m_u32VertexCount);
            draw.m_u32Buffer = static_cast<uint32_t>(scene.m_VertexBuffers.size());
            draw.m_u32FirstVertex -= u32First;
        }
        if (g_fnLoadTick != nullptr)
            g_fnLoadTick();
        piece.resize(static_cast<size_t>(u32End - u32First) * 16);
        bUploaded = static_cast<uint64_t>(u32End) * 16 <= vertices.m_u32Size && ReadAt(pFile, vertices.m_u32Offset + u32First * 16, piece.data(), piece.size());
        GLuint &buffer = scene.m_VertexBuffers.emplace_back(0);
        glGenBuffers(1, &buffer);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(piece.size()), piece.data(), GL_STATIC_DRAW);
        nFrom = nTo;
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    std::vector<uint8_t>().swap(piece);
    step("indices");
    // The indices stay in ordinary memory: the NV2A takes them inline in the push buffer, so GL reads them with the CPU and a buffer
    // object would hold them in GPU memory (1.5 MB) that nothing reads, besides the copy it keeps.
    Section indices = find("INDX");
    scene.m_Indices.resize(indices.m_u32Size / 2);
    if (!bUploaded || indices.m_u32Size == 0 || !ReadAt(pFile, indices.m_u32Offset, scene.m_Indices.data(), scene.m_Indices.size() * 2)) {
        error = "the scene file's geometry is missing or short";
        return false;
    }
    std::vector<uint8_t>().swap(bytes);
    if (glGetError() == GL_OUT_OF_MEMORY) {
        error = "out of memory";
        return false;
    }

    if (const Section seen = find("SEEN"); seen.m_u32Size > 0 && !ReadFloor(pFile, seen, scene)) {
        error = "the scene file's floor does not fit its triangles";
        return false;
    }

    // Sorted so a frame changes textures as seldom as it can: added light last, masked before it, then by texture, then by page.
    std::sort(scene.m_Draws.begin(), scene.m_Draws.end(), [&](const Draw &a, const Draw &b) {
        const Material &ma = scene.m_Materials[a.m_u16Material], &mb = scene.m_Materials[b.m_u16Material];
        int iKa = ma.m_u16Flags & (MATERIAL_ADDED | MATERIAL_MASKED), iKb = mb.m_u16Flags & (MATERIAL_ADDED | MATERIAL_MASKED);
        if (iKa != iKb)
            return iKa < iKb;
        if (ma.m_i16Texture != mb.m_i16Texture)
            return ma.m_i16Texture < mb.m_i16Texture;
        return a.m_i16Page < b.m_i16Page;
    });

    LoadGlows(path.substr(0, path.rfind('.')) + ".glow", scene);
    step("collision");
    Section collision = find("COLL");
    uint32_t u32Triangles = 0;
    if (collision.m_u32Size >= 4 && ReadAt(pFile, collision.m_u32Offset, &u32Triangles, 4)) {
        scene.m_Collision.resize(static_cast<size_t>(u32Triangles) * 9);
        if (!ReadAt(pFile, collision.m_u32Offset + 4, scene.m_Collision.data(), scene.m_Collision.size() * 4)) {
            error = "the scene file's collision is short";
            return false;
        }
    }
    Section spawn = find("SPWN");
    if (spawn.m_u32Size < sizeof(Spawn) || !ReadAt(pFile, spawn.m_u32Offset, &scene.m_Spawn, sizeof(Spawn))) {
        error = "the scene file has no spawn";
        return false;
    }
    step("done");
    std::printf("bar: %zu textures (%zu KB), %zu materials, %zu lightmap pages, %zu draws, %u collision triangles\n",
                scene.m_Textures.size(), scene.m_nTextureBytes / 1024, scene.m_Materials.size(), scene.m_Pages.size(), scene.m_Draws.size(), u32Triangles);
    return true;
}

void SetSlantSamples(const Scene &scene, float flSamples)
{
    g_flSlantSamples = flSamples;
    for (GLuint texture : scene.m_Textures) {
        glBindTexture(GL_TEXTURE_2D, texture);
        GLint filter = 0;
        glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, &filter);
        if (filter == GL_LINEAR_MIPMAP_LINEAR)  // (the ones with smaller levels, as when they were loaded)
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY_EXT, flSamples);
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

namespace {

// What the bar's picture depends on.
struct View {
    std::array<float, 16> m_Matrix{};
    std::array<float, 3> m_Offset{}, m_Tint{};
    std::array<float, 6> m_Hidden{};
    bool m_bShifted = false, m_bLit = false, m_bHiding = false;
    float m_flSlant = 0;

    bool operator==(const View &) const = default;
};

struct Kept {
    post::Target m_Target;
    View m_View;
    int m_iFrames = 0;  // this many after its first had the same view
    bool m_bDrawn = false, m_bShown = false;
    bool m_bCulling = false;  // as DrawScene left it
} g_Kept;
constexpr int KEEP_AFTER = 2;

} // namespace

void MakeKeptScene()
{
    if (g_Kept.m_Target.m_Framebuffer == 0 && post::Make(g_Kept.m_Target))
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
}

void FreeKeptScene()
{
    post::Free(g_Kept.m_Target);
    g_Kept = Kept{};
}

bool SceneKept() { return g_Kept.m_bShown; }

void FreeScene(Scene &scene)
{
    if (!scene.m_Textures.empty())
        glDeleteTextures(static_cast<GLsizei>(scene.m_Textures.size()), scene.m_Textures.data());
    if (scene.m_aPlain[0] != 0)
        glDeleteTextures(2, scene.m_aPlain);
    if (!scene.m_VertexBuffers.empty())
        glDeleteBuffers(static_cast<GLsizei>(scene.m_VertexBuffers.size()), scene.m_VertexBuffers.data());
    if (scene.m_GlowBuffer != 0)
        glDeleteBuffers(1, &scene.m_GlowBuffer);
    std::vector<uint16_t>().swap(scene.m_Indices);
    scene = Scene{};
    g_Kept.m_View = View{};  // (another scene may be seen by the same view)
    g_Kept.m_bDrawn = false;
}

namespace {

// Whether the box is at least partly inside the six planes of the matrix (column-major).
bool Visible(const float *m, const float *pflLow, const float *pflHigh)
{
    for (int iPlane = 0; iPlane < 6; iPlane++) {
        float flSign = (iPlane % 2) != 0 ? -1.0f : 1.0f;
        int iRow = iPlane / 2;
        float a = m[3] + flSign * m[iRow], b = m[7] + flSign * m[4 + iRow], c = m[11] + flSign * m[8 + iRow], d = m[15] + flSign * m[12 + iRow];
        if (a * (a > 0 ? pflHigh[0] : pflLow[0]) + b * (b > 0 ? pflHigh[1] : pflLow[1]) + c * (c > 0 ? pflHigh[2] : pflLow[2]) + d < 0)
            return false;
    }
    return true;
}

} // namespace

// Puts together the indices of what can be seen from a place.
static void See(Scene &scene, uint16_t u16Place)
{
    const Floor &floor = scene.m_Floor;
    Sight &sight = scene.m_Sight;
    const uint32_t *pu32Seen = &floor.m_Seen[u16Place * ((floor.m_Ends.size() + 31) / 32)];
    sight.m_u16Place = u16Place;
    sight.m_Indices.clear();
    uint32_t u32Part = 0, u32From = 0;
    for (size_t nDraw = 0; nDraw < floor.m_DrawEnds.size(); nDraw++) {
        const uint32_t u32First = static_cast<uint32_t>(sight.m_Indices.size());
        for (; u32From < floor.m_DrawEnds[nDraw]; u32From = floor.m_Ends[u32Part++])
            if ((pu32Seen[u32Part / 32] >> (u32Part % 32) & 1) != 0)
                sight.m_Indices.insert(sight.m_Indices.end(), scene.m_Indices.begin() + u32From, scene.m_Indices.begin() + floor.m_Ends[u32Part]);
        sight.m_Runs[nDraw] = {u32First, static_cast<uint32_t>(sight.m_Indices.size()) - u32First};
    }
}

void LookFrom(Scene &scene, const float *pflEye)
{
    scene.m_bSighted = false;
    const Floor &floor = scene.m_Floor;
    if (pflEye == nullptr || floor.m_Places.empty())
        return;
    const float flColumn = std::floor((pflEye[0] - floor.m_flX) / floor.m_flSide), flRow = std::floor((pflEye[2] - floor.m_flZ) / floor.m_flSide);
    if (!(flColumn >= 0 && flRow >= 0 && flColumn < static_cast<float>(floor.m_u32Columns) && flRow < static_cast<float>(floor.m_u32Rows)))
        return;
    const uint16_t u16Place = floor.m_Places[static_cast<size_t>(flRow) * floor.m_u32Columns + static_cast<size_t>(flColumn)];
    if (u16Place == Floor::NOWHERE || pflEye[1] < floor.m_Heights[u16Place * 2u] || pflEye[1] > floor.m_Heights[u16Place * 2u + 1])
        return;
    if (u16Place != scene.m_Sight.m_u16Place)
        See(scene, u16Place);
    scene.m_bSighted = true;
}

// The indices to draw, none when nothing of it can be seen from where LookFrom put the eye.
static std::span<const uint16_t> IndicesOf(const Scene &scene, const Draw &draw)
{
    if (!scene.m_bSighted)
        return {scene.m_Indices.data() + draw.m_u32FirstIndex, draw.m_u32IndexCount};
    const Sight::Run &run = scene.m_Sight.m_Runs[draw.m_u32Number];
    return {scene.m_Sight.m_Indices.data() + run.m_u32First, run.m_u32Count};
}

GLuint MakeSpotPool(float flHalf, float flCore, float flEdge, const float flDim[3], const float flPool[3])
{
    constexpr int SIZE = 64;
    std::vector<uint8_t> pixels(SIZE * SIZE * 4);
    for (int y = 0; y < SIZE; y++)
        for (int x = 0; x < SIZE; x++) {
            float flDx = ((static_cast<float>(x) + 0.5f) / SIZE * 2 - 1) * flHalf, flDz = ((static_cast<float>(y) + 0.5f) / SIZE * 2 - 1) * flHalf;
            float flDistance = std::sqrt(flDx * flDx + flDz * flDz);
            float t = std::clamp((flEdge - flDistance) / (flEdge - flCore), 0.0f, 1.0f);
            t = t * t * (3 - 2 * t);
            uint8_t *p = &pixels[static_cast<size_t>(y * SIZE + x) * 4];
            for (int c = 0; c < 3; c++)
                p[c] = static_cast<uint8_t>(std::clamp((flDim[c] + (flPool[c] - flDim[c]) * t) * 128.0f, 0.0f, 255.0f));
            p[3] = 255;
        }
    GLuint texture = 0;
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, SIZE, SIZE, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return texture;
}

// The combiners for lightmaps that hold the light's square root: colour x root and vertex colour x root in the first stage,
// the two multiplied and doubled in the second (each step keeps more of the dark than squaring the root alone would);
// with a light over the scene, its picture doubled in a third. The alpha is the colour texture's, for the cut-outs.
static void SquareLight(bool bLit)
{
    auto input = [](GLenum stage, GLenum variable, GLenum source) {
        glCombinerInputNV(stage, GL_RGB, variable, source, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    };
    glCombinerParameteriNV(GL_NUM_GENERAL_COMBINERS_NV, bLit ? 3 : 2);
    input(GL_COMBINER0_NV, GL_VARIABLE_A_NV, GL_TEXTURE0);
    input(GL_COMBINER0_NV, GL_VARIABLE_B_NV, GL_TEXTURE1);
    input(GL_COMBINER0_NV, GL_VARIABLE_C_NV, GL_PRIMARY_COLOR_NV);
    input(GL_COMBINER0_NV, GL_VARIABLE_D_NV, GL_TEXTURE1);
    glCombinerOutputNV(GL_COMBINER0_NV, GL_RGB, GL_SPARE0_NV, GL_SPARE1_NV, GL_DISCARD_NV, GL_NONE, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
    input(GL_COMBINER1_NV, GL_VARIABLE_A_NV, GL_SPARE0_NV);
    input(GL_COMBINER1_NV, GL_VARIABLE_B_NV, GL_SPARE1_NV);
    input(GL_COMBINER1_NV, GL_VARIABLE_C_NV, GL_ZERO);
    input(GL_COMBINER1_NV, GL_VARIABLE_D_NV, GL_ZERO);
    glCombinerOutputNV(GL_COMBINER1_NV, GL_RGB, GL_SPARE0_NV, GL_DISCARD_NV, GL_DISCARD_NV, GL_SCALE_BY_TWO_NV, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
    if (bLit) {
        input(GL_COMBINER2_NV, GL_VARIABLE_A_NV, GL_SPARE0_NV);
        input(GL_COMBINER2_NV, GL_VARIABLE_B_NV, GL_TEXTURE2);
        input(GL_COMBINER2_NV, GL_VARIABLE_C_NV, GL_ZERO);
        input(GL_COMBINER2_NV, GL_VARIABLE_D_NV, GL_ZERO);
        glCombinerOutputNV(GL_COMBINER2_NV, GL_RGB, GL_SPARE0_NV, GL_DISCARD_NV, GL_DISCARD_NV, GL_SCALE_BY_TWO_NV, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
    }
    for (GLenum stage = GL_COMBINER0_NV; stage <= (bLit ? GL_COMBINER2_NV : GL_COMBINER1_NV); stage++)
        glCombinerOutputNV(stage, GL_ALPHA, GL_DISCARD_NV, GL_DISCARD_NV, GL_DISCARD_NV, GL_NONE, GL_NONE, GL_FALSE, GL_FALSE, GL_FALSE);
    for (GLenum variable : {GL_VARIABLE_A_NV, GL_VARIABLE_B_NV, GL_VARIABLE_C_NV, GL_VARIABLE_E_NV, GL_VARIABLE_F_NV})
        glFinalCombinerInputNV(variable, GL_ZERO, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glFinalCombinerInputNV(GL_VARIABLE_D_NV, GL_SPARE0_NV, GL_UNSIGNED_IDENTITY_NV, GL_RGB);
    glFinalCombinerInputNV(GL_VARIABLE_G_NV, GL_TEXTURE0, GL_UNSIGNED_IDENTITY_NV, GL_ALPHA);
    glEnable(GL_REGISTER_COMBINERS_NV);
}

// The shifted part's matrix: the view's, after a move by the offset.
static void ShiftMatrix(const float *pflViewProjection, const SceneShift *pShift, float *pflShifted)
{
    std::memcpy(pflShifted, pflViewProjection, 16 * sizeof(float));
    if (pShift != nullptr)
        for (int iRow = 0; iRow < 4; iRow++)
            pflShifted[12 + iRow] += pflViewProjection[iRow] * pShift->m_aOffset[0] + pflViewProjection[4 + iRow] * pShift->m_aOffset[1] + pflViewProjection[8 + iRow] * pShift->m_aOffset[2];
}

static bool Shifted(const Draw &draw, const SceneShift *pShift)
{
    bool bMoved = pShift != nullptr;
    for (int i = 0; i < 3 && bMoved; i++)
        bMoved = draw.m_aLow[i] >= pShift->m_aLow[i] && draw.m_aHigh[i] <= pShift->m_aHigh[i];
    return bMoved;
}

// The matrix, the depth test and the two texture units, as every draw of the scene has them.
static void BeginSceneDraws(const float *pflViewProjection)
{
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(pflViewProjection);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glFrontFace(GL_CCW);
    glCullFace(GL_BACK);
    glDisable(GL_LIGHTING);
    glDisable(GL_BLEND);

    // Unit 0: the colour texture times the vertex colour (white, or the constant light for unseen triangles).
    glActiveTexture(GL_TEXTURE0);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    // Unit 1: what is above times the lightmap, doubled (a lightmap texel of 128 leaves the colour as it is).
    glActiveTexture(GL_TEXTURE1);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_PREVIOUS);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_TEXTURE);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
    glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 2.0f);
    glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
    glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_PREVIOUS);
    glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
}

DrawCounts DrawScene(const Scene &scene, const float *pflViewProjection, const SceneLight *pLight, const SceneShift *pShift)
{
    float aShifted[16];
    ShiftMatrix(pflViewProjection, pShift, aShifted);
    bool bProjectionShifted = false;
    BeginSceneDraws(pflViewProjection);
    // Unit 2, with a light: what is above times the light's picture, doubled, its coordinates made from the position. The
    // planes are given with the model-view matrix the identity, so they are in the world (the projection holds the view).
    if (pLight != nullptr) {
        glActiveTexture(GL_TEXTURE2);
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, pLight->m_Picture);
        glMatrixMode(GL_TEXTURE);
        glLoadIdentity();
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_COMBINE);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_RGB, GL_MODULATE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_RGB, GL_PREVIOUS);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_RGB, GL_SRC_COLOR);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE1_RGB, GL_TEXTURE);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND1_RGB, GL_SRC_COLOR);
        glTexEnvf(GL_TEXTURE_ENV, GL_RGB_SCALE, 2.0f);
        glTexEnvi(GL_TEXTURE_ENV, GL_COMBINE_ALPHA, GL_REPLACE);
        glTexEnvi(GL_TEXTURE_ENV, GL_SOURCE0_ALPHA, GL_PREVIOUS);
        glTexEnvi(GL_TEXTURE_ENV, GL_OPERAND0_ALPHA, GL_SRC_ALPHA);
        glMatrixMode(GL_MODELVIEW);
        glLoadIdentity();
        float flScale = 0.5f / pLight->m_flHalf;
        const float s[4] = {flScale, 0, 0, 0.5f - pLight->m_aCentre[0] * flScale}, t[4] = {0, 0, flScale, 0.5f - pLight->m_aCentre[1] * flScale};
        glTexGeni(GL_S, GL_TEXTURE_GEN_MODE, GL_EYE_LINEAR);
        glTexGeni(GL_T, GL_TEXTURE_GEN_MODE, GL_EYE_LINEAR);
        glTexGenfv(GL_S, GL_EYE_PLANE, s);
        glTexGenfv(GL_T, GL_EYE_PLANE, t);
        glEnable(GL_TEXTURE_GEN_S);
        glEnable(GL_TEXTURE_GEN_T);
    }

    if (scene.m_bSquared)
        SquareLight(pLight != nullptr);

    uint32_t u32Bound = ~0u;  // which of the vertex buffers
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glEnableClientState(GL_VERTEX_ARRAY);
    for (GLenum unit : {GL_TEXTURE0, GL_TEXTURE1}) {
        glClientActiveTexture(unit);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    }

    float flUnseen = std::min(1.0f, scene.m_flUnseenLight * 2.0f);
    int iBoundTexture = -2, iBoundPage = -2, iCulling = -1, iMasked = -1;
    bool bAdding = false;
    // The matrices that turn the vertices' numbers back into positions and UVs, loaded only when a draw's differ.
    const float *pflPositionLoaded = nullptr, *pflUvLoaded = nullptr, *pflLightLoaded = nullptr;
    auto same = [](const float *a, const float *b, int n) { return a != nullptr && std::memcmp(a, b, static_cast<size_t>(n) * 4) == 0; };
    auto loadUv = [](GLenum unit, const float *pflOrigin, const float *pflScale) {
        float m[16] = {pflScale[0], 0, 0, 0, 0, pflScale[1], 0, 0, 0, 0, 1, 0, pflOrigin[0], pflOrigin[1], 0, 1};
        glActiveTexture(unit);
        glMatrixMode(GL_TEXTURE);
        glLoadMatrixf(m);
    };
    DrawCounts counts{};
    for (const Draw &draw : scene.m_Draws) {
        const std::span<const uint16_t> indices = IndicesOf(scene, draw);
        if (indices.empty())
            continue;
        bool bBlack = scene.m_bHiding;
        for (int k = 0; k < 3 && bBlack; k++)
            bBlack = draw.m_aLow[k] >= scene.m_aHiddenLow[k] && draw.m_aHigh[k] <= scene.m_aHiddenHigh[k];
        const bool bMoved = Shifted(draw, pShift);
        if (!Visible(bMoved ? aShifted : pflViewProjection, draw.m_aLow, draw.m_aHigh))
            continue;
        if (bMoved != bProjectionShifted) {
            glMatrixMode(GL_PROJECTION);
            glLoadMatrixf(bMoved ? aShifted : pflViewProjection);
            bProjectionShifted = bMoved;
        }
        const Material &material = scene.m_Materials[draw.m_u16Material];
        if (material.m_i16Texture != iBoundTexture) {
            glActiveTexture(GL_TEXTURE0);
            if (material.m_i16Texture >= 0) {
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D, scene.m_Textures[static_cast<size_t>(material.m_i16Texture)]);
            } else if (scene.m_bSquared) {
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D, scene.m_aPlain[0]);
            } else {
                glDisable(GL_TEXTURE_2D);
            }
            iBoundTexture = material.m_i16Texture;
        }
        if (draw.m_i16Page != iBoundPage) {
            glActiveTexture(GL_TEXTURE1);
            if (draw.m_i16Page >= 0) {
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D, scene.m_Textures[static_cast<size_t>(scene.m_Pages[static_cast<size_t>(draw.m_i16Page)])]);
            } else if (scene.m_bSquared) {
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D, scene.m_aPlain[1]);
            } else {
                glDisable(GL_TEXTURE_2D);
            }
            iBoundPage = draw.m_i16Page;
        }
        float r = 1.0f, g = 1.0f, b = 1.0f;
        if (material.m_i16Texture < 0) {
            r = material.m_aColour[0] / 255.0f;
            g = material.m_aColour[1] / 255.0f;
            b = material.m_aColour[2] / 255.0f;
        }
        bool bAdded = (material.m_u16Flags & MATERIAL_ADDED) != 0;
        if (bAdded != bAdding) {  // (the last draws: the state goes back after them)
            glEnable(GL_BLEND);
            glBlendFunc(GL_ONE, GL_ONE);
            glDepthMask(GL_FALSE);
            bAdding = true;
        }
        if (bAdded) {
            r = scene.m_aTint[0];
            g = scene.m_aTint[1];
            b = scene.m_aTint[2];
        } else if (draw.m_i16Page < 0) {
            r *= flUnseen * scene.m_aTint[0];
            g *= flUnseen * scene.m_aTint[1];
            b *= flUnseen * scene.m_aTint[2];
        }
        if (bBlack)
            r = g = b = 0;
        glColor4f(r, g, b, 1.0f);
        int iTwoSided = (material.m_u16Flags & MATERIAL_TWO_SIDED) != 0 ? 1 : 0;
        if (iTwoSided != iCulling) {
            if (iTwoSided != 0)
                glDisable(GL_CULL_FACE);
            else
                glEnable(GL_CULL_FACE);
            iCulling = iTwoSided;
        }
        int iIsMasked = (material.m_u16Flags & MATERIAL_MASKED) != 0 && material.m_i16Texture >= 0 ? 1 : 0;
        if (iIsMasked != iMasked) {
            if (iIsMasked != 0)
                glEnable(GL_ALPHA_TEST);
            else
                glDisable(GL_ALPHA_TEST);
            iMasked = iIsMasked;
        }
        if (iIsMasked != 0)
            glAlphaFunc(GL_GEQUAL, material.m_flCut);

        if (!same(pflPositionLoaded, draw.m_aPositionOrigin, 6)) {
            float m[16] = {draw.m_aPositionScale[0], 0, 0, 0, 0, draw.m_aPositionScale[1], 0, 0, 0, 0, draw.m_aPositionScale[2], 0,
                           draw.m_aPositionOrigin[0], draw.m_aPositionOrigin[1], draw.m_aPositionOrigin[2], 1};
            glMatrixMode(GL_MODELVIEW);
            glLoadMatrixf(m);
            pflPositionLoaded = draw.m_aPositionOrigin;
        }
        if (material.m_i16Texture >= 0 && !same(pflUvLoaded, draw.m_aUvOrigin, 4)) {
            loadUv(GL_TEXTURE0, draw.m_aUvOrigin, draw.m_aUvScale);
            pflUvLoaded = draw.m_aUvOrigin;
        }
        if (draw.m_i16Page >= 0 && !same(pflLightLoaded, draw.m_aLightOrigin, 4)) {
            loadUv(GL_TEXTURE1, draw.m_aLightOrigin, draw.m_aLightScale);
            pflLightLoaded = draw.m_aLightOrigin;
        }

        if (draw.m_u32Buffer != u32Bound) {
            u32Bound = draw.m_u32Buffer;
            glBindBuffer(GL_ARRAY_BUFFER, scene.m_VertexBuffers[u32Bound]);
        }
        const char *pszBase = reinterpret_cast<const char *>(static_cast<uintptr_t>(draw.m_u32FirstVertex) * 16);
        glVertexPointer(3, GL_SHORT, 16, pszBase);
        glClientActiveTexture(GL_TEXTURE0);
        glTexCoordPointer(2, GL_SHORT, 16, pszBase + 8);
        glClientActiveTexture(GL_TEXTURE1);
        glTexCoordPointer(2, GL_SHORT, 16, pszBase + 12);
        glDrawRangeElements(GL_TRIANGLES, 0, draw.m_u32VertexCount - 1, static_cast<GLsizei>(indices.size()), GL_UNSIGNED_SHORT, indices.data());
        counts.m_iDraws++;
        counts.m_iTriangles += static_cast<int>(indices.size() / 3);
    }
    if (bAdding) {
        glDisable(GL_BLEND);
        glDepthMask(GL_TRUE);
    }
    if (bProjectionShifted) {
        glMatrixMode(GL_PROJECTION);
        glLoadMatrixf(pflViewProjection);
    }

    if (scene.m_bSquared)
        glDisable(GL_REGISTER_COMBINERS_NV);
    glDisableClientState(GL_VERTEX_ARRAY);
    if (pLight != nullptr) {
        glActiveTexture(GL_TEXTURE2);
        glDisable(GL_TEXTURE_GEN_S);
        glDisable(GL_TEXTURE_GEN_T);
        glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glDisable(GL_TEXTURE_2D);
    }
    for (GLenum unit : {GL_TEXTURE1, GL_TEXTURE0}) {
        glClientActiveTexture(unit);
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glActiveTexture(unit);
        glMatrixMode(GL_TEXTURE);
        glLoadIdentity();
        glDisable(GL_TEXTURE_2D);
    }
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_ALPHA_TEST);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    return counts;
}

// The depth alone of what DrawScene draws, without what is wholly behind flFarthest.
static DrawCounts DrawSceneDepth(const Scene &scene, const float *pflViewProjection, const SceneShift *pShift, float flFarthest)
{
    float aShifted[16];
    ShiftMatrix(pflViewProjection, pShift, aShifted);
    BeginSceneDraws(pflViewProjection);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glActiveTexture(GL_TEXTURE0);
    glClientActiveTexture(GL_TEXTURE0);
    glColor4f(1, 1, 1, 1);
    bool bProjectionShifted = false;
    std::optional<bool> culling;
    std::optional<uint32_t> bound;
    DrawCounts counts{};
    for (const Draw &draw : scene.m_Draws) {
        const Material &material = scene.m_Materials[draw.m_u16Material];
        const std::span<const uint16_t> indices = IndicesOf(scene, draw);
        if ((material.m_u16Flags & MATERIAL_ADDED) != 0 || draw.m_aHigh[2] < flFarthest || indices.empty())
            continue;
        const bool bMoved = Shifted(draw, pShift);
        if (!Visible(bMoved ? aShifted : pflViewProjection, draw.m_aLow, draw.m_aHigh))
            continue;
        if (bMoved != bProjectionShifted) {
            glMatrixMode(GL_PROJECTION);
            glLoadMatrixf(bMoved ? aShifted : pflViewProjection);
            bProjectionShifted = bMoved;
        }
        const bool bTwoSided = (material.m_u16Flags & MATERIAL_TWO_SIDED) != 0;
        if (culling != !bTwoSided) {
            if (bTwoSided)
                glDisable(GL_CULL_FACE);
            else
                glEnable(GL_CULL_FACE);
            culling = !bTwoSided;
        }
        const bool bMasked = (material.m_u16Flags & MATERIAL_MASKED) != 0 && material.m_i16Texture >= 0;
        if (bMasked) {  // (its texture's alpha cuts the shape; these come last)
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D, scene.m_Textures[static_cast<size_t>(material.m_i16Texture)]);
            glEnable(GL_ALPHA_TEST);
            glAlphaFunc(GL_GEQUAL, material.m_flCut);
            const float aUv[16] = {draw.m_aUvScale[0], 0, 0, 0, 0, draw.m_aUvScale[1], 0, 0, 0, 0, 1, 0, draw.m_aUvOrigin[0], draw.m_aUvOrigin[1], 0, 1};
            glMatrixMode(GL_TEXTURE);
            glLoadMatrixf(aUv);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        } else {
            glDisable(GL_TEXTURE_2D);
            glDisable(GL_ALPHA_TEST);
            glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        }
        const float aPlace[16] = {draw.m_aPositionScale[0], 0, 0, 0, 0, draw.m_aPositionScale[1], 0, 0, 0, 0, draw.m_aPositionScale[2], 0,
                                 draw.m_aPositionOrigin[0], draw.m_aPositionOrigin[1], draw.m_aPositionOrigin[2], 1};
        glMatrixMode(GL_MODELVIEW);
        glLoadMatrixf(aPlace);
        if (bound != draw.m_u32Buffer)
            glBindBuffer(GL_ARRAY_BUFFER, scene.m_VertexBuffers[draw.m_u32Buffer]);
        bound = draw.m_u32Buffer;
        const char *pszBase = reinterpret_cast<const char *>(static_cast<uintptr_t>(draw.m_u32FirstVertex) * 16);
        glVertexPointer(3, GL_SHORT, 16, pszBase);
        if (bMasked)
            glTexCoordPointer(2, GL_SHORT, 16, pszBase + 8);
        glDrawRangeElements(GL_TRIANGLES, 0, draw.m_u32VertexCount - 1, static_cast<GLsizei>(indices.size()), GL_UNSIGNED_SHORT, indices.data());
        counts.m_iDraws++;
        counts.m_iTriangles += static_cast<int>(indices.size() / 3);
    }
    if (bProjectionShifted) {
        glMatrixMode(GL_PROJECTION);
        glLoadMatrixf(pflViewProjection);
    }
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glDisable(GL_TEXTURE_2D);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_ALPHA_TEST);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    return counts;
}

DrawCounts DrawSceneKept(const Scene &scene, const float *pflViewProjection, const SceneLight *pLight, const SceneShift *pShift, float flFarthest)
{
    View now;
    std::copy_n(pflViewProjection, 16, now.m_Matrix.begin());
    if (pShift != nullptr)
        std::copy_n(pShift->m_aOffset, 3, now.m_Offset.begin());
    std::copy_n(scene.m_aTint, 3, now.m_Tint.begin());
    if (scene.m_bHiding) {
        std::copy_n(scene.m_aHiddenLow, 3, now.m_Hidden.begin());
        std::copy_n(scene.m_aHiddenHigh, 3, now.m_Hidden.begin() + 3);
    }
    now.m_bShifted = pShift != nullptr;
    now.m_bLit = pLight != nullptr;
    now.m_bHiding = scene.m_bHiding;
    now.m_flSlant = g_flSlantSamples;
    g_Kept.m_bShown = false;
    if (g_Kept.m_Target.m_Framebuffer == 0 || now != g_Kept.m_View) {
        g_Kept.m_View = now;
        g_Kept.m_iFrames = 0;
        g_Kept.m_bDrawn = false;
        return DrawScene(scene, pflViewProjection, pLight, pShift);
    }
    if (!g_Kept.m_bDrawn && ++g_Kept.m_iFrames < KEEP_AFTER)
        return DrawScene(scene, pflViewProjection, pLight, pShift);
    if (!g_Kept.m_bDrawn) {
        GLint into = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING_EXT, &into);
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, g_Kept.m_Target.m_Framebuffer);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        DrawScene(scene, pflViewProjection, pLight, pShift);
        g_Kept.m_bCulling = glIsEnabled(GL_CULL_FACE) == GL_TRUE;
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, static_cast<GLuint>(into));
        g_Kept.m_bDrawn = true;
    }
    post::Cover(g_Kept.m_Target.m_Colour);
    const DrawCounts counts = DrawSceneDepth(scene, pflViewProjection, pShift, flFarthest);
    if (g_Kept.m_bCulling)
        glEnable(GL_CULL_FACE);
    else
        glDisable(GL_CULL_FACE);
    g_Kept.m_bShown = true;
    return counts;
}

void DrawSceneGlow(const Scene &scene, const float *pflViewProjection, const float flEye[3], const float flLow[3], const float flHigh[3], const OutlineLight &light, float flAcross)
{
    auto found = std::find_if(scene.m_Glows.begin(), scene.m_Glows.end(), [&](const GlowMesh &glow) {
        return std::abs(glow.m_aLow[0] - flLow[0]) + std::abs(glow.m_aLow[1] - flLow[1]) + std::abs(glow.m_aLow[2] - flLow[2]) < 0.001f;
    });
    if (found == scene.m_Glows.end() || !Visible(pflViewProjection, flLow, flHigh))
        return;
    const GlowMesh &glow = *found;
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(pflViewProjection);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glActiveTexture(GL_TEXTURE1);
    glDisable(GL_TEXTURE_2D);
    glActiveTexture(GL_TEXTURE0);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_ALPHA_TEST);
    glBindBuffer(GL_ARRAY_BUFFER, scene.m_GlowBuffer);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glEnableClientState(GL_VERTEX_ARRAY);
    glVertexPointer(3, GL_SHORT, 8, reinterpret_cast<const void *>(static_cast<uintptr_t>(glow.m_u32FirstVertex) * 8));
    const float aPlace[16] = {glow.m_aScale[0], 0, 0, 0, 0, glow.m_aScale[1], 0, 0, 0, 0, glow.m_aScale[2], 0, glow.m_aOrigin[0], glow.m_aOrigin[1], glow.m_aOrigin[2], 1};
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(aPlace);
    // The parts on the screen, or so near its edge that one moved a few pixels comes in; those that follow each other as one draw.
    std::vector<std::pair<uint32_t, uint32_t>> runs;  // the first index, how many
    const float flRound = std::atan2(flEye[0] - glow.m_aOrigin[0], flEye[2] - glow.m_aOrigin[2]) / static_cast<float>(M_PI);  // -1 to 1
    const uint32_t *pu32View = glow.m_aViews[std::clamp(static_cast<int>((flRound + 1) / 2 * GlowMesh::VIEWS), 0, GlowMesh::VIEWS - 1)];
    for (uint32_t i = 0; i < pu32View[1]; i++) {
        const GlowPart &part = scene.m_GlowParts[glow.m_u32FirstPart + pu32View[0] + i];
        constexpr float ROOM = 0.04f;
        const float aFrom[3] = {part.m_aLow[0] - ROOM, part.m_aLow[1] - ROOM, part.m_aLow[2] - ROOM}, aTo[3] = {part.m_aHigh[0] + ROOM, part.m_aHigh[1] + ROOM, part.m_aHigh[2] + ROOM};
        if (!Visible(pflViewProjection, aFrom, aTo))
            continue;
        if (!runs.empty() && runs.back().first + runs.back().second == part.m_u32FirstIndex)
            runs.back().second += part.m_u32IndexCount;
        else
            runs.emplace_back(part.m_u32FirstIndex, part.m_u32IndexCount);
    }
    auto drawMesh = [&]() {
        for (const auto &[start, count] : runs)
            glDrawRangeElements(GL_TRIANGLES, 0, glow.m_u32VertexCount - 1, static_cast<GLsizei>(count), GL_UNSIGNED_SHORT,
                                scene.m_GlowIndices.data() + glow.m_u32FirstIndex + start);
    };

    // An edge is where the depth jumps by more than 1.5 cm + 0.4 % of the distance (EdgeDepthMin, EdgeDepthRel). The wall beside a prop
    // seen at a slant can be a little nearer than the prop's edge: the halo shows over what is up to 5 cm and a fiftieth of the distance
    // before it (HaloDepthTol, HaloDepthRel). Depth is a x w + b over w, w the distance: added before the division, b x part / w is so much
    // of every pixel's own distance, and a length is right at the prop's middle.
    // The PC compares both sides of a pixel, so a slope is no edge; here a wide ring asks for a bigger jump instead, 2.5 cm more a pixel.
    float aEdge[OutlineLight::RINGS] = {}, flNearer = 0, flFront = 0;
    {
        const float *m = pflViewProjection;
        float flForward = m[3] * m[3] + m[7] * m[7] + m[11] * m[11], a = (m[2] * m[3] + m[6] * m[7] + m[10] * m[11]) / flForward, b = m[14] - a * m[15];
        const float *pflMiddle = glow.m_aOrigin;
        float flDistance = std::max(m[3] * pflMiddle[0] + m[7] * pflMiddle[1] + m[11] * pflMiddle[2] + m[15], 0.3f);
        flNearer = b * (0.05f / flDistance + 0.02f);
        flFront = b * 0.012f / flDistance;
        for (int i = 0; i < OutlineLight::RINGS; i++)
            aEdge[i] = b * ((0.015f + 0.025f * std::max(light.m_aInside[i].m_flPixels - 2, 0.0f)) / flDistance + 0.004f);
    }
    auto shift = [&](float flPixelsX, float flPixelsY, float flDepth) {
        float x = flPixelsX * flAcross / 320, y = flPixelsY / 240;
        float aShifted[16];
        for (int iColumn = 0; iColumn < 4; iColumn++) {
            const float *pflFrom = pflViewProjection + iColumn * 4;
            float *pflTo = aShifted + iColumn * 4;
            pflTo[0] = pflFrom[0] + x * pflFrom[3];
            pflTo[1] = pflFrom[1] + y * pflFrom[3];
            pflTo[2] = pflFrom[2];
            pflTo[3] = pflFrom[3];
        }
        aShifted[14] += flDepth;
        glMatrixMode(GL_PROJECTION);
        glLoadMatrixf(aShifted);
        drawMesh();
    };
    glClearStencil(0);
    glClear(GL_STENCIL_BUFFER_BIT);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_ALWAYS, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    glDisable(GL_BLEND);
    shift(0, 0, flFront);  // the real thing is in the depth already, and the light mesh is a little off it, more where it is seen at a slant
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    // Light adds up on the screen as new + old (1 - new): the curve is steep at first and flat near white.
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE_MINUS_DST_COLOR, GL_ONE);
    glStencilFunc(GL_EQUAL, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);  // once a pixel
    glColor3fv(light.m_aTint);
    drawMesh();

    const bool bHeavy = glow.m_u32VertexCount > 3000;  // (the armour, the mirror)
    static const float WAYS[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {0.7071f, 0.7071f}, {-0.7071f, -0.7071f}, {0.7071f, -0.7071f}, {-0.7071f, 0.7071f}};
    // Inside: the prop moved four ways, each way counted only where the ones before it covered too. What not all of them cover is nearer
    // to an edge than the ring's width: the prop's own outline, or a plate standing before the one behind it. The rings lie in each
    // other, so each adds what it has more than the next.
    GLint mark = 2;
    for (int i = 0; i < OutlineLight::RINGS; i++) {
        const OutlineLight::Ring &ring = light.m_aInside[i];
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
        for (int iWay = 0; iWay < 4; iWay++) {
            glStencilFunc(GL_EQUAL, mark + iWay, 0xFF);
            shift(WAYS[iWay][0] * ring.m_flPixels, WAYS[iWay][1] * ring.m_flPixels, aEdge[i]);
        }
        mark += 4;
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        const float *pflNext = i + 1 < OutlineLight::RINGS ? light.m_aInside[i + 1].m_aColour : light.m_aTint;
        float aMore[3];
        for (int c = 0; c < 3; c++)
            aMore[c] = std::max(ring.m_aColour[c] - pflNext[c], 0.0f) / std::max(1 - pflNext[c], 0.01f);
        glColor3fv(aMore);
        glStencilFunc(GL_GREATER, mark, 0xFF);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        shift(0, 0, flFront);
    }
    // What stands before the prop is inside its outline, not beside it (the books on the pile): the halo leaves out the prop's whole
    // shape, its hidden parts too.
    glDisable(GL_DEPTH_TEST);
    glStencilFunc(GL_ALWAYS, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    drawMesh();
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glEnable(GL_DEPTH_TEST);
#ifdef GLOW_TEST
    // The test build: what the stencil marks, in green, in the place of the line.
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_ALPHA_TEST);
    glStencilFunc(GL_EQUAL, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    glColor4f(0, 1, 0, 0.6f);
    glBegin(GL_QUADS);
    glVertex3f(-1, -1, 0);
    glVertex3f(1, -1, 0);
    glVertex3f(1, 1, 0);
    glVertex3f(-1, 1, 0);
    glEnd();
    glEnable(GL_DEPTH_TEST);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
#endif
    glStencilFunc(GL_EQUAL, 0, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
    // Outside: the prop moved out, the nearest ring first; each marks where it adds, so the next adds only round it.
    for (int i = 0; i < OutlineLight::RINGS; i++) {
        const OutlineLight::Ring &ring = light.m_aOutside[i];
        glColor3fv(ring.m_aColour);
        for (int iWay = 0; iWay < (i == 0 || bHeavy ? 4 : 8); iWay++)
            shift(WAYS[iWay][0] * ring.m_flPixels, WAYS[iWay][1] * ring.m_flPixels, flNearer);
    }
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(pflViewProjection);

    glDisable(GL_STENCIL_TEST);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    glDisable(GL_BLEND);
    glDisable(GL_ALPHA_TEST);
    glDepthMask(GL_TRUE);
    glDisableClientState(GL_VERTEX_ARRAY);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}
