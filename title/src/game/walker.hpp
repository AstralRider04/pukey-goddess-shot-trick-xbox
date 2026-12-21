// SPDX-License-Identifier: MIT
// SPDX-FileCopyrightText: 2026 PUKEY GODDESS SHOT TRICK XBOX contributors

// Walking with collision against the scene's triangles, as the browser preview does it (keep the two alike:
// tools/viewer/collision.js). The player is a column: feet on the ground, eyes EYE_HEIGHT above them. The ground is the
// highest triangle under the feet within a step up (or the fall); walls push the body out sideways, tested as three
// spheres from above a step to the head, so steps and stairs do not block.
#pragma once

#include <cstdint>
#include <vector>

class Walker {
public:
    static constexpr float EYE_HEIGHT = 1.86f;
    static constexpr float RADIUS = 0.3f;
    static constexpr float STEP = 0.4f;

    explicit Walker(const std::vector<float> &triangles);
    void Place(const float flEye[3]);
    void Move(float flDx, float flDz, float flSeconds);
    void Eye(float flEye[3]) const;
    float FeetHeight() const { return m_aFeet[1]; }
    // Whether no triangle stands between the two points.
    bool Clear(const float flFrom[3], const float flTo[3]);
    // An invisible wall besides the triangles, a box from (flX0, flZ0) to (flX1, flZ1) on the floor, or none (all 0).
    void Block(float flX0, float flZ0, float flX1, float flZ1)
    {
        m_aBlock[0] = flX0;
        m_aBlock[1] = flZ0;
        m_aBlock[2] = flX1;
        m_aBlock[3] = flZ1;
    }
    // A round post besides the triangles, centred at (x, z) on the floor, or none (radius 0).
    void Post(float x, float z, float flRadius)
    {
        m_aPost[0] = x;
        m_aPost[1] = z;
        m_aPost[2] = flRadius;
    }

private:
    template <typename Visit> void Near(float x, float z, float flReach, Visit visit);
    float Ground(float x, float z, float flTop);
    void Settle(float flSeconds);
    void Push();
    int CellX(float x) const;
    int CellZ(float z) const;

    const std::vector<float> &m_Triangles;
    float m_aOrigin[2] = {0, 0};
    int m_iColumns = 1;
    int m_iRows = 1;
    std::vector<uint32_t> m_CellStart;  // each cell's first entry in m_CellTriangles, and one past the last cell
    std::vector<uint32_t> m_CellTriangles;
    std::vector<uint32_t> m_Mark;
    uint32_t m_u32Stamp = 0;
    float m_aFeet[3] = {0, 0, 0};
    float m_flFall = 0;
    float m_aBlock[4] = {0, 0, 0, 0};
    float m_aPost[3] = {0, 0, 0};
};
