#pragma once

#include "Core/Geometry.h"

namespace le::core
{
    // 레이와 상자가 만나면 true. outT는 처음 만나는 t (레이 시작점이 상자 안이면 0)
    // 방식: slab (축마다 들어가는 t, 나오는 t를 구해서 겹치는 구간이 있는지 본다)
    bool IntersectRayAABB(const Ray& ray, const AABB& box, float& outT);

    // 레이와 삼각형이 만나면 true. outT는 만나는 t
    // 방식: Möller–Trumbore. 앞면 / 뒷면을 구분하지 않는다
    bool IntersectRayTriangle(const Ray& ray, const Vec3& a, const Vec3& b, const Vec3& c, float& outT);
}
