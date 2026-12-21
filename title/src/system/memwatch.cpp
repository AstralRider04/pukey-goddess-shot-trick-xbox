// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "system/memwatch.hpp"

#ifdef MEMWATCH
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <xodk.hpp>

namespace memwatch {
namespace {

struct Low {
    char m_szPhase[28] = {};
    char m_szPicture[20] = {};  // the picture read last before the sample
    unsigned m_uFree = ~0u;     // KB
    unsigned m_uUsed = 0, m_uReserved = 0, m_uLargest = 0, m_uPending = 0, m_uOther = 0;  // the GPU's, KB, at that sample (pending: freed, waiting for the GPU; other: the rest of the 64 MB: heap, kernel, sound)
    unsigned m_uSeen = 0;
    char m_szHeld[100] = {};
};
constexpr int MOST = 40;
Low g_aLows[MOST];
int g_iCount = 0;
char g_szPhase[28] = "-";
char g_szPicture[20] = "-";
Low g_Overall;
unsigned g_uLowestLargest = ~0u;  // the smallest largest free GPU block seen (KB)
char g_szLowestLargestPhase[28] = {};
void (*g_fnDescribeHeld)(void *, char *, int) = nullptr;
void *g_pHeldContext = nullptr;

void Sample()
{
    unsigned uFree = static_cast<unsigned>(xodk::runtime::memory::GetAvailableMemoryBytes() / 1024);
    xodk::graphics::gpu::MemoryStatistics gpu = xodk::graphics::gpu::GetMemoryStatistics();
    unsigned uLargest = static_cast<unsigned>(gpu.largestFreeBlock / 1024);
    Low *pAt = nullptr;
    for (int i = 0; i < g_iCount; i++)
        if (std::strcmp(g_aLows[i].m_szPhase, g_szPhase) == 0)
            pAt = &g_aLows[i];
    if (pAt == nullptr && g_iCount < MOST) {
        pAt = &g_aLows[g_iCount++];
        std::snprintf(pAt->m_szPhase, sizeof pAt->m_szPhase, "%s", g_szPhase);
    }
    auto note = [&](Low &low) {
        low.m_uSeen++;
        if (uFree >= low.m_uFree)
            return;
        low.m_uFree = uFree;
        low.m_uUsed = static_cast<unsigned>(gpu.usedBytes / 1024);
        low.m_uReserved = static_cast<unsigned>(gpu.reservedBytes / 1024);
        low.m_uLargest = uLargest;
        low.m_uPending = static_cast<unsigned>(gpu.pendingFreeBytes / 1024);
        low.m_uOther = static_cast<unsigned>(xodk::runtime::memory::GetTotalMemoryBytes() / 1024) - uFree - low.m_uReserved;
        std::snprintf(low.m_szPicture, sizeof low.m_szPicture, "%s", g_szPicture);
        std::snprintf(low.m_szPhase, sizeof low.m_szPhase, "%s", g_szPhase);
        low.m_szHeld[0] = 0;
        if (g_fnDescribeHeld != nullptr)
            g_fnDescribeHeld(g_pHeldContext, low.m_szHeld, sizeof low.m_szHeld);
    };
    if (pAt != nullptr)
        note(*pAt);
    note(g_Overall);
    if (uLargest < g_uLowestLargest) {
        g_uLowestLargest = uLargest;
        std::snprintf(g_szLowestLargestPhase, sizeof g_szLowestLargestPhase, "%s", g_szPhase);
    }
}

}  // namespace

void Phase(const char *pszName)
{
    std::snprintf(g_szPhase, sizeof g_szPhase, "%s", pszName);
    if (char *pszComma = std::strchr(g_szPhase, ','))  // (the match adds its motes after a comma)
        *pszComma = 0;
}

void Loaded(const char *pszName)
{
    std::snprintf(g_szPicture, sizeof g_szPicture, "%s", pszName);
    Sample();
}

void Frame() { Sample(); }

void SetHeld(void (*fnDescribe)(void *, char *, int), void *pContext)
{
    g_fnDescribeHeld = fnDescribe;
    g_pHeldContext = pContext;
}

int Lines(char (*cText)[112], int iMost)
{
    int n = 0;
    if (n < iMost)
    {
        std::snprintf(cText[n++], 112, "LOW %u KB %s / %s  gpu %u/%u lg %u p %u o %u", g_Overall.m_uFree, g_Overall.m_szPhase, g_Overall.m_szPicture, g_Overall.m_uUsed, g_Overall.m_uReserved, g_Overall.m_uLargest, g_Overall.m_uPending, g_Overall.m_uOther);
        if (n < iMost)
            std::snprintf(cText[n++], 112, "%s", g_Overall.m_szHeld);
    }
    if (n < iMost)
        std::snprintf(cText[n++], 112, "smallest GPU block %u KB in %s", g_uLowestLargest, g_szLowestLargestPhase);
    int aOrder[MOST];
    for (int i = 0; i < g_iCount; i++)
        aOrder[i] = i;
    std::sort(aOrder, aOrder + g_iCount, [](int a, int b) { return g_aLows[a].m_uFree < g_aLows[b].m_uFree; });
    for (int i = 0; i < g_iCount && n < iMost; i++) {
        const Low &low = g_aLows[aOrder[i]];
        std::snprintf(cText[n++], 112, "%5u %-12s %-8s gpu %u/%u lg %u p %u o %u", low.m_uFree, low.m_szPhase, low.m_szPicture, low.m_uUsed, low.m_uReserved, low.m_uLargest, low.m_uPending, low.m_uOther);
        if (n < iMost && i < 5)
            std::snprintf(cText[n++], 112, " %s", low.m_szHeld);
    }
    return n;
}

}  // namespace memwatch
#endif
