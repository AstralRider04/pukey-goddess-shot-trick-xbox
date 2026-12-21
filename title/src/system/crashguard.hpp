// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// Debug builds (DEBUG=yes) and test builds with CRASH_GUARD=yes: what a crash was, for every thread that says CRASH_GUARD_HERE. Otherwise the
// kernel reboots the console (or xemu stalls) without a word. It is drawn as hex digits straight into the frame being shown, and added to
// crash_log.txt beside the program (not from a disc image, which cannot be written to). Debug builds go back to the dashboard 20 s later;
// CRASH_GUARD=yes stays. Look the addresses up in the same build's main.exe: tools/crash_lookup.sh.
// Lines on the screen, top to bottom: exception code (0xE0000001: the program gave up by itself, out of memory or an uncaught C++ exception); its
// address; the access type (0 read, 1 write, 8 execute); the address touched; the free memory (KB); then addresses found on the stack that follow a
// call, newest first (some are left over from earlier calls).
#pragma once

#if defined(CRASH_GUARD) || defined(_DEBUG)
#include <SDL3/SDL.h>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <xodk.hpp>

namespace crash {

struct Record {
    Record *m_pNext;
    void *m_pHandler;
};

inline const char *const GLYPHS[16][5] = {
    {"###", "# #", "# #", "# #", "###"}, {"## ", " # ", " # ", " # ", "###"}, {"###", "  #", "###", "#  ", "###"}, {"###", "  #", "###", "  #", "###"},
    {"# #", "# #", "###", "  #", "  #"}, {"###", "#  ", "###", "  #", "###"}, {"###", "#  ", "###", "# #", "###"}, {"###", "  #", "  #", "  #", "  #"},
    {"###", "# #", "###", "# #", "###"}, {"###", "# #", "###", "  #", "###"}, {"###", "# #", "###", "# #", "# #"}, {"## ", "# #", "## ", "# #", "## "},
    {"###", "#  ", "#  ", "#  ", "###"}, {"## ", "# #", "# #", "# #", "## "}, {"###", "#  ", "###", "#  ", "###"}, {"###", "#  ", "###", "#  ", "#  "},
};

inline void Number(volatile uint32_t *pu32Frame, int iLine, uint32_t u32Value, uint32_t u32Colour)
{
    constexpr int SCALE = 5, DIGIT_W = 4 * SCALE, LINE_H = 7 * SCALE + 3;
    for (int iDigit = 0; iDigit < 8; iDigit++) {
        const char *const *pszGlyph = GLYPHS[(u32Value >> (28 - iDigit * 4)) & 15];
        for (int iRow = 0; iRow < 5; iRow++)
            for (int iColumn = 0; iColumn < 3; iColumn++)
                if (pszGlyph[iRow][iColumn] == '#')
                    for (int y = 0; y < SCALE; y++)
                        for (int x = 0; x < SCALE; x++)
                            pu32Frame[(8 + iLine * LINE_H + iRow * SCALE + y) * 640 + 8 + iDigit * DIGIT_W + iColumn * SCALE + x] = u32Colour;
    }
}

// Draws the digits into the buffer being shown (cleared first).
inline void Paint(uint32_t u32Scanout, const uint32_t *pu32Values, int iCount)
{
    auto *pFrame = reinterpret_cast<volatile uint32_t *>(0x80000000u + u32Scanout);
    for (int i = 0; i < 640 * 480; i++)
        pFrame[i] = 0xFF000000;
    static const uint32_t COLOURS[] = {0xFFFF4040, 0xFFFFFF40, 0xFF40FF40, 0xFF40FFFF, 0xFFFFFFFF, 0xFFFF80FF};
    for (int iLine = 0; iLine < iCount; iLine++)
        Number(pFrame, iLine, pu32Values[iLine], COLOURS[iLine < 5 ? iLine : 5]);
}

inline char g_aWhere[96] = "-";      // what the game was doing, kept up to date by the main loop
inline char g_aPath[260] = "";      // of crash_log.txt, made while all is well
inline volatile long g_Reporting = 0;

// The program's code, from the XBE's own header (the first section is .text).
inline bool IsCode(uint32_t u32Address)
{
    const auto *pSection = *reinterpret_cast<const uint32_t *const *>(0x10000 + 0x120);
    return u32Address >= pSection[1] + 8 && u32Address < pSection[1] + pSection[2];
}

// Follows a call instruction (E8 with a displacement, or FF /2 in its lengths).
inline bool IsReturn(uint32_t u32Address)
{
    if (!IsCode(u32Address))
        return false;
    const auto *pCode = reinterpret_cast<const uint8_t *>(u32Address);
    if (pCode[-5] == 0xE8)
        return true;
    for (int iLength : {2, 3, 4, 6, 7})
        if (pCode[-iLength] == 0xFF && (pCode[1 - iLength] & 0x38) == 0x10)
            return true;
    return false;
}

[[noreturn]] inline void Report(uint32_t u32Code, uint32_t u32Address, uint32_t u32Access, uint32_t u32Touched, const uint32_t *pu32Registers, uint32_t u32Stack)
{
    if (__sync_lock_test_and_set(&g_Reporting, 1) != 0)
        for (;;)  // a second crash, of another thread or in here: the first one is what counts
            SDL_Delay(1000);
    constexpr int MOST = 40;
    uint32_t aValues[5 + MOST] = {u32Code, u32Address, u32Access, u32Touched, static_cast<uint32_t>(xodk::runtime::memory::GetAvailableMemoryBytes() >> 10)};
    int iCount = 5;
    uint32_t u32Base;
    __asm__ volatile("movl %%fs:4, %0" : "=r"(u32Base));
    if (u32Base > u32Stack && u32Base - u32Stack < 0x100000)
        for (uint32_t u32At = u32Stack & ~3u; u32At + 4 <= u32Base && iCount < 5 + MOST; u32At += 4)
            if (uint32_t u32Word = *reinterpret_cast<const uint32_t *>(u32At); IsReturn(u32Word))
                aValues[iCount++] = u32Word;
    auto show = [&](uint32_t &u32Painted) {  // the GPU may still flip buffers it was already given: whichever one is shown
        uint32_t u32Shown = *reinterpret_cast<volatile uint32_t *>(0xFD600800) & 0x07FFFFFF;
        if (u32Shown != u32Painted)
            Paint(u32Shown, aValues, iCount < 12 ? iCount : 12);
        u32Painted = u32Shown;
    };
    uint32_t u32Painted = 0xFFFFFFFF;
    show(u32Painted);
    // The file after the picture: writing it may fail if the heap is what broke.
    static char s_szText[2048];
    int n = std::snprintf(s_szText, sizeof s_szText, "--- crash %08X at %08X, access %d at %08X, after %.1f s, %u KB free, %s\r\nbuilt %s %s, stack %08X\r\n",
                          static_cast<unsigned>(u32Code), static_cast<unsigned>(u32Address), static_cast<int>(u32Access), static_cast<unsigned>(u32Touched),
                          static_cast<double>(SDL_GetTicksNS()) / 1e9, static_cast<unsigned>(aValues[4]), g_aWhere, __DATE__, __TIME__, static_cast<unsigned>(u32Stack));
    if (pu32Registers != nullptr)
        n += std::snprintf(s_szText + n, sizeof s_szText - static_cast<size_t>(n), "edi %08X esi %08X ebx %08X edx %08X ecx %08X eax %08X ebp %08X\r\n",
                           static_cast<unsigned>(pu32Registers[0]), static_cast<unsigned>(pu32Registers[1]), static_cast<unsigned>(pu32Registers[2]), static_cast<unsigned>(pu32Registers[3]),
                           static_cast<unsigned>(pu32Registers[4]), static_cast<unsigned>(pu32Registers[5]), static_cast<unsigned>(pu32Registers[6]));
    for (int i = 5; i < iCount; i++)
        n += std::snprintf(s_szText + n, sizeof s_szText - static_cast<size_t>(n), "%08X%s", static_cast<unsigned>(aValues[i]), (i - 4) % 8 == 0 || i == iCount - 1 ? "\r\n" : " ");
    std::printf("%s", s_szText);
    if (SDL_IOStream *pFile = SDL_IOFromFile(g_aPath, "ab")) {
        SDL_WriteIO(pFile, s_szText, static_cast<size_t>(n));
        SDL_CloseIO(pFile);
    }
#ifdef CRASH_GUARD
    for (;;)
        show(u32Painted);
#else
    for (int i = 0; i < 2000; i++) {
        show(u32Painted);
        SDL_Delay(10);
    }
    std::_Exit(1);
#endif
}

extern "C" inline int __cdecl Handler(void *pRecord, void *, void *pContext, void *)
{
    auto *r = static_cast<uint32_t *>(pRecord);
    auto *c = static_cast<uint32_t *>(pContext);
    // The context's registers stand around the address: edi esi ebx edx ecx eax ebp EIP cs eflags ESP.
    const uint32_t *pu32Registers = nullptr;
    uint32_t u32Stack = reinterpret_cast<uint32_t>(&pContext);
    for (int i = 8; i < 160; i++)
        if (c[i] == r[3] && (c[i + 1] & 0xFFFF) == 8) {
            pu32Registers = c + i - 7;
            u32Stack = c[i + 3];
            break;
        }
    Report(r[0], r[3], r[4] > 0 ? r[5] : 0xFFFFFFFF, r[4] > 1 ? r[6] : 0xFFFFFFFF, pu32Registers, u32Stack);
}

[[noreturn]] inline void GaveUp()
{
    uint32_t u32Here;
    Report(0xE0000001, reinterpret_cast<uint32_t>(__builtin_return_address(0)), 0xFFFFFFFF, 0xFFFFFFFF, nullptr, reinterpret_cast<uint32_t>(&u32Here));
}

// On the main thread, once.
inline void Prepare()
{
    const char *pszFolder = SDL_GetBasePath();
    std::snprintf(g_aPath, sizeof g_aPath, "%scrash_log.txt", pszFolder != nullptr ? pszFolder : "");
    std::set_terminate(GaveUp);
}

}  // namespace crash

// In the thread's first function: the handler first on its chain.
#define CRASH_GUARD_HERE \
    crash::Record crashRecord{nullptr, reinterpret_cast<void *>(crash::Handler)}; \
    do { \
        uint32_t chain; \
        __asm__ volatile("movl %%fs:0, %0" : "=r"(chain)); \
        crashRecord.m_pNext = reinterpret_cast<crash::Record *>(chain); \
        __asm__ volatile("movl %0, %%fs:0" : : "r"(&crashRecord) : "memory"); \
    } while (0)
#else
#define CRASH_GUARD_HERE
#endif
