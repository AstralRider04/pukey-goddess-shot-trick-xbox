// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors
//
// Encodes a 16-bit PCM WAV file as XBox ADPCM (WAVE format 0x0069), the format the console's APU plays itself: the
// encoder of the main repo's tools/make_voices.py (a beam search over each block's codes), in C for whole songs.
//
//     xbadpcm IN.wav OUT.wav [--loop] [--width N]
//
// --loop makes a looping song a whole number of blocks long: the song is resampled (windowed sinc) to the nearest
// multiple of 64 frames, a change of pitch under 0.002 % for a song of a minute, so that it loops without the silence
// a padded last block would leave. Build: cc -O2 -o xbadpcm xbadpcm.c -lm

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { BLOCK_SAMPLES = 64, BLOCK_BYTES = 36, CODE_BYTES = 32, MAX_WIDTH = 16, MAX_WAYS = MAX_WIDTH * 3 };

static const int STEPS[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
    118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767,
};
static const int INDEX_CHANGES[8] = {-1, -1, -1, -1, 2, 4, 6, 8};

static int Clamp(int value, int low, int high) { return value < low ? low : value > high ? high : value; }

static void Decode(int code, int *predictor, int *index)
{
    int step = STEPS[*index];
    int change = step >> 3;
    if (code & 4) change += step;
    if (code & 2) change += step >> 1;
    if (code & 1) change += step >> 2;
    *predictor = Clamp(code & 8 ? *predictor - change : *predictor + change, -32768, 32767);
    *index = Clamp(*index + INDEX_CHANGES[code & 7], 0, 88);
}

static int Nearest(int sample, int predictor, int index)
{
    int step = STEPS[index], difference = sample - predictor, code = 0;
    if (difference < 0) { code = 8; difference = -difference; }
    if (difference >= step) { code |= 4; difference -= step; }
    if (difference >= step >> 1) { code |= 2; difference -= step >> 1; }
    if (difference >= step >> 2) code |= 1;
    return code;
}

static int Candidates(int sample, int predictor, int index, int codes[3])
{
    int code = Nearest(sample, predictor, index), magnitude = code & 7, sign = code & 8, count = 0;
    codes[count++] = code;
    if (magnitude < 7) codes[count++] = sign | (magnitude + 1);
    codes[count++] = magnitude > 0 ? (sign | (magnitude - 1)) : (sign ^ 8);
    return count;
}

typedef struct {
    double error;
    int predictor, index, start;
    uint8_t codes[BLOCK_SAMPLES];
} Way;

static int CompareWays(const void *a, const void *b)
{
    double x = ((const Way *)a)->error, y = ((const Way *)b)->error;
    return x < y ? -1 : x > y;
}

// The step indices worth starting a block with (make_voices.py's start_indices): of a spread and the carried one, the
// three that code the block's first 16 samples best with the plain encoder.
static int StartIndices(const int *samples, int carried, int out[3])
{
    int tried[32], count = 0;
    int spread[4] = {carried, carried - 4 < 0 ? 0 : carried - 4, carried + 4 > 88 ? 88 : carried + 4, -1};
    for (int i = 0; i < 3; i++) tried[count++] = spread[i];
    for (int s = 0; s < 89; s += 6) tried[count++] = s;
    double costs[32];
    int unique[32], uniqueCount = 0;
    for (int t = 0; t < count; t++) {
        int seen = 0;
        for (int u = 0; u < uniqueCount; u++) seen |= unique[u] == tried[t];
        if (seen) continue;
        int predictor = samples[0], index = tried[t];
        double cost = 0;
        for (int i = 1; i <= 16; i++) {
            Decode(Nearest(samples[i], predictor, index), &predictor, &index);
            cost += (double)(samples[i] - predictor) * (samples[i] - predictor);
        }
        costs[uniqueCount] = cost;
        unique[uniqueCount++] = tried[t];
    }
    // The three cheapest, ties to the lower index (the Python sorts (cost, start) pairs).
    int n = 0;
    for (; n < 3 && n < uniqueCount; n++) {
        int best = -1;
        for (int u = 0; u < uniqueCount; u++)
            if (costs[u] >= 0 && (best < 0 || costs[u] < costs[best] || (costs[u] == costs[best] && unique[u] < unique[best])))
                best = u;
        out[n] = unique[best];
        costs[best] = -1;
    }
    return n;
}

