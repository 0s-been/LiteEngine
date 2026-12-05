#pragma once

#include "Core/Math.h"

namespace le::renderer
{
    // 셰이더 상수 버퍼(assets/shaders/Mesh.hlsl)와 메모리 배치가 같아야 하는 구조체들.
    // [주의] HLSL cbuffer는 16바이트 단위로 묶인다. float3 다음에 float 하나를 붙여 16바이트를 맞췄다.
    //        행렬은 넘기기 전에 Transpose 한다.

    // b0: 프레임마다 한 번
    struct FrameConstantData
    {
        core::Mat4 viewProjection;
        core::Vec3 lightDirection;
        float ambient;
    };

    // b1: 오브젝트마다 한 번
    // GPU 인스턴싱에서는 이 구조체의 배열을 그대로 StructuredBuffer(t0)로 올린다 (Mesh.hlsl의 InstanceData)
    struct ObjectConstantData
    {
        core::Mat4 world;
        core::Mat4 normalMatrix;
        float color[4];
    };

    static_assert(sizeof(FrameConstantData) == 80, "Mesh.hlsl의 FrameConstants 크기와 달라졌습니다");
    static_assert(sizeof(ObjectConstantData) == 144, "Mesh.hlsl의 ObjectConstants 크기와 달라졌습니다");
}
