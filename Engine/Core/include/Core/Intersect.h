#pragma once

#include "Core/Geometry.h"

namespace le::core
{
    // 레이와 상자가 만나면 true. outT는 처음 만나는 t (레이 시작점이 상자 안이면 0)
    // 방식: slab (축마다 들어가는 t, 나오는 t를 구해서 겹치는 구간이 있는지 본다)
    bool IntersectRayAABB(const Ray& ray, const AABB& box, float& outT);

    // 레이와 삼각형이 만나면 true. outT는 만나는 t
    // 방식: Möller–Trumbore.
    // frontFaceOnly: true면 앞면(a → b → c가 시계 방향으로 보이는 쪽, 렌더링과 같은 기준)으로 들어올 때만 맞은 것으로 친다.
    //                렌더링은 뒷면을 그리지 않아서, 안 보이는 면을 클릭해도 선택되는 일을 막는다
    // 레이와 구가 만나면 true. outT는 처음 만나는 t (레이 시작점이 구 안이면 0). 빛 아이콘 픽킹에 쓴다 (M17)
    // 방식: |origin + t * direction - center|² = radius² 를 t에 대한 2차 방정식으로 푼다
    bool IntersectRaySphere(const Ray& ray, const Vec3& center, float radius, float& outT);

    bool IntersectRayTriangle(const Ray& ray, const Vec3& a, const Vec3& b, const Vec3& c, bool frontFaceOnly,
                              float& outT);
}
