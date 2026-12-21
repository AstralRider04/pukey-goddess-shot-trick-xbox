// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// Femme's lip sync (the PC's BCS_FamLipSyncComponent): while a line of hers sounds, a small or a large open mouth over her standing loops, by the
// line's loudness. tools/make_mouth.py worked out the changes of every line and tells how the game does it.
#pragma once

namespace mouth {

// After her picture was drawn: the mouth of the line that sounds now, if this clip (the pack's prefix) has mouths. flLeft and flTop: the corner of the
// movie's plane, flWidth and flHeight its size, in the units the picture was drawn in, at depth z. iFrame: the clip's, at 24 a second.
void Draw(const float *pflViewProjection, const char *pszClip, int iFrame, float flLeft, float flTop, float flWidth, float flHeight, float z);
void Preload();  // reads the pictures and changes now (else the first Draw does, in the middle of a frame)
void Free();     // the pictures, before the GL context goes

} // namespace mouth
