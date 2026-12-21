// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "graphics/post.hpp"
#include "graphics/screen.hpp"

#include <cstdio>

namespace post {
namespace {
constexpr int WIDTH = screen::WIDE, HEIGHT = screen::TALL;
Target g_Scene;
bool g_bFailed = false;
constexpr int STILL_WIDTH = WIDTH / 2, STILL_HEIGHT = HEIGHT / 2;
GLuint g_StillBuffer = 0, g_Still = 0;

// A picture over all that is drawn into now. Left off: the depth test, culling, the alpha test, blending, both kinds of texture; the matrices are none.
void Cover(GLuint picture, float flWidth, float flHeight)
{
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glActiveTexture(GL_TEXTURE0);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_TEXTURE_RECTANGLE_ARB);
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, picture);
    glBegin(GL_QUADS);
    glTexCoord2f(0, 0);
    glVertex2f(-1, -1);
    glTexCoord2f(flWidth, 0);
    glVertex2f(1, -1);
    glTexCoord2f(flWidth, flHeight);
    glVertex2f(1, 1);
    glTexCoord2f(0, flHeight);
    glVertex2f(-1, 1);
    glEnd();
    glDisable(GL_TEXTURE_RECTANGLE_ARB);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
}

void Filter(GLuint picture, GLint filter)
{
    glBindTexture(GL_TEXTURE_RECTANGLE_ARB, picture);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_MAG_FILTER, filter);
}

void Clear()
{
    glViewport(0, 0, WIDTH, HEIGHT);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
}
} // namespace

bool Make(Target &target)
{
    glGenTextures(1, &target.m_Colour);
    Filter(target.m_Colour, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // (BGRA is the GPU's own order: given as RGBA it is converted when first drawn into, about a tenth of a second on the console.)
    glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_RGBA8, WIDTH, HEIGHT, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
    glGenRenderbuffersEXT(1, &target.m_Depth);
    glBindRenderbufferEXT(GL_RENDERBUFFER_EXT, target.m_Depth);
    glRenderbufferStorageEXT(GL_RENDERBUFFER_EXT, GL_DEPTH24_STENCIL8_EXT, WIDTH, HEIGHT);
    glGenFramebuffersEXT(1, &target.m_Framebuffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, target.m_Framebuffer);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_RECTANGLE_ARB, target.m_Colour, 0);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_DEPTH_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, target.m_Depth);
    glFramebufferRenderbufferEXT(GL_FRAMEBUFFER_EXT, GL_STENCIL_ATTACHMENT_EXT, GL_RENDERBUFFER_EXT, target.m_Depth);
    GLenum status = glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT);
    if (status == GL_FRAMEBUFFER_COMPLETE_EXT) {
        Clear();
        return true;
    }
    std::printf("post: a framebuffer is not complete (0x%x)\n", status);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    Free(target);
    return false;
}

void Free(Target &target)
{
    if (target.m_Framebuffer != 0)
        glDeleteFramebuffersEXT(1, &target.m_Framebuffer);
    if (target.m_Depth != 0)
        glDeleteRenderbuffersEXT(1, &target.m_Depth);
    if (target.m_Colour != 0)
        glDeleteTextures(1, &target.m_Colour);
    target = Target{};
}

void Cover(GLuint picture) { Cover(picture, WIDTH, HEIGHT); }

bool Begin()
{
    if (g_bFailed)
        return false;
    if (g_Scene.m_Framebuffer == 0) {
        g_bFailed = !Make(g_Scene);  // (then the scene goes to the screen)
        return !g_bFailed;
    }
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, g_Scene.m_Framebuffer);
    Clear();
    return true;
}

void End() { glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0); }

void Free()
{
    Free(g_Scene);
    FreeStill();
}

bool Held() { return g_Scene.m_Framebuffer != 0; }
int Bytes() { return Held() ? WIDTH * HEIGHT * 8 : 0; }
GLuint Colour() { return g_Scene.m_Colour; }
void Show() { Cover(g_Scene.m_Colour); }

bool BeginStill(GLuint picture)
{
    FreeStill();
    if (picture == 0)
        return false;
    glGenTextures(1, &g_Still);
    Filter(g_Still, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_RECTANGLE_ARB, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_RECTANGLE_ARB, 0, GL_RGBA8, STILL_WIDTH, STILL_HEIGHT, 0, GL_BGRA, GL_UNSIGNED_BYTE, nullptr);
    glGenFramebuffersEXT(1, &g_StillBuffer);
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, g_StillBuffer);
    glFramebufferTexture2DEXT(GL_FRAMEBUFFER_EXT, GL_COLOR_ATTACHMENT0_EXT, GL_TEXTURE_RECTANGLE_ARB, g_Still, 0);
    if (glCheckFramebufferStatusEXT(GL_FRAMEBUFFER_EXT) != GL_FRAMEBUFFER_COMPLETE_EXT) {
        glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
        FreeStill();
        return false;
    }
    glViewport(0, 0, STILL_WIDTH, STILL_HEIGHT);
    Filter(picture, GL_LINEAR);  // (each of its pixels is the mean of four)
    Cover(picture, WIDTH, HEIGHT);
    Filter(picture, GL_NEAREST);
    return true;
}

void EndStill()
{
    glBindFramebufferEXT(GL_FRAMEBUFFER_EXT, 0);
    glViewport(0, 0, WIDTH, HEIGHT);
}

bool StillHeld() { return g_StillBuffer != 0; }
void DrawStill() { Cover(g_Still, STILL_WIDTH, STILL_HEIGHT); }

void FreeStill()
{
    if (g_StillBuffer != 0)
        glDeleteFramebuffersEXT(1, &g_StillBuffer);
    if (g_Still != 0)
        glDeleteTextures(1, &g_Still);
    g_StillBuffer = g_Still = 0;
}

} // namespace post
