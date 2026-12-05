#include "Core/Frustum.h"

#include <cmath>

namespace le::core
{
    // (a, b, c, d) 네 값으로 평면을 만들고, 법선 길이가 1이 되게 나눈다
    static Plane MakePlane(float a, float b, float c, float d)
    {
        Plane plane;
        float length = std::sqrt(a * a + b * b + c * c);
        if (length < 0.000001f)
        {
            // 행렬이 잘못된 경우. 모든 점을 안쪽으로 보는 평면으로 둔다 (아무것도 지우지 않는다)
            plane.normal = Vec3(0.0f, 0.0f, 0.0f);
            plane.distance = 1.0f;
            return plane;
        }
        plane.normal = Vec3(a / length, b / length, c / length);
        plane.distance = d / length;
        return plane;
    }

    Frustum Frustum::FromViewProjection(const Mat4& viewProjection)
    {
        // clip = (x, y, z, 1) * M 이면 clip.x = dot(점, 0열), clip.w = dot(점, 3열)
        // 보이는 조건: -w <= x <= w, -w <= y <= w, 0 <= z <= w
        //   왼쪽  : w + x >= 0  →  3열 + 0열
        //   오른쪽: w - x >= 0  →  3열 - 0열
        //   아래  : w + y >= 0  →  3열 + 1열
        //   위    : w - y >= 0  →  3열 - 1열
        //   near  : z >= 0      →  2열
        //   far   : w - z >= 0  →  3열 - 2열
        const float (*m)[4] = viewProjection.m;
        Frustum frustum;

        frustum.planes[0] = MakePlane(m[0][3] + m[0][0], m[1][3] + m[1][0], m[2][3] + m[2][0], m[3][3] + m[3][0]);
        frustum.planes[1] = MakePlane(m[0][3] - m[0][0], m[1][3] - m[1][0], m[2][3] - m[2][0], m[3][3] - m[3][0]);
        frustum.planes[2] = MakePlane(m[0][3] + m[0][1], m[1][3] + m[1][1], m[2][3] + m[2][1], m[3][3] + m[3][1]);
        frustum.planes[3] = MakePlane(m[0][3] - m[0][1], m[1][3] - m[1][1], m[2][3] - m[2][1], m[3][3] - m[3][1]);
        frustum.planes[4] = MakePlane(m[0][2], m[1][2], m[2][2], m[3][2]);
        frustum.planes[5] = MakePlane(m[0][3] - m[0][2], m[1][3] - m[1][2], m[2][3] - m[2][2], m[3][3] - m[3][2]);

        return frustum;
    }

    bool IsAABBInFrustum(const Frustum& frustum, const AABB& box)
    {
        for (int i = 0; i < 6; ++i)
        {
            const Plane& plane = frustum.planes[i];

            // 1. 법선 방향으로 가장 멀리 나간 모서리 (법선 성분이 양수면 max, 음수면 min)
            Vec3 farthest;
            farthest.x = (plane.normal.x >= 0.0f) ? box.max.x : box.min.x;
            farthest.y = (plane.normal.y >= 0.0f) ? box.max.y : box.min.y;
            farthest.z = (plane.normal.z >= 0.0f) ? box.max.z : box.min.z;

            // 2. 그 모서리마저 평면 바깥이면 상자 전체가 바깥이다
            if (Dot(plane.normal, farthest) + plane.distance < 0.0f)
            {
                return false;
            }
        }
        return true;
    }
}
