// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// Thins a mesh for the console with meshoptimizer: keeps a subset of its vertices (texture coordinates and normals stay
// exact), as far as an absolute error allows, then orders each part's triangles for the vertex cache.
// usage: simplify IN OUT ERROR [MIN_RATIO]
//   IN:  u32 vertex count, u32 part count, per part u32 first vertex and u32 index count, vertices (x y z nx ny nz u v as
//        floats), then each part's u32 indices (into the whole vertex list)
//   OUT: per part u32 index count, then the indices
// ERROR is in the positions' units; MIN_RATIO (default 0) keeps at least that share of the triangles.
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <vector>
#include "meshoptimizer.h"

int main(int argc, char **argv) {
    if (argc < 4) { std::fprintf(stderr, "usage: simplify IN OUT ERROR [MIN_RATIO]\n"); return 2; }
    std::FILE *in = std::fopen(argv[1], "rb");
    if (!in) { std::perror(argv[1]); return 1; }
    float error = std::strtof(argv[3], nullptr);
    float minRatio = argc > 4 ? std::strtof(argv[4], nullptr) : 0.0f;
    uint32_t vertexCount = 0, partCount = 0;
    std::fread(&vertexCount, 4, 1, in);
    std::fread(&partCount, 4, 1, in);
    std::vector<uint32_t> firstVertex(partCount), partIndexCount(partCount);
    for (uint32_t p = 0; p < partCount; ++p) {
        std::fread(&firstVertex[p], 4, 1, in);
        std::fread(&partIndexCount[p], 4, 1, in);
    }
    std::vector<float> vertices(size_t(vertexCount) * 8);
    std::fread(vertices.data(), 4, vertices.size(), in);
    std::vector<uint32_t> indices;
    std::vector<uint32_t> owner(vertexCount);
    for (uint32_t p = 0; p < partCount; ++p) {
        size_t start = indices.size();
        indices.resize(start + partIndexCount[p]);
        std::fread(indices.data() + start, 4, partIndexCount[p], in);
        uint32_t end = p + 1 < partCount ? firstVertex[p + 1] : vertexCount;
        for (uint32_t v = firstVertex[p]; v < end; ++v) owner[v] = p;
    }
    std::fclose(in);

    const float weights[5] = {0.3f, 0.3f, 0.3f, 1.0f, 1.0f};  // normal, then texture coordinates
    std::vector<uint32_t> result(indices.size());
    size_t target = size_t(indices.size() / 3 * minRatio) * 3;
    float reached = 0.0f;
    size_t count = meshopt_simplifyWithAttributes(result.data(), indices.data(), indices.size(), vertices.data(),
        vertexCount, 32, vertices.data() + 3, 32, weights, 5, nullptr, target, error,
        meshopt_SimplifyErrorAbsolute, &reached);
    result.resize(count);

    std::vector<std::vector<uint32_t>> parts(partCount);
    for (size_t i = 0; i < count; i += 3) {
        auto &part = parts[owner[result[i]]];
        part.insert(part.end(), result.begin() + i, result.begin() + i + 3);
    }
    std::FILE *out = std::fopen(argv[2], "wb");
    for (auto &part : parts) {
        meshopt_optimizeVertexCache(part.data(), part.data(), part.size(), vertexCount);
        uint32_t n = uint32_t(part.size());
        std::fwrite(&n, 4, 1, out);
        std::fwrite(part.data(), 4, part.size(), out);
    }
    std::fclose(out);
    std::fprintf(stderr, "%zu -> %zu triangles, error %g\n", indices.size() / 3, count / 3, reached);
    return 0;
}
