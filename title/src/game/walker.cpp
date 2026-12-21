// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

#include "game/walker.hpp"

#include <algorithm>
#include <cmath>

namespace {

constexpr float CELL = 0.5f;
constexpr float GRAVITY = 9.8f;
constexpr float BODY[3] = {0.55f, 1.1f, 1.65f};  // the spheres' centres above the feet

struct Vector {
    float m_flX, m_flY, m_flZ;
};
Vector operator-(Vector a, Vector b) { return {a.m_flX - b.m_flX, a.m_flY - b.m_flY, a.m_flZ - b.m_flZ}; }
Vector operator+(Vector a, Vector b) { return {a.m_flX + b.m_flX, a.m_flY + b.m_flY, a.m_flZ + b.m_flZ}; }
Vector operator*(Vector a, float s) { return {a.m_flX * s, a.m_flY * s, a.m_flZ * s}; }
float Dot(Vector a, Vector b) { return a.m_flX * b.m_flX + a.m_flY * b.m_flY + a.m_flZ * b.m_flZ; }
Vector Cross(Vector a, Vector b) { return {a.m_flY * b.m_flZ - a.m_flZ * b.m_flY, a.m_flZ * b.m_flX - a.m_flX * b.m_flZ, a.m_flX * b.m_flY - a.m_flY * b.m_flX}; }

// The point of the triangle closest to p (Ericson, Real-Time Collision Detection, 5.1.5).
Vector Closest(Vector p, const float *t)
{
    Vector a{t[0], t[1], t[2]}, b{t[3], t[4], t[5]}, c{t[6], t[7], t[8]};
    Vector ab = b - a, ac = c - a, ap = p - a;
    float flD1 = Dot(ab, ap), flD2 = Dot(ac, ap);
    if (flD1 <= 0 && flD2 <= 0)
        return a;
    Vector bp = p - b;
    float flD3 = Dot(ab, bp), flD4 = Dot(ac, bp);
    if (flD3 >= 0 && flD4 <= flD3)
        return b;
    float flVc = flD1 * flD4 - flD3 * flD2;
    if (flVc <= 0 && flD1 >= 0 && flD3 <= 0)
        return a + ab * (flD1 / (flD1 - flD3));
    Vector cp = p - c;
    float flD5 = Dot(ab, cp), flD6 = Dot(ac, cp);
    if (flD6 >= 0 && flD5 <= flD6)
        return c;
    float flVb = flD5 * flD2 - flD1 * flD6;
    if (flVb <= 0 && flD2 >= 0 && flD6 <= 0)
        return a + ac * (flD2 / (flD2 - flD6));
    float flVa = flD3 * flD6 - flD5 * flD4;
    if (flVa <= 0 && flD4 - flD3 >= 0 && flD5 - flD6 >= 0)
        return b + (c - b) * ((flD4 - flD3) / ((flD4 - flD3) + (flD5 - flD6)));
    float flDenominator = 1.0f / (flVa + flVb + flVc);
    return a + ab * (flVb * flDenominator) + ac * (flVc * flDenominator);
}

// Whether the line from a point along the whole of r meets the triangle (Moeller and Trumbore's test); a triangle at the line's very end does not count.
bool Meets(Vector from, Vector r, const float *t)
{
    Vector a{t[0], t[1], t[2]}, ab = Vector{t[3], t[4], t[5]} - a, ac = Vector{t[6], t[7], t[8]} - a, p = Cross(r, ac);
    float flDeterminant = Dot(ab, p);
    if (std::fabs(flDeterminant) < 1e-12f)
        return false;
    Vector s = from - a, q = Cross(s, ab);
    float u = Dot(s, p) / flDeterminant, v = Dot(r, q) / flDeterminant, flAlong = Dot(ac, q) / flDeterminant;
    return u >= 0 && v >= 0 && u + v <= 1 && flAlong > 0 && flAlong < 0.999f;
}

} // namespace

