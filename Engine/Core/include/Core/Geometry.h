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
}