// One channel's block: the header (first sample, starting index), 32 code bytes; returns the next block's index.
static int EncodeBlock(const int *samples, int carried, int width, uint8_t header[4], uint8_t code_bytes[CODE_BYTES])
{
    static Way ways[MAX_WAYS * 3], kept[MAX_WIDTH];
    int starts[3], startCount = width == 1 ? (starts[0] = carried, 1) : StartIndices(samples, carried, starts);
    int keptCount = 0;
    for (int s = 0; s < startCount; s++) {
        Way *way = &kept[keptCount++];
        way->error = 0;
        way->predictor = samples[0];
        way->index = way->start = starts[s];
    }
    for (int i = 1; i < BLOCK_SAMPLES; i++) {
        int extendedCount = 0;
        for (int k = 0; k < keptCount; k++) {
            int codes[3], count = width == 1 ? (codes[0] = Nearest(samples[i], kept[k].predictor, kept[k].index), 1)
                                             : Candidates(samples[i], kept[k].predictor, kept[k].index, codes);
            for (int c = 0; c < count; c++) {
                Way *way = &ways[extendedCount++];
                *way = kept[k];
                Decode(codes[c], &way->predictor, &way->index);
                way->error += (double)(samples[i] - way->predictor) * (samples[i] - way->predictor);
                way->codes[i - 1] = (uint8_t)codes[c];
            }
        }
        qsort(ways, extendedCount, sizeof(Way), CompareWays);
        keptCount = 0;
        for (int e = 0; e < extendedCount && keptCount < width; e++) {
            int duplicate = 0;
            for (int k = 0; k < keptCount; k++)
                duplicate |= kept[k].index == ways[e].index && (kept[k].predictor >> 6) == (ways[e].predictor >> 6);
            if (!duplicate) kept[keptCount++] = ways[e];
        }
    }
    Way *best = &kept[0];
    best->codes[BLOCK_SAMPLES - 1] = 0;  // the 64th nibble, not used
    for (int i = 0; i < CODE_BYTES; i++) code_bytes[i] = best->codes[2 * i] | best->codes[2 * i + 1] << 4;
    int16_t first = (int16_t)samples[0];
    memcpy(header, &first, 2);
    header[2] = (uint8_t)best->start;
    header[3] = 0;
    return best->index;
}

static uint32_t U32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t U16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }

static void Put32(FILE *f, uint32_t v) { uint8_t b[4] = {v, v >> 8, v >> 16, v >> 24}; fwrite(b, 1, 4, f); }
static void Put16(FILE *f, uint16_t v) { uint8_t b[2] = {v, v >> 8}; fwrite(b, 1, 2, f); }

// The zeroth-order modified Bessel function (its series), for the Kaiser window.
static double BesselI0(double x)
{
    double sum = 1, term = 1;
    for (int k = 1; k < 40; k++) {
        term *= (x / 2) / k;
        sum += term * term;
    }
    return sum;
}

// Resamples each channel of a looping song from frames to target frames with a Kaiser-windowed sinc of 64 taps, its
// weights tabled at 1024 phases between samples (wrapping at the ends, as the song loops).
static int16_t *ResampleLoop(const int16_t *in, long frames, int channels, long target)
{
    enum { HALF = 32, TAPS = 2 * HALF, PHASES = 1024 };
    const double beta = 8.0, ratio = (double)frames / target;
    static float table[PHASES + 1][TAPS];
    for (int p = 0; p <= PHASES; p++) {
        double fraction = (double)p / PHASES, total = 0;
        for (int t = 0; t < TAPS; t++) {
            double x = (t - HALF + 1) - fraction, r = x / HALF;
            double w = (r <= -1 || r >= 1) ? 0 : (x == 0 ? 1 : sin(M_PI * x) / (M_PI * x)) * BesselI0(beta * sqrt(1 - r * r));
            table[p][t] = (float)w;
            total += w;
        }
        for (int t = 0; t < TAPS; t++) table[p][t] = (float)(table[p][t] / total);
    }
    int16_t *out = malloc((size_t)target * channels * sizeof(int16_t));
    for (long n = 0; n < target; n++) {
        double position = n * ratio;
        long centre = (long)floor(position);
        const float *weights = table[(int)lround((position - centre) * PHASES)];
        for (int c = 0; c < channels; c++) {
            double sum = 0;
            for (int t = 0; t < TAPS; t++) {
                long index = ((centre + t - HALF + 1) % frames + frames) % frames;
                sum += weights[t] * in[index * channels + c];
            }
            out[n * channels + c] = (int16_t)Clamp((int)lround(sum), -32768, 32767);
        }
    }
    return out;
}