Walker::Walker(const std::vector<float> &triangles) : m_Triangles(triangles)
{
    size_t nCount = triangles.size() / 9;
    float aLow[2] = {1e30f, 1e30f}, aHigh[2] = {-1e30f, -1e30f};
    for (size_t i = 0; i < nCount * 3; i++) {
        aLow[0] = std::min(aLow[0], triangles[i * 3]);
        aHigh[0] = std::max(aHigh[0], triangles[i * 3]);
        aLow[1] = std::min(aLow[1], triangles[i * 3 + 2]);
        aHigh[1] = std::max(aHigh[1], triangles[i * 3 + 2]);
    }
    if (nCount == 0)
        aLow[0] = aLow[1] = aHigh[0] = aHigh[1] = 0;
    m_aOrigin[0] = aLow[0];
    m_aOrigin[1] = aLow[1];
    m_iColumns = static_cast<int>(std::ceil((aHigh[0] - aLow[0]) / CELL)) + 1;
    m_iRows = static_cast<int>(std::ceil((aHigh[1] - aLow[1]) / CELL)) + 1;
    // Two passes: count each cell's triangles, then fill them in.
    std::vector<uint32_t> counts(static_cast<size_t>(m_iColumns * m_iRows) + 1, 0);
    auto each = [&](auto visit) {
        for (size_t i = 0; i < nCount; i++) {
            const float *t = &triangles[i * 9];
            int iX0 = CellX(std::min({t[0], t[3], t[6]})), iX1 = CellX(std::max({t[0], t[3], t[6]}));
            int iZ0 = CellZ(std::min({t[2], t[5], t[8]})), iZ1 = CellZ(std::max({t[2], t[5], t[8]}));
            for (int iCx = iX0; iCx <= iX1; iCx++)
                for (int iCz = iZ0; iCz <= iZ1; iCz++)
                    visit(static_cast<size_t>(iCz * m_iColumns + iCx), static_cast<uint32_t>(i));
        }
    };
    each([&](size_t nCell, uint32_t) { counts[nCell + 1]++; });
    for (size_t i = 1; i < counts.size(); i++)
        counts[i] += counts[i - 1];
    m_CellStart = counts;
    m_CellTriangles.resize(counts.back());
    each([&](size_t nCell, uint32_t u32Triangle) { m_CellTriangles[counts[nCell]++] = u32Triangle; });
    m_Mark.assign(nCount, 0);
}

int Walker::CellX(float x) const
{
    return std::clamp(static_cast<int>(std::floor((x - m_aOrigin[0]) / CELL)), 0, m_iColumns - 1);
}

int Walker::CellZ(float z) const
{
    return std::clamp(static_cast<int>(std::floor((z - m_aOrigin[1]) / CELL)), 0, m_iRows - 1);
}

template <typename Visit> void Walker::Near(float x, float z, float flReach, Visit visit)
{
    m_u32Stamp++;
    for (int iCx = CellX(x - flReach); iCx <= CellX(x + flReach); iCx++)
        for (int iCz = CellZ(z - flReach); iCz <= CellZ(z + flReach); iCz++) {
            size_t nCell = static_cast<size_t>(iCz * m_iColumns + iCx);
            for (uint32_t k = m_CellStart[nCell]; k < m_CellStart[nCell + 1]; k++) {
                uint32_t i = m_CellTriangles[k];
                if (m_Mark[i] != m_u32Stamp) {
                    m_Mark[i] = m_u32Stamp;
                    visit(&m_Triangles[static_cast<size_t>(i) * 9]);
                }
            }
        }
}

bool Walker::Clear(const float flFrom[3], const float flTo[3])
{
    const Vector start{flFrom[0], flFrom[1], flFrom[2]}, line = Vector{flTo[0], flTo[1], flTo[2]} - start;
    const float flReach = std::max(std::fabs(line.m_flX), std::fabs(line.m_flZ)) / 2;
    bool bClear = true;
    Near(start.m_flX + line.m_flX / 2, start.m_flZ + line.m_flZ / 2, flReach, [&](const float *t) { bClear = bClear && !Meets(start, line, t); });
    return bClear;
}

float Walker::Ground(float x, float z, float flTop)
{
    float flBest = -1e30f;
    Near(x, z, 0, [&](const float *t) {
        float d = (t[5] - t[8]) * (t[0] - t[6]) + (t[6] - t[3]) * (t[2] - t[8]);
        if (std::fabs(d) < 1e-9f)
            return;
        float u = ((t[5] - t[8]) * (x - t[6]) + (t[6] - t[3]) * (z - t[8])) / d;
        float v = ((t[8] - t[2]) * (x - t[6]) + (t[0] - t[6]) * (z - t[8])) / d;
        float w = 1 - u - v;
        if (u < -1e-4f || v < -1e-4f || w < -1e-4f)
            return;
        float y = u * t[1] + v * t[4] + w * t[7];
        if (y <= flTop && y > flBest)
            flBest = y;
    });
    return flBest;
}

void Walker::Place(const float flEye[3])
{
    m_aFeet[0] = flEye[0];
    m_aFeet[1] = flEye[1] - EYE_HEIGHT;
    m_aFeet[2] = flEye[2];
    m_flFall = 0;
    Settle(1.0f);
}

void Walker::Eye(float flEye[3]) const
{
    flEye[0] = m_aFeet[0];
    flEye[1] = m_aFeet[1] + EYE_HEIGHT;
    flEye[2] = m_aFeet[2];
}

