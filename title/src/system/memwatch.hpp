// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// Test builds only (TITLE_TEST, SKIP_TITLE): the lowest free memory seen, per stage and picture, for the overlay. Free memory is read
// after every frame and after every picture is read (the low points are right after a load, before the next free). Nothing in the
// release build.
#pragma once

#if defined(TITLE_TEST) || defined(SKIP_TITLE)
#define MEMWATCH 1
namespace memwatch {
void Phase(const char *pszName);      // the stage the game is in now (the match's state)
void Loaded(const char *pszPicture);  // a picture was just read: sample and remember its name
void Frame();                         // sample the memory left
// What the game holds, for the overlay: called with the context at each new low point of a stage, it writes a short list of the
// picture lists loaded and their KB ("dr640 pd256 ...").
void SetHeld(void (*fnDescribe)(void *pContext, char *pszText, int iSize), void *pContext);
// The overlay's lines: the lowest point and the stages' lowest points, lowest first. Returns how many lines it wrote.
int Lines(char (*cText)[112], int iMost);
}
#else
namespace memwatch {
inline void Phase(const char *) {}
inline void Loaded(const char *) {}
inline void Frame() {}
inline void SetHeld(void (*)(void *, char *, int), void *) {}
}
#endif