int main(int argc, char **argv)
{
    const char *inPath = NULL, *outPath = NULL;
    int loop = 0, width = 8;
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--loop")) loop = 1;
        else if (!strcmp(argv[i], "--width") && i + 1 < argc) width = atoi(argv[++i]);
        else if (!inPath) inPath = argv[i];
        else outPath = argv[i];
    }
    if (!inPath || !outPath || width < 1 || width > MAX_WIDTH) {
        fprintf(stderr, "usage: xbadpcm IN.wav OUT.wav [--loop] [--width 1-16]\n");
        return 2;
    }
    FILE *in = fopen(inPath, "rb");
    if (!in) { perror(inPath); return 1; }
    fseek(in, 0, SEEK_END);
    long size = ftell(in);
    fseek(in, 0, SEEK_SET);
    uint8_t *file = malloc(size);
    if (fread(file, 1, size, in) != (size_t)size) { fprintf(stderr, "%s: short read\n", inPath); return 1; }
    fclose(in);
    if (size < 12 || memcmp(file, "RIFF", 4) || memcmp(file + 8, "WAVE", 4)) { fprintf(stderr, "%s: not a WAV file\n", inPath); return 1; }
    int channels = 0, bits = 0;
    uint32_t rate = 0, dataBytes = 0;
    const uint8_t *data = NULL;
    for (long at = 12; at + 8 <= size;) {
        uint32_t bytes = U32(file + at + 4);
        if (!memcmp(file + at, "fmt ", 4)) {
            if (U16(file + at + 8) != 1 && U16(file + at + 8) != 0xFFFE) { fprintf(stderr, "%s: not PCM\n", inPath); return 1; }
            channels = U16(file + at + 10);
            rate = U32(file + at + 12);
            bits = U16(file + at + 22);
        } else if (!memcmp(file + at, "data", 4)) {
            data = file + at + 8;
            dataBytes = bytes;
            if (at + 8 + (long)bytes > size) dataBytes = (uint32_t)(size - at - 8);
        }
        at += 8 + bytes + (bytes & 1);
    }
    if (!data || bits != 16 || channels < 1 || channels > 2) { fprintf(stderr, "%s: need 16-bit mono or stereo PCM\n", inPath); return 1; }
    long frames = dataBytes / (2 * channels);
    int16_t *pcm = malloc((size_t)frames * channels * sizeof(int16_t));
    memcpy(pcm, data, (size_t)frames * channels * sizeof(int16_t));
    long target = frames;
    if (loop && frames % BLOCK_SAMPLES) {
        long down = frames / BLOCK_SAMPLES * BLOCK_SAMPLES, up = down + BLOCK_SAMPLES;
        target = frames - down < up - frames ? down : up;
        int16_t *resampled = ResampleLoop(pcm, frames, channels, target);
        free(pcm);
        pcm = resampled;
    }
    long blocks = (target + BLOCK_SAMPLES - 1) / BLOCK_SAMPLES;
    FILE *out = fopen(outPath, "wb");
    if (!out) { perror(outPath); return 1; }
    uint32_t adpcmBytes = (uint32_t)(blocks * BLOCK_BYTES * channels);
    uint32_t blockAlign = BLOCK_BYTES * channels;
    fwrite("RIFF", 1, 4, out);
    Put32(out, 4 + (8 + 20) + (8 + 4) + (8 + adpcmBytes));
    fwrite("WAVEfmt ", 1, 8, out);
    Put32(out, 20);
    Put16(out, 0x0069); Put16(out, (uint16_t)channels); Put32(out, rate); Put32(out, rate * blockAlign / BLOCK_SAMPLES);
    Put16(out, (uint16_t)blockAlign); Put16(out, 4); Put16(out, 2); Put16(out, BLOCK_SAMPLES);
    fwrite("fact", 1, 4, out); Put32(out, 4); Put32(out, (uint32_t)target);
    fwrite("data", 1, 4, out); Put32(out, adpcmBytes);
    int carried[2] = {0, 0};
    for (long b = 0; b < blocks; b++) {
        uint8_t headers[2][4], codes[2][CODE_BYTES];
        for (int c = 0; c < channels; c++) {
            int samples[BLOCK_SAMPLES];
            for (int i = 0; i < BLOCK_SAMPLES; i++) {
                long frame = b * BLOCK_SAMPLES + i;
                samples[i] = frame < target ? pcm[frame * channels + c] : 0;
            }
            carried[c] = EncodeBlock(samples, carried[c], width, headers[c], codes[c]);
        }
        for (int c = 0; c < channels; c++) fwrite(headers[c], 1, 4, out);
        if (channels == 1) fwrite(codes[0], 1, CODE_BYTES, out);
        else
            for (int turn = 0; turn < CODE_BYTES; turn += 4)
                for (int c = 0; c < channels; c++) fwrite(codes[c] + turn, 1, 4, out);
    }
    fclose(out);
    printf("%s: %ld frames -> %ld (%+.5f %%), %u Hz, %d ch, %u bytes\n", outPath, frames, target,
           100.0 * (target - frames) / frames, rate, channels, adpcmBytes);
    return 0;
}
