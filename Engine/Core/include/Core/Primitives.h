#pragma once

#include "Core/Geometry.h"

#include <cstdint>
#include <vector>

namespace le::core
{
    enum class PrimitiveType
    {
        Cube,
        Sphere,
        Plane,
        Cylinder
    };

    // 기본 도형 생성 함수. 모두 원점이 중심이고, 왼손 좌표계 / CW 앞면 규칙을 따른다.
    MeshData CreateCube(float size);                                        // 정점 24개 (면마다 법선이 다르다)
    MeshData CreateSphere(float radius, uint32_t slices, uint32_t stacks);  // UV 구
    MeshData CreatePlane(float width, float depth);                         // XZ 평면, 위(+Y)를 본다
    MeshData CreateCylinder(float radius, float height, uint32_t slices);   // Y축 기둥, 위아래 뚜껑 있음

    // 기본 도형 표의 한 줄
    struct PrimitiveInfo
    {
        PrimitiveType type;
        const char* name;          // 메뉴와 오브젝트 이름에 쓴다
        MeshData (*create)();      // 기본 크기로 만드는 함수
    };

    // 기본 도형 표.
    // [설계] 도형을 추가할 때 이 표에 한 줄만 넣으면 MeshLibrary와 Create 메뉴(M3)가 자동으로 따라온다. (OCP)
    const std::vector<PrimitiveInfo>& GetPrimitiveTable();
}
