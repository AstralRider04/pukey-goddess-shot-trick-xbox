// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// Thins many models at once with meshoptimizer, each as far as its own error allows (tools/thin_scene.py).
// usage: reduce IN OUT
//   IN:  u32 models; for each: f32 error, u32 vertices, u32 indices, the vertices (x y z, then two pairs of texture
//        coordinates, all in metres, as floats), the u32 indices
//   OUT: for each model: u32 indices, then the indices
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>
#include "meshoptimizer.h"

constexpr size_t VERTEX_FLOATS = 7, VERTEX_BYTES = VERTEX_FLOATS * 4;
constexpr float WEIGHTS[4] = {0.5f, 0.5f, 0.5f, 0.5f};  // of the texture coordinates, against the place
constexpr int THREADS = 8;

struct Model {
    float error;
    std::vector<float> vertices;
    std::vector<uint32_t> indices;
};

template <typename T>
static bool Read(std::FILE *file, T *to, size_t count) {
    return std::fread(to, sizeof(T), count, file) == count;
}

static bool ReadModel(std::FILE *file, Model &model) {
    uint32_t sizes[2];
    if (!Read(file, &model.error, 1) || !Read(file, sizes, 2))
        return false;
    model.vertices.resize(sizes[0] * VERTEX_FLOATS);
    model.indices.resize(sizes[1]);
    return Read(file, model.vertices.data(), model.vertices.size()) && Read(file, model.indices.data(), model.indices.size());
}

static void Thin(Model &model) {
    std::vector<uint32_t> thinned(model.indices.size());
    thinned.resize(meshopt_simplifyWithAttributes(thinned.data(), model.indices.data(), model.indices.size(), model.vertices.data(),
        model.vertices.size() / VERTEX_FLOATS, VERTEX_BYTES, model.vertices.data() + 3, VERTEX_BYTES, WEIGHTS, 4, nullptr, 0, model.error,
        meshopt_SimplifyErrorAbsolute | meshopt_SimplifyPrune));
    model.indices = std::move(thinned);
}

int main(int argc, char **argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: reduce IN OUT\n");
        return 2;
    }
    std::FILE *in = std::fopen(argv[1], "rb");
    uint32_t count = 0;
    if (!in || !Read(in, &count, 1)) {
        std::perror(argv[1]);
        return 1;
    }
    std::vector<Model> models(count);
    for (Model &model : models)
        if (!ReadModel(in, model)) {
            std::fprintf(stderr, "%s ends too soon\n", argv[1]);
            return 1;
        }
    std::fclose(in);

    std::atomic<size_t> next{0};
    std::vector<std::thread> threads;
    for (int i = 0; i < THREADS; i++)
        threads.emplace_back([&] {
            for (size_t at; (at = next++) < models.size();)
                Thin(models[at]);
        });
    for (std::thread &thread : threads)
        thread.join();

    std::FILE *out = std::fopen(argv[2], "wb");
    if (!out) {
        std::perror(argv[2]);
        return 1;
    }
    for (const Model &model : models) {
        uint32_t size = static_cast<uint32_t>(model.indices.size());
        std::fwrite(&size, 4, 1, out);
        std::fwrite(model.indices.data(), 4, size, out);
    }
    return std::fclose(out) == 0 ? 0 : 1;
}
