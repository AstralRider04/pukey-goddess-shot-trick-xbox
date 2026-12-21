// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The look of a story level (the game's LevelLook: DA_LevelLook_L2 to _L4, M_PP_LevelLook: docs/look.md): the finished picture of the scene
// put through the level's own colour tables, one for the place and one for Femme. In the match also what lies over it: level 2's red smoke and
// grain; level 3's pink windows, the smoke behind Femme and the marbled edges; level 4's coloured blobs and the mosaic round the edge. Level 1
// has none. Made by tools/make_look.py (title/data/look.bin).
#pragma once

#include <GL/gl.h>
#include <string>

namespace look {

// Once a frame, before the scene: reads the level's tables when the level changes, or between a match and the bar (there the PC mixes 0.6 of
// the table in). True: the scene is to be drawn into post's target, and Draw puts it on the screen.
bool Update(int iLevel, bool bMatch);
// Before the graphics go: gives the textures back, and Update reads them again.
void Release();

// What is drawn from here on, where it matters to the look: Femme has her own table, the scoreboard stays out of level 4's mosaic, and what
// stands in front of her stays out of level 3's smoke.
enum class Part { PLACE, FEMME, BOARD, GLASSES, FRONT, SEEN_THROUGH };
void Subject(Part part);
// Where Femme was drawn this frame (left, top, right, bottom in fractions of the screen; more than one are put together): her table is only
// drawn there. Without any, over the whole screen if a part was hers.
void FemmeBox(const float flBox[4]);
void GlassesBox(const float flBox[4]);  // the same for the glasses and the numbers, which get a part of her table at level 4
// After the last, in 2D: writes the parts into the target's alpha (the target still bound). The scene's matrix, for what is behind Femme.
void SubjectsDone(const float *pflViewProjection);

// In 2D, the screen bound and its depth still empty: the target's picture through the tables; then what lies over it. bToScreen: straight to the screen, whose memory the
// GPU writes faster than a texture's. Otherwise into a picture of their own (Picture), which DrawOver puts on the screen: with antialiasing every
// pass over the screen would write all its samples.
void Draw(bool bToScreen);
void DrawOver(double dblSeconds);
// Set by the debug menu: every table at 32 cubed, to compare the colours and the times. Otherwise 16 cubed, but for the place's at level 4, whose
// steps need the larger ones.
extern bool g_bLargeTables;
#ifdef _DEBUG
// For the log: the next Draw first times a pass of several kinds over the whole screen, and what it found is handed out once (empty before).
void Measure();
std::string Measured();
#endif
GLuint Picture();  // what DrawOver put on the screen last, when not straight to it (640 x 480, its rows up from the bottom), 0 without one

} // namespace look
