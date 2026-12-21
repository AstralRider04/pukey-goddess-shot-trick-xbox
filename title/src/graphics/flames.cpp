// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "graphics/flames.hpp"
#include "maths.hpp"

#include <algorithm>
#include <cmath>
#include <span>

namespace {

// Where the drawn part of each sprite is (metres: the middle of its foot), its size, the way its plane runs (the UE yaw,
// degrees: the level's sprites stand still, they do not turn to the camera) and the time its loop was saved at.
struct Flame {
    float m_flX, m_flY, m_flZ, m_flWidth, m_flHeight, m_flYaw, m_flStart;
};
constexpr Flame BAR_FLAMES[] = {
    {0.673f, 1.274f, -1.299f, 0.0260f, 0.1208f, -150.0f, 0.434f},  {0.705f, 1.243f, -1.271f, 0.0166f, 0.0773f, -156.6f, 0.434f},
    {-1.002f, 1.244f, -1.501f, 0.0166f, 0.0773f, -222.1f, 0.704f}, {-1.041f, 1.276f, -1.484f, 0.0260f, 0.1208f, -215.5f, 0.704f},
    {3.057f, 2.048f, -1.262f, 0.0391f, 0.1040f, -158.2f, 0.601f},  {3.609f, 2.361f, -1.512f, 0.0710f, 0.1889f, -124.6f, 0.601f},
    {5.368f, 2.361f, -3.719f, 0.0710f, 0.1889f, -124.6f, 0.248f},  {-7.283f, 2.046f, -3.661f, 0.0351f, 0.1633f, -151.6f, 0.945f},
};
// The two candles in the back room, which is a map of its own here. The bar has the far one too: it shows through the doorway, the near one does not.
constexpr Flame ROOM_FLAMES[] = {
    {-4.405f, 2.040f, -2.001f, 0.0351f, 0.1633f, -151.6f, 0.945f},
    {-7.283f, 2.046f, -3.661f, 0.0351f, 0.1633f, -151.6f, 0.945f},
};
constexpr int DRAWINGS = 12;
constexpr float DRAWINGS_PER_SECOND = 12;  // 24 frames a second, each drawing held two

}  // namespace

namespace {

// The 2D and texture state the sprites are drawn in; the flames' drawings alpha-tested (BeginFlames), then EndFlames.
void BeginFlames(const EventPicture &flames, const float *pflViewProjection)
{
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(pflViewProjection);
    glActiveTexture(GL_TEXTURE1);
    glDisable(GL_TEXTURE_2D);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glActiveTexture(GL_TEXTURE0);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    glEnable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, 0.5f);
    glBindTexture(GL_TEXTURE_2D, flames.m_Texture);
    glColor4f(1, 1, 1, 1);
    glBegin(GL_QUADS);
}

void EndFlames()
{
    glEnd();
    glDisable(GL_ALPHA_TEST);
}

// One flame: its drawing (from the looping strip) on a quad across (dx, dz) about its foot.
void FlameQuad(const EventPicture &flames, const Flame &flame, float flDx, float flDz, double dblSeconds)
{
    int iDrawing = static_cast<int>(std::fmod(dblSeconds + flame.m_flStart, 1.0) * DRAWINGS_PER_SECOND) % DRAWINGS;
    float flU0 = static_cast<float>(iDrawing) / static_cast<float>(flames.m_iColumns), flU1 = flU0 + 1.0f / static_cast<float>(flames.m_iColumns);
    // The cell keeps an empty edge round the drawing (make_event.py: 28 x 124 of 32 x 128).
    float flEdge = flame.m_flHeight * 2.0f / 124.0f;
    float flTop = flame.m_flY + flame.m_flHeight + flEdge, flFoot = flame.m_flY - flEdge;
    glTexCoord2f(flU0, 0);
    glVertex3f(flame.m_flX - flDx, flTop, flame.m_flZ - flDz);
    glTexCoord2f(flU1, 0);
    glVertex3f(flame.m_flX + flDx, flTop, flame.m_flZ + flDz);
    glTexCoord2f(flU1, 1);
    glVertex3f(flame.m_flX + flDx, flFoot, flame.m_flZ + flDz);
    glTexCoord2f(flU0, 1);
    glVertex3f(flame.m_flX - flDx, flFoot, flame.m_flZ - flDz);
}

// LV_Sandbox_SearchMode_Toilet's three candles (BP_LPCandle in LV_Sandbox_MainGame_GamePlay: L, C, R are LPLine 1, 2, 3), the foot of the
// flame at the candle's top (SM_Candle01 is 5.6 cm tall at scale 0.986). The flame is the size of the bar's first two
// sprites; the flipbook is PF_FIRE_A_TYPEB_LOOP1 (blue), at 0.02 x 0.966 scale.
constexpr Flame CANDLES[LIFE_CANDLES] = {
    {-13.082f, -4.2355f + 0.055f, -7.0715f, 0.0260f, 0.1208f, 0, 0.0f},
    {-13.005f, -4.2022f + 0.055f, -6.9480f, 0.0260f, 0.1208f, 0, 0.3f},
    {-12.927f, -4.2450f + 0.055f, -6.8270f, 0.0260f, 0.1208f, 0, 0.6f},
};

} // namespace

