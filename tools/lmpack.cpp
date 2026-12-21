// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// Packs lightmap charts (shapes on a grid of 4 x 4 texel blocks) into pages, for tools/lmpack.py.
//
// input (little endian, stdin or a file): u32 pages, per page u32 width u32 height (blocks); u32 shapes, per shape
//   u32 id, u32 group, u32 width, u32 height, then height x width bytes (1: a block of the shape).
// output (text): per placed shape "id page x y orientation" (the shape turned and mirrored, then its corner at x, y),
//   "id -1" for one that fits nowhere, in the order of placing.
// A shape is placed on the page, in the orientation, at the spot that leaves the lowest top edge, tried on the page its group
// (the draw it belongs to) was first placed on, then on the others in order; biggest first.
// build: g++ -O2 -o lmpack lmpack.cpp
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

typedef uint64_t u64;

struct Shape {
    uint32_t id, group, w, h;
    std::vector<uint8_t> mask;
    int area;
};

struct Oriented {
    int w, h, orient;
    std::vector<uint8_t> mask;
    std::vector<std::vector<std::pair<int, int>>> runs;  // per row: start, length
};

static Oriented orient_shape(const Shape &s, int o) {
    Oriented r;
    bool t = o & 4, fx = o & 1, fy = o & 2;
    r.orient = o;
    int w = t ? s.h : s.w, h = t ? s.w : s.h;
    r.w = w; r.h = h;
    r.mask.assign(static_cast<size_t>(w) * h, 0);
    for (int y = 0; y < static_cast<int>(s.h); y++)
        for (int x = 0; x < static_cast<int>(s.w); x++) {
            if (!s.mask[static_cast<size_t>(y) * s.w + x])
                continue;
            int nx = x, ny = y;
            if (t) std::swap(nx, ny);
            if (fx) nx = w - 1 - nx;
            if (fy) ny = h - 1 - ny;
            r.mask[static_cast<size_t>(ny) * w + nx] = 1;
        }
    r.runs.resize(h);
    for (int y = 0; y < h; y++) {
        int x = 0;
        while (x < w) {
            if (!r.mask[static_cast<size_t>(y) * w + x]) { x++; continue; }
            int e = x;
            while (e < w && r.mask[static_cast<size_t>(y) * w + e]) e++;
            r.runs[y].push_back({x, e - x});
            x = e;
        }
    }
    return r;
}

struct Page {
    int w, h, words;
    std::vector<u64> bits;  // h rows of `words` words; bit x of a row: block x taken
    std::vector<int> freeCount;
    int firstOpen = 0;
    u64 *row(int y) { return bits.data() + static_cast<size_t>(y) * words; }
};

static void shift_right(const u64 *in, u64 *out, int words, int s) {  // out bit x = in bit x + s
    int ws = s >> 6, bs = s & 63;
    for (int i = 0; i < words; i++) {
        u64 lo = i + ws < words ? in[i + ws] : 0;
        u64 hi = i + ws + 1 < words ? in[i + ws + 1] : 0;
        out[i] = bs ? (lo >> bs) | (hi << (64 - bs)) : lo;
    }
}

static void smear(const u64 *in, u64 *out, int words, int len, u64 *tmp) {  // out bit x = any in bit x .. x + len - 1
    std::memcpy(out, in, words * sizeof(u64));
    int cur = 1;
    while (cur * 2 <= len) {
        shift_right(out, tmp, words, cur);
        for (int i = 0; i < words; i++) out[i] |= tmp[i];
        cur *= 2;
    }
    if (cur < len) {
        shift_right(out, tmp, words, len - cur);
        for (int i = 0; i < words; i++) out[i] |= tmp[i];
    }
}

// The first y (from `from`) and then x where the shape fits, or false.
static bool find_spot(Page &p, const Oriented &o, int from, int limitTop, int &bx, int &by) {
    if (o.w > p.w || o.h > p.h)
        return false;
    int words = p.words;
    std::vector<u64> ok(words), sm(words), sh(words), tmp(words);
    for (int y = std::max(from, p.firstOpen); y + o.h <= p.h && y + o.h <= limitTop; y++) {
        for (int i = 0; i < words; i++) ok[i] = ~0ull;
        // positions x past p.w - o.w are out
        bool alive = true;
        for (int r = 0; r < o.h && alive; r++) {
            const u64 *occ = p.row(y + r);
            for (auto &run : o.runs[r]) {
                smear(occ, sm.data(), words, run.second, tmp.data());
                shift_right(sm.data(), sh.data(), words, run.first);
                bool any = false;
                for (int i = 0; i < words; i++) { ok[i] &= ~sh[i]; any |= ok[i] != 0; }
                if (!any) { alive = false; break; }
            }
        }
        if (!alive) continue;
        int last = p.w - o.w;  // the corner must leave the shape on the page
        for (int i = 0; i < words; i++) {
            u64 v = ok[i];
            if (i * 64 > last) break;
            if (!v) continue;
            int x = i * 64 + __builtin_ctzll(v);
            if (x <= last) { bx = x; by = y; return true; }
            break;
        }
    }
    return false;
}

