// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// The scene drawn into a texture instead of the screen, for the effects that read it back (the negative pulse).
// The GPU draws it there itself: glCopyTexSubImage2D from the screen goes through the CPU in this SDK, a pixel at a time,
// which held every frame of a strong drink's pulse up on the console (and not in an emulator).
#pragma once

#include <GL/gl.h>
#include <GL/glext.h>

namespace post {

// A picture of the screen's size (640 x 480, a rectangle texture, its rows up from the bottom) to draw into, with its depth and stencil: 2.4 MB.
struct Target {
    GLuint m_Framebuffer = 0, m_Colour = 0, m_Depth = 0;
};
// Makes it and leaves it bound and cleared. False: it could not be made.
bool Make(Target &target);
void Free(Target &target);
void Cover(GLuint picture);  // such a picture over all of what is drawn into now; what it leaves set is listed there

// The scene's drawing goes into the target from here (made at its first use), cleared.
// False: it could not be made, and the scene goes to the screen as always.
bool Begin();
void End();  // back to the screen
void Free();
bool Held();
int Bytes();      // what it holds now
GLuint Colour();
void Show();      // the target's picture over the whole screen

// What stands behind the pause menu: one picture of it, drawn once. It has half the screen's lines, which makes it as soft as the PC's
// blur there (WB_GameMenu's BackgroundBlur, strength 3 of 1080 lines).
bool BeginStill(GLuint picture);  // from this picture (as Colour's); what is drawn until EndStill comes over it. False: it could not be made
void EndStill();
bool StillHeld();
void DrawStill();
void FreeStill();

} // namespace post
