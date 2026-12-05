#pragma once

#include "Core/Geometry.h"
#include "Core/Math.h"

namespace le::core
{
    // 평면: dot(normal, p) + distance >= 0 이면 "안쪽"
    struct Plane
    {
        Vec3 normal;
        float distance;
    };

    // 카메라에 보이는 영역(절두체). 평면 6개가 모두 안쪽을 보고 있다.
    struct Frustum
    {
        // 순서: 0 왼쪽, 1 오른쪽, 2 아래, 3 위, 4 가까운 면(near), 5 먼 면(far)
        Plane planes[6];

        // view * projection 행렬에서 평면 6개를 뽑는다 (Gribb-Hartmann 방법)
        // [주의] 이 프로젝트는 행 벡터(clip = v * M)라서 행렬의 "열"을 쓴다.
        //        D3D는 clip 공간 z 범위가 0 ~ w라서 near 평면은 (3열 + 2열)이 아니라 2열 하나다.
        static Frustum FromViewProjection(const Mat4& viewProjection);
    };

    // 상자가 절두체 밖에 "확실히" 있으면 false.
    // 평면마다 상자에서 그 평면 안쪽으로 가장 멀리 나간 모서리 하나만 검사한다.
    // [주의] 모서리 근처에서는 실제로는 밖인데 true가 나올 수 있다 (덜 지우는 쪽으로 틀린다). 그려야 할 것을 빼먹지는 않는다
    bool IsAABBInFrustum(const Frustum& frustum, const AABB& box);
}