static void place(Page &p, const Oriented &o, int x, int y) {
    for (int r = 0; r < o.h; r++) {
        u64 *row = p.row(y + r);
        for (auto &run : o.runs[r])
            for (int k = 0; k < run.second; k++) {
                int b = x + run.first + k;
                row[b >> 6] |= 1ull << (b & 63);
            }
        p.freeCount[y + r] -= 0;
    }
    while (p.firstOpen < p.h) {
        u64 *row = p.row(p.firstOpen);
        bool full = true;
        for (int b = 0; b < p.w && full; b += 64) {
            u64 want = p.w - b >= 64 ? ~0ull : ((1ull << (p.w - b)) - 1);
            if ((row[b >> 6] & want) != want) full = false;
        }
        if (!full) break;
        p.firstOpen++;
    }
}

int main(int argc, char **argv) {
    FILE *f = argc > 1 ? std::fopen(argv[1], "rb") : stdin;
    if (!f) { std::fprintf(stderr, "no input\n"); return 2; }
    auto rd = [&]() { uint32_t v; if (std::fread(&v, 4, 1, f) != 1) { std::fprintf(stderr, "short input\n"); std::exit(2); } return v; };
    std::vector<Page> pages(rd());
    for (auto &p : pages) {
        p.w = rd(); p.h = rd(); p.words = (p.w + 63) / 64;
        p.bits.assign(static_cast<size_t>(p.h) * p.words, 0);
        p.freeCount.assign(p.h, p.w);
    }
    std::vector<Shape> shapes(rd());
    for (auto &s : shapes) {
        s.id = rd(); s.group = rd(); s.w = rd(); s.h = rd();
        s.mask.resize(static_cast<size_t>(s.w) * s.h);
        if (std::fread(s.mask.data(), 1, s.mask.size(), f) != s.mask.size()) return 2;
        s.area = 0;
        for (auto v : s.mask) s.area += v;
    }
    std::vector<int> order(shapes.size());
    for (size_t i = 0; i < order.size(); i++) order[i] = static_cast<int>(i);
    // The big shapes first, by area; the small ones that fill the gaps a group (draw) at a time, so a draw's small shapes
    // mostly land on one page and the draw is not split into many.
    const int BIG = std::getenv("LMPACK_BIG") ? std::atoi(std::getenv("LMPACK_BIG")) : 4096;
    std::stable_sort(order.begin(), order.end(), [&](int a, int b) {
        bool ba = shapes[a].area >= BIG, bb = shapes[b].area >= BIG;
        if (ba != bb) return ba;
        if (ba) return shapes[a].area > shapes[b].area;
        if (shapes[a].group != shapes[b].group) return shapes[a].group < shapes[b].group;
        return shapes[a].area > shapes[b].area;
    });
    std::map<uint32_t, int> home;
    int failed = 0;
    for (int idx : order) {
        const Shape &s = shapes[idx];
        std::vector<Oriented> variants;
        for (int o = 0; o < 8; o++) {
            Oriented v = orient_shape(s, o);
            bool dup = false;
            for (auto &u : variants) if (u.w == v.w && u.h == v.h && u.mask == v.mask) { dup = true; break; }
            if (!dup) variants.push_back(std::move(v));
        }
        std::vector<int> tryPages;
        auto h = home.find(s.group);
        if (h != home.end()) tryPages.push_back(h->second);
        for (int p = 0; p < static_cast<int>(pages.size()); p++)
            if (h == home.end() || h->second != p) tryPages.push_back(p);
        bool done = false;
        for (int pi : tryPages) {
            Page &p = pages[pi];
            int bestTop = 1 << 30, bestX = 0, bestY = 0, bestV = -1;
            for (size_t v = 0; v < variants.size(); v++) {
                int x, y;
                if (!find_spot(p, variants[v], 0, bestTop, x, y)) continue;
                int top = y + variants[v].h;
                if (top < bestTop || (top == bestTop && x < bestX)) { bestTop = top; bestX = x; bestY = y; bestV = static_cast<int>(v); }
            }
            if (bestV >= 0) {
                place(p, variants[bestV], bestX, bestY);
                if (h == home.end()) home[s.group] = pi;
                std::printf("%u %d %d %d %d\n", s.id, pi, bestX, bestY, variants[bestV].orient);
                done = true;
                break;
            }
        }
        if (!done) { std::printf("%u -1\n", s.id); failed++; }
    }
    std::fprintf(stderr, "%zu shapes, %d did not fit\n", shapes.size(), failed);
    return failed ? 1 : 0;
}
