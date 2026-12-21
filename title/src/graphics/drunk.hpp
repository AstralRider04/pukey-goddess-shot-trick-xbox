// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The PC's drunk screen effect (M_PostProcess_Drunk with MI_PostProcess_Drunk_00 to _04, set by GA_MainGame_UpdateDrunkEffect and
// BP_DrunkEffectPostProcess; docs/battle/presentation.md section 1): always on in a match, the screen's edges refracted by a
// scrolling water normal map through T_DrunkPostProcessMask, more the drunker the player is. The antialiased window cannot be
// copied by the GPU, so the bar's scene alone (no Femme, glasses, hands or widgets) is drawn into a small target every few frames
// while the camera moves, and a grid of quads shows it bent by the water over the scene, before what the PC draws above the
// post-process is drawn.
#pragma once

namespace drunk {

// A match begins (the GA spawns the effect: level 0) or ends. Begin reads data/drunk.bin (tools/make_drunk.py); false if it is
// not there (the effect is then off).
bool Begin();
void End();

// @SetDrunkEffectLevel (0 to 4) and @EnableDrunkEffect, from the story's scripts.
void SetLevel(int iLevel);
void Enable(bool bOn);

// Every frame: the player's alcohol as a fraction of their maximum (OnUpdateAlcohol sets the level when it changes: above 0.6 level 2,
// above 0.2 level 1, else 0).
void Update(float flSeconds, float flPlayerPercent);

// True while the effect is on and its tables are read.
bool Active();

// Before the scene each frame, with its matrix: true when the small target is bound for the bar's scene (draw it as the scene
// is drawn, nothing else, then EndBackground). It is wanted when the camera has moved a little or a second has passed,
// but only once while the bar's scene is still (SceneKept).
bool BeginBackground(const float *pflMatrix, bool bStill);
void EndBackground();

// Right after the bar's scene, before Femme and the rest: the target's picture bent by the water over the mask's area.
// Sets its own 2D state and ends it.
void Draw();

// A picture standing in the bar (the bound texture, whole, on a plane that faces the camera at z), bent as the bar behind it is. pflBox: where it came to, in fractions of the screen (left, top, right, bottom). The PC
// bends the whole picture, and Femme over a bar that moves without her floated above the counter.
void BentQuad(const float *pflViewProjection, float flLeft, float flTop, float flRight, float flBottom, float z, float *pflBox = nullptr);

// The test builds' overlay line.
const char *Debug();

} // namespace drunk
