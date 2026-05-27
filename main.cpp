// Code based on the SFML implementation by Lumos Lumaday: https://carbon.now.sh/swzDPWOcahdi3o86NIQn

#include <raylib.h>
#include <rlgl.h>
#include <vector>
#include <cmath>
#include <algorithm>
#include <cstdint>
#include <iostream>
#include <format>
#include <utility>
#include <ranges>

// Raylib's Vector3 has no operator overloads in C; provide what the cloth math needs.
inline Vector3 operator+(Vector3 a, Vector3 b) noexcept { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline Vector3 operator-(Vector3 a, Vector3 b) noexcept { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline Vector3 operator-(Vector3 v) noexcept { return {-v.x, -v.y, -v.z}; }
inline Vector3 operator*(Vector3 v, float s) noexcept { return {v.x * s, v.y * s, v.z * s}; }
inline Vector3 operator*(float s, Vector3 v) noexcept { return {v.x * s, v.y * s, v.z * s}; }
inline Vector3 &operator+=(Vector3 &a, Vector3 b) noexcept
{
    a.x += b.x;
    a.y += b.y;
    a.z += b.z;
    return a;
}

struct Point
{
    float x, y, z;
    float oldX, oldY, oldZ;
    bool isPinned;
    Vector3 normal;
};

struct ClothGrid
{
    std::vector<Point> &points;
    uint8_t width;

    constexpr Point &operator()(int x, int y) noexcept
    {
        return points[static_cast<size_t>(y) * width + x];
    }

    constexpr const Point &operator()(int x, int y) const noexcept
    {
        return points[static_cast<size_t>(y) * width + x];
    }
};

struct StructuralLink
{
    size_t p1_idx;
    size_t p2_idx;
    float targetLength;
};

struct MagneticLock
{
    size_t left_idx;
    size_t right_idx;
    bool isLocked;
};

// Calculate Catmull-Rom interpolation for t.
Vector3 evaluateCatmullRom(const Vector3 &p0,
                           const Vector3 &p1,
                           const Vector3 &p2,
                           const Vector3 &p3,
                           float t)
{
    return 0.5f * ((2.0f * p1) +
                   (-p0 + p2) * t +
                   (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t +
                   (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t * t * t);
}

int main()
{
    constexpr uint8_t WIDTH = 46;
    constexpr uint8_t HEIGHT = 30;

    static_assert(WIDTH > 10 && HEIGHT > 10);

    InitWindow(1200, 800, "Raylib Cloth Simulation");
    SetTargetFPS(60);

    const float SPACING = 16.0f;
    const float START_X = (1200.0f - (WIDTH * SPACING)) / 2.0f;
    const float START_Y = 40.0f;
    const float FOCUS = 700.0f;
    const float CX = 600.0f;
    const float CY = 400.0f;

    std::vector<Point> points;
    std::vector<StructuralLink> links;
    std::vector<MagneticLock> magnets;

    for (uint8_t y = 0; y < HEIGHT; ++y)
    {
        for (uint8_t x = 0; x < WIDTH; ++x)
        {
            float px = START_X + x * SPACING;
            if (x >= WIDTH / 2)
            {
                px += 4.0f;
            }

            float py = START_Y + y * SPACING;
            float pz = 500.0f;
            bool pinned = y == 0;
            points.emplace_back(Point{px, py, pz, px, py, pz, pinned, {0, 0, -1}});
        }
    }

    ClothGrid cloth{points, WIDTH};
    uint8_t midX = WIDTH / 2;
    uint8_t magnetStep = HEIGHT / 10;

    for (uint8_t y = 0; y < HEIGHT; ++y)
    {
        for (uint8_t x = 0; x < WIDTH; ++x)
        {
            size_t current = static_cast<size_t>(y) * WIDTH + x;
            if (x < WIDTH - 1)
            {
                if (x == midX - 1)
                {
                    if (y % magnetStep == 0 && magnets.size() < 10)
                    {
                        magnets.emplace_back(MagneticLock{current, current + 1, true});
                    }
                }
                else
                {
                    links.emplace_back(StructuralLink{current, current + 1, SPACING});
                }
            }
            if (y < HEIGHT - 1)
            {
                links.emplace_back(StructuralLink{current, current + WIDTH, SPACING});
            }
        }
    }

    int64_t draggedPointIdx = -1;
    bool isDragging = false;

    while (!WindowShouldClose())
    {
        Vector2 mousePos = GetMousePosition();
        float mouse3DX = (mousePos.x - CX) * (500.0f / FOCUS) + CX;
        float mouse3DY = (mousePos.y - CY) * (500.0f / FOCUS) + CY;

        if (IsMouseButtonDown(MOUSE_BUTTON_LEFT))
        {
            if (!isDragging)
            {
                float minDist = 40.0f;
                for (int64_t i = 0; i < static_cast<int64_t>(std::size(points)); ++i)
                {
                    float dx = points[i].x - mouse3DX;
                    float dy = points[i].y - mouse3DY;
                    float dist = std::sqrt(dx * dx + dy * dy);
                    if (dist < minDist)
                    {
                        minDist = dist;
                        draggedPointIdx = i;
                    }
                }
                if (draggedPointIdx != -1)
                    isDragging = true;
            }

            if (isDragging && draggedPointIdx != -1)
            {
                points[draggedPointIdx].x = mouse3DX;
                points[draggedPointIdx].y = mouse3DY;
                points[draggedPointIdx].z = 500.0f;
            }
        }
        else
        {
            isDragging = false;
            draggedPointIdx = -1;
        }

        const float gravityY = 0.35f;
        const float friction = 0.97f;

        for (int64_t i = 0; i < std::ssize(points); ++i)
        {
            Point &p = points[i];
            if (p.isPinned || i == draggedPointIdx)
                continue;

            float vx = (p.x - p.oldX) * friction;
            float vy = (p.y - p.oldY) * friction;
            float vz = (p.z - p.oldZ) * friction;

            p.oldX = p.x;
            p.oldY = p.y;
            p.oldZ = p.z;
            p.x += vx;
            p.y += vy + gravityY;
            p.z += vz;
        }

        const float BREAK_DISTANCE = 65.0f;
        const float SNAP_DISTANCE = 30.0f;
        const float MAGNET_PULL = 0.30f;

        for (auto &mag : magnets)
        {
            if (auto [l_idx, r_idx, locked] = mag; locked)
            {
                Point &pL = points[l_idx];
                Point &pR = points[r_idx];

                float dx = pR.x - pL.x;
                float dy = pR.y - pL.y;
                float dz = pR.z - pL.z;
                float dist = std::sqrt(dx * dx + dy * dy + dz * dz) + 0.001f;

                if (dist > BREAK_DISTANCE)
                {
                    mag.isLocked = false;
                    std::cout << std::format("Magnetic lock broken at distance: {:.2f}\n", dist);
                }
                else
                {
                    float diff = 4.0f - dist;
                    float percent = (diff / dist) * 0.5f;
                    if (!pL.isPinned && static_cast<int64_t>(l_idx) != draggedPointIdx)
                    {
                        pL.x -= dx * percent;
                        pL.y -= dy * percent;
                        pL.z -= dz * percent;
                    }
                    if (!pR.isPinned && static_cast<int64_t>(r_idx) != draggedPointIdx)
                    {
                        pR.x += dx * percent;
                        pR.y += dy * percent;
                        pR.z += dz * percent;
                    }
                }
            }
            else
            {
                Point &pL = points[mag.left_idx];
                Point &pR = points[mag.right_idx];

                float dx = pR.x - pL.x;
                float dy = pR.y - pL.y;
                float dz = pR.z - pL.z;
                float dist = std::sqrt(dx * dx + dy * dy + dz * dz) + 0.001f;

                if (dist < SNAP_DISTANCE)
                {
                    mag.isLocked = true;
                    std::cout << "Magnetic lock SNAPPED back!\n";
                }
                else if (dist < BREAK_DISTANCE)
                {
                    float force = (1.0f - (dist / BREAK_DISTANCE)) * MAGNET_PULL;
                    if (!pL.isPinned && static_cast<int64_t>(mag.left_idx) != draggedPointIdx)
                    {
                        pL.x += dx * force;
                        pL.y += dy * force;
                        pL.z += dz * force;
                    }
                    if (!pR.isPinned && static_cast<int64_t>(mag.right_idx) != draggedPointIdx)
                    {
                        pR.x -= dx * force;
                        pR.y -= dy * force;
                        pR.z -= dz * force;
                    }
                }
            }
        }

        for (int i = 0; i < 5; ++i)
        {
            for (const auto &link : links)
            {
                Point &p1 = points[link.p1_idx];
                Point &p2 = points[link.p2_idx];

                float dx = p2.x - p1.x;
                float dy = p2.y - p1.y;
                float dz = p2.z - p1.z;
                float dist = std::sqrt(dx * dx + dy * dy + dz * dz) + 0.001f;
                float diff = link.targetLength - dist;
                float percent = (diff / dist) * 0.5f;

                if (!p1.isPinned && static_cast<int64_t>(link.p1_idx) != draggedPointIdx)
                {
                    p1.x -= dx * percent;
                    p1.y -= dy * percent;
                    p1.z -= dz * percent;
                }
                if (!p2.isPinned && static_cast<int64_t>(link.p2_idx) != draggedPointIdx)
                {
                    p2.x += dx * percent;
                    p2.y += dy * percent;
                    p2.z += dz * percent;
                }
            }
        }

        for (auto &p : points)
            p.normal = {0.0f, 0.0f, 0.0f};
        for (int y = 0; y < HEIGHT - 1; ++y)
        {
            for (int x = 0; x < WIDTH - 1; ++x)
            {
                if (x == midX - 1)
                    continue;

                auto addNorm = [&](Point &pA, Point &pB, Point &pC)
                {
                    float v1x = pB.x - pA.x;
                    float v1y = pB.y - pA.y;
                    float v1z = pB.z - pA.z;
                    float v2x = pC.x - pA.x;
                    float v2y = pC.y - pA.y;
                    float v2z = pC.z - pA.z;
                    float nx = v1y * v2z - v1z * v2y;
                    float ny = v1z * v2x - v1x * v2z;
                    float nz = v1x * v2y - v1y * v2x;

                    pA.normal += Vector3{nx, ny, nz};
                    pB.normal += Vector3{nx, ny, nz};
                    pC.normal += Vector3{nx, ny, nz};
                };

                addNorm(cloth(x, y), cloth(x + 1, y), cloth(x, y + 1));
                addNorm(cloth(x + 1, y), cloth(x + 1, y + 1), cloth(x, y + 1));
            }
        }

        for (auto &p : points)
        {
            float len = std::sqrt(p.normal.x * p.normal.x + p.normal.y * p.normal.y + p.normal.z * p.normal.z) + 0.001f;
            p.normal.x /= len;
            p.normal.y /= len;
            p.normal.z /= len;
        }

        BeginDrawing();
        ClearBackground(Color{10, 12, 18, 255});

        const Vector3 lightDir = {0.0f, -0.4f, -0.9f};
        float lLen = std::sqrt(lightDir.x * lightDir.x + lightDir.y * lightDir.y + lightDir.z * lightDir.z);
        Vector3 lNorm = {lightDir.x / lLen, lightDir.y / lLen, lightDir.z / lLen};

        auto getSmoothColor = [&](const Point &p) -> Color
        {
            float dot = p.normal.x * lNorm.x + p.normal.y * lNorm.y + p.normal.z * lNorm.z;
            float factor = 0.35f + std::abs(dot) * 0.65f;
            float depthFactor = std::clamp((650.0f - p.z) * 1.5f + 100.0f, 40.0f, 255.0f) / 255.0f;

            uint8_t r = static_cast<uint8_t>(std::clamp(0.0f * factor * depthFactor * 255.0f, 0.0f, 255.0f));
            uint8_t g = static_cast<uint8_t>(std::clamp(0.55f * factor * depthFactor * 255.0f, 0.0f, 255.0f));
            uint8_t b = static_cast<uint8_t>(std::clamp(0.85f * factor * depthFactor * 255.0f, 0.0f, 255.0f));
            return Color{r, g, b, 120};
        };

        auto project3D = [&](const Vector3 &v) -> Vector2
        {
            return {(v.x - CX) * (FOCUS / v.z) + CX, (v.y - CY) * (FOCUS / v.z) + CY};
        };

        rlDisableBackfaceCulling();
        rlBegin(RL_TRIANGLES);
        for (int y = 0; y < HEIGHT - 1; ++y)
        {
            for (int x = 0; x < WIDTH - 1; ++x)
            {
                if (x == midX - 1)
                    continue;

                const auto &ptTL = cloth(x, y);
                const auto &ptTR = cloth(x + 1, y);
                const auto &ptBL = cloth(x, y + 1);
                const auto &ptBR = cloth(x + 1, y + 1);

                Vector2 pTL = project3D({ptTL.x, ptTL.y, ptTL.z});
                Vector2 pTR = project3D({ptTR.x, ptTR.y, ptTR.z});
                Vector2 pBL = project3D({ptBL.x, ptBL.y, ptBL.z});
                Vector2 pBR = project3D({ptBR.x, ptBR.y, ptBR.z});

                Color cTL = getSmoothColor(ptTL);
                Color cTR = getSmoothColor(ptTR);
                Color cBL = getSmoothColor(ptBL);
                Color cBR = getSmoothColor(ptBR);

                rlColor4ub(cTL.r, cTL.g, cTL.b, cTL.a);
                rlVertex2f(pTL.x, pTL.y);
                rlColor4ub(cTR.r, cTR.g, cTR.b, cTR.a);
                rlVertex2f(pTR.x, pTR.y);
                rlColor4ub(cBL.r, cBL.g, cBL.b, cBL.a);
                rlVertex2f(pBL.x, pBL.y);

                rlColor4ub(cTR.r, cTR.g, cTR.b, cTR.a);
                rlVertex2f(pTR.x, pTR.y);
                rlColor4ub(cBR.r, cBR.g, cBR.b, cBR.a);
                rlVertex2f(pBR.x, pBR.y);
                rlColor4ub(cBL.r, cBL.g, cBL.b, cBL.a);
                rlVertex2f(pBL.x, pBL.y);
            }
        }
        rlEnd();
        
        rlBegin(RL_LINES);
        const uint8_t SEGMENTS = 6;
        for (int x = 0; x < WIDTH; ++x)
        {
            for (int y = 0; y < HEIGHT - 1; ++y)
            {
                int y0 = (y == 0) ? y : y - 1;
                int y1 = y;
                int y2 = y + 1;
                int y3 = (y == HEIGHT - 2) ? y + 1 : y + 2;

                const auto &p0 = cloth(x, y0);
                const auto &p1 = cloth(x, y1);
                const auto &p2 = cloth(x, y2);
                const auto &p3 = cloth(x, y3);

                Vector3 v0{p0.x, p0.y, p0.z};
                Vector3 v1{p1.x, p1.y, p1.z};
                Vector3 v2{p2.x, p2.y, p2.z};
                Vector3 v3{p3.x, p3.y, p3.z};

                Vector2 lastProj = project3D(v1);

                for (uint8_t s = 1; s <= SEGMENTS; ++s)
                {
                    float t = static_cast<float>(s) / static_cast<float>(SEGMENTS);
                    Vector3 smoothPos = evaluateCatmullRom(v0, v1, v2, v3, t);
                    Vector2 currProj = project3D(smoothPos);
                    float depthFactor = std::clamp((650.0f - smoothPos.z) * 1.5f + 100.0f, 50.0f, 255.0f) / 255.0f;

                    Color redLineColor{
                        static_cast<uint8_t>(255 * depthFactor),
                        static_cast<uint8_t>(20 * depthFactor),
                        static_cast<uint8_t>(50 * depthFactor),
                        230};

                    rlColor4ub(redLineColor.r, redLineColor.g, redLineColor.b, redLineColor.a);
                    rlVertex2f(lastProj.x, lastProj.y);
                    rlColor4ub(redLineColor.r, redLineColor.g, redLineColor.b, redLineColor.a);
                    rlVertex2f(currProj.x, currProj.y);

                    lastProj = currProj;
                }
            }
        }
        rlEnd();

        // Magnet markers.
        for (const auto &mag : magnets)
        {
            const Point &pL = points[mag.left_idx];
            const Point &pR = points[mag.right_idx];

            float scrXL = (pL.x - CX) * (FOCUS / pL.z) + CX;
            float scrYL = (pL.y - CY) * (FOCUS / pL.z) + CY;
            float sizeL = 7.0f * (FOCUS / pL.z);
            float scrXR = (pR.x - CX) * (FOCUS / pR.z) + CX;
            float scrYR = (pR.y - CY) * (FOCUS / pR.z) + CY;
            float sizeR = 7.0f * (FOCUS / pR.z);

            Color outline = mag.isLocked ? Color{0, 255, 0, 255} : Color{255, 0, 0, 255};
            Color fill{10, 10, 10, 255};

            Rectangle rL{scrXL - sizeL * 0.5f, scrYL - sizeL * 0.5f, sizeL, sizeL};
            Rectangle rR{scrXR - sizeR * 0.5f, scrYR - sizeR * 0.5f, sizeR, sizeR};

            DrawRectangleRec(rL, fill);
            DrawRectangleLinesEx(rL, 1.5f, outline);
            DrawRectangleRec(rR, fill);
            DrawRectangleLinesEx(rR, 1.5f, outline);
        }

        EndDrawing();
    }

    CloseWindow();
}
