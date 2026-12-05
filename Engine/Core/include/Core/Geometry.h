#pragma once

#include "Core/Math.h"

#include <cstdint>
#include <vector>

namespace le::core
{
    // 정점 하나. 단색 + 방향광만 쓰기 때문에 위치와 법선만 있다.
    // [주의] 이 구조체의 메모리 배치는 셰이더 입력 레이아웃(POSITION, NORMAL)과 같아야 한다
    struct Vertex
    {
        Vec3 position;
        Vec3 normal;
    };

    // CPU 쪽 메시 데이터. GPU 버퍼는 Renderer가 이걸 보고 만든다.
    // 삼각형은 시계 방향(CW)이 앞면이다.
    struct MeshData
    {
        std::vector<Vertex> vertices;
        std::vector<uint32_t> indices;
    };

    // 반직선(레이): origin + direction * t (t >= 0)
    // [주의] direction은 정규화하지 않아도 된다. 대신 t는 "direction 길이 몇 배만큼 갔나"라는 뜻이 된다
    struct Ray
    {
        Vec3 origin;
        Vec3 direction;
    };

    // 축 정렬 경계 상자 (Axis-Aligned Bounding Box)
    struct AABB
    {
        Vec3 min;
        Vec3 max;

        Vec3 GetCenter() const;
        Vec3 GetSize() const;
    };

    // 정점 위치를 모두 감싸는 상자. 정점이 없으면 원점 크기 0 상자
    AABB ComputeBounds(const MeshData& mesh);
    // 상자를 행렬로 변환한 뒤 다시 축 정렬 상자로 감싼다 (모서리 8개를 변환해서 감싼다)
    AABB TransformBounds(const AABB& box, const Mat4& matrix);
}