void DrawFlames(const EventPicture &flames, const float *pflViewProjection, double dblSeconds, bool bFemmesRoom)
{
    if (flames.m_Texture == 0)
        return;
    BeginFlames(flames, pflViewProjection);
    for (const Flame &flame : bFemmesRoom ? std::span<const Flame>(ROOM_FLAMES) : std::span<const Flame>(BAR_FLAMES)) {
        // (The sprites of the level stand still: their planes are fixed.)
        float flAcross = flame.m_flWidth / 2 * 32.0f / 28.0f;
        FlameQuad(flames, flame, std::cos(flame.m_flYaw * static_cast<float>(M_PI) / 180) * flAcross, std::sin(flame.m_flYaw * static_cast<float>(M_PI) / 180) * flAcross, dblSeconds);
    }
    EndFlames();
}

void DrawCandleFlames(const EventPicture &flames, const EventPicture &dying, const float *pflViewProjection, double dblSeconds, const float flEye[3], int iLit,
                      float flOutSeconds)
{
    auto turned = [flEye](const Flame &candle, float &flAx, float &flAz) {  // BP_LPCandle's Tick: the sprite turns about the vertical to face the camera
        flAx = flEye[0] - candle.m_flX, flAz = flEye[2] - candle.m_flZ;
        float flLength = std::sqrt(flAx * flAx + flAz * flAz);
        flAx /= std::max(flLength, 1e-4f), flAz /= std::max(flLength, 1e-4f);
        return flLength >= 1e-4f;
    };
    float flAx, flAz;
    if (flames.m_Texture != 0 && iLit > 0) {
        BeginFlames(flames, pflViewProjection);
        for (int i = 0; i < LIFE_CANDLES && i < iLit; i++) {
            if (!turned(CANDLES[i], flAx, flAz))
                continue;
            float flAcross = CANDLES[i].m_flWidth / 2 * 32.0f / 28.0f;
            FlameQuad(flames, CANDLES[i], flAz * flAcross, -flAx * flAcross, dblSeconds);
        }
        EndFlames();
    }
    // The life just lost: PF_FIRE_A_TYPEB_OUT once, 27 frames at 24 a second, its twelve drawings held two or three each.
    static const int8_t OUT[27] = {0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5, 6, 6, 7, 7, 8, 9, 10, 10, 11, 11};
    int iFrame = static_cast<int>(flOutSeconds * 24);
    if (dying.m_Texture == 0 || flOutSeconds < 0 || iFrame >= 27 || iLit < 0 || iLit >= LIFE_CANDLES || !turned(CANDLES[iLit], flAx, flAz))
        return;
    // The drawings' 655 x 348 pixels from (12, 330) of the 700 square, at the flame's scale (302 pixels are its height, its foot at 675,
    // its middle at 350.5), in cells of 128 x 84 (make_event.py).
    const Flame &candle = CANDLES[iLit];
    float flMetre = candle.m_flHeight / 302, flLeft = (12 - 350.5f) * flMetre, flRight = (667 - 350.5f) * flMetre;
    float flTop = candle.m_flY + (675 - 330) * flMetre, flFoot = candle.m_flY + (675 - 678) * flMetre;
    float flU0 = static_cast<float>(OUT[iFrame] % 4) / 4, flV0 = static_cast<float>(OUT[iFrame] / 4) * 84 / 256, flU1 = flU0 + 0.25f, flV1 = flV0 + 84.0f / 256;
    BeginFlames(dying, pflViewProjection);
    glEnd();
    glAlphaFunc(GL_GREATER, 0.25f);  // (the thin wisps)
    glBegin(GL_QUADS);
    glTexCoord2f(flU0, flV0);
    glVertex3f(candle.m_flX + flAz * flLeft, flTop, candle.m_flZ - flAx * flLeft);
    glTexCoord2f(flU1, flV0);
    glVertex3f(candle.m_flX + flAz * flRight, flTop, candle.m_flZ - flAx * flRight);
    glTexCoord2f(flU1, flV1);
    glVertex3f(candle.m_flX + flAz * flRight, flFoot, candle.m_flZ - flAx * flRight);
    glTexCoord2f(flU0, flV1);
    glVertex3f(candle.m_flX + flAz * flLeft, flFoot, candle.m_flZ - flAx * flLeft);
    EndFlames();
}