void Walker::Settle(float flSeconds)
{
    // The ground under the feet's centre and around them (a column, not a point: the edge of a step holds you).
    const float aOffsets[5][2] = {{0, 0}, {RADIUS * 0.6f, 0}, {-RADIUS * 0.6f, 0}, {0, RADIUS * 0.6f}, {0, -RADIUS * 0.6f}};
    float flGround = -1e30f;
    for (const auto &offset : aOffsets)
        flGround = std::max(flGround, Ground(m_aFeet[0] + offset[0], m_aFeet[2] + offset[1], m_aFeet[1] + STEP));
    if (flGround >= m_aFeet[1] - 0.05f) {  // on the ground, or stepped up onto it
        m_aFeet[1] = flGround;
        m_flFall = 0;
    } else if (flGround > m_aFeet[1] - STEP && m_flFall == 0) {  // walking down a step
        m_aFeet[1] = flGround;
    } else {
        m_flFall += GRAVITY * flSeconds;
        m_aFeet[1] = std::max(m_aFeet[1] - m_flFall * flSeconds, flGround);
        if (m_aFeet[1] == flGround)
            m_flFall = 0;
    }
}

void Walker::Push()
{
    for (int iRound = 0; iRound < 3; iRound++)
        for (float flHeight : BODY) {
            Vector centre{m_aFeet[0], m_aFeet[1] + flHeight, m_aFeet[2]};
            Near(centre.m_flX, centre.m_flZ, RADIUS, [&](const float *t) {
                Vector q = Closest(centre, t);
                Vector d = centre - q;
                float flD2 = Dot(d, d);
                if (flD2 >= RADIUS * RADIUS || flD2 < 1e-12f)
                    return;
                float flDistance = std::sqrt(flD2), flSide = std::sqrt(d.m_flX * d.m_flX + d.m_flZ * d.m_flZ);
                if (flSide / flDistance < 0.3f)  // a floor or ceiling, not a wall
                    return;
                float flDepth = RADIUS - flDistance;
                m_aFeet[0] += d.m_flX / flSide * flDepth;
                m_aFeet[2] += d.m_flZ / flSide * flDepth;
                centre.m_flX = m_aFeet[0];
                centre.m_flZ = m_aFeet[2];
            });
        }
    if (m_aPost[2] > 0) {  // the post: out along the line from its centre
        float flDx = m_aFeet[0] - m_aPost[0], flDz = m_aFeet[2] - m_aPost[1], flReach = m_aPost[2] + RADIUS;
        float flD2 = flDx * flDx + flDz * flDz;
        if (flD2 < flReach * flReach) {
            float flDistance = std::sqrt(flD2);
            if (flDistance < 1e-6f) {
                flDx = 0;
                flDz = 1;
                flDistance = 1;
            }
            m_aFeet[0] = m_aPost[0] + flDx / flDistance * flReach;
            m_aFeet[2] = m_aPost[1] + flDz / flDistance * flReach;
        }
    }
    if (m_aBlock[2] > m_aBlock[0]) {  // the box: out by the nearest point of its rectangle
        float flQx = std::clamp(m_aFeet[0], m_aBlock[0], m_aBlock[2]), flQz = std::clamp(m_aFeet[2], m_aBlock[1], m_aBlock[3]);
        float flDx = m_aFeet[0] - flQx, flDz = m_aFeet[2] - flQz, flD2 = flDx * flDx + flDz * flDz;
        if (flD2 < RADIUS * RADIUS) {
            if (flD2 < 1e-12f) {  // inside: out the nearest side
                float aOut[4] = {m_aFeet[0] - m_aBlock[0], m_aBlock[2] - m_aFeet[0], m_aFeet[2] - m_aBlock[1], m_aBlock[3] - m_aFeet[2]};
                int iSide = static_cast<int>(std::min_element(aOut, aOut + 4) - aOut);
                if (iSide == 0) m_aFeet[0] = m_aBlock[0] - RADIUS;
                if (iSide == 1) m_aFeet[0] = m_aBlock[2] + RADIUS;
                if (iSide == 2) m_aFeet[2] = m_aBlock[1] - RADIUS;
                if (iSide == 3) m_aFeet[2] = m_aBlock[3] + RADIUS;
            } else {
                float flDistance = std::sqrt(flD2);
                m_aFeet[0] = flQx + flDx / flDistance * RADIUS;
                m_aFeet[2] = flQz + flDz / flDistance * RADIUS;
            }
        }
    }
}

void Walker::Move(float flDx, float flDz, float flSeconds)
{
    // Split so a fast step cannot pass through a thin wall.
    int iSteps = std::max(1, static_cast<int>(std::ceil(std::sqrt(flDx * flDx + flDz * flDz) / (RADIUS * 0.5f))));
    for (int s = 0; s < iSteps; s++) {
        m_aFeet[0] += flDx / static_cast<float>(iSteps);
        m_aFeet[2] += flDz / static_cast<float>(iSteps);
        Push();
        Settle(flSeconds / static_cast<float>(iSteps));
    }
}
