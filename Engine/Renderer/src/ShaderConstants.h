#pragma once

#include "Core/Math.h"

#include <cstdint>

namespace le::renderer
{
    // CSM 구간 수의 최대값. 섀도우맵 배열 장 수, 프레임 상수의 빛 행렬 수와 같다 (Mesh.hlsl도 3으로 맞춘다)
    const uint32_t kMaxShadowCascades = 3;

    // 셰이더 상수 버퍼(assets/shaders/Mesh.hlsl)와 메모리 배치가 같아야 하는 구조체들.
    // [주의] HLSL cbuffer는 16바이트 단위로 묶인다. float3 다음에 float 하나를 붙여 16바이트를 맞췄다.
    //        행렬은 넘기기 전에 Transpose 한다.

    // b0: 프레임마다 한 번
    struct FrameConstantData
    {
        core::Mat4 viewProjection;      // 섀도우 패스에서는 빛의 view * projection
        core::Mat4 view;                // 카메라 뷰 행렬 (프리패스에서 노멀을 뷰 공간으로 바꿀 때)
        core::Mat4 lightViewProjections[kMaxShadowCascades]; // 구간마다 월드 → 섀도우맵 공간 (메인 패스의 그림자 비교용)
        core::Vec3 lightDirection;
        float ambient;
        float shadowEnabled;            // 1이면 그림자 비교, 0이면 안 함 (bool 대신 float로 16바이트 맞추기 쉽게)
        float softShadows;              // 1이면 PCF 3x3, 0이면 한 번만 비교
        float shadowBias;               // 비교 전에 깊이에서 빼는 값 (shadow acne 방지)
        float shadowTexelSize;          // 1 / 섀도우맵 크기 (PCF에서 옆 텍셀로 옮길 때)
        float ssaoEnabled;              // 1이면 ambient에 SSAO 결과를 곱한다
        float pbrEnabled;               // 1이면 PBR(Cook-Torrance), 0이면 예전 Lambert
        float normalMapping;            // 1이면 노멀맵을 읽는다
        float cascadeCount;             // 쓰는 구간 수 (1 ~ kMaxShadowCascades). CSM을 끄면 1 (M13, 예전 shadowNormalOffset 자리)
        core::Vec3 cameraPosition;      // 반사광(specular) 계산에 쓰는 카메라 월드 위치
        float gammaCorrection;          // 1이면 색(머티리얼 색)을 sRGB → 선형으로 바꿔서 계산한다 (M11, 예전 padding 자리)
        // M12 IBL. 256바이트가 꽉 차서 16바이트를 더했다 (상수 버퍼는 256 단위로 올라가서 한 번에 512바이트를 쓴다)
        float iblEnabled;               // 1이면 간접광을 IBL 텍스처에서 읽는다, 0이면 예전 "ambient * 색"
        float iblIntensity;             // IBL 간접광 세기 배율
        float prefilteredMaxMip;        // prefiltered 큐브맵의 마지막 밉 번호 (roughness 1 = 이 밉)
        float showCascades;             // 1이면 구간마다 색을 칠한다 (M13, 예전 padding 자리)
        // M13 CSM
        float cascadeSplits[4];         // x, y, z: 구간 i가 끝나는 카메라 깊이(뷰 공간 z). w: 그림자가 흐려지기 시작하는 깊이
        float cascadeNormalOffsets[4];  // x, y, z: 구간마다 그림자 비교 위치를 노멀 쪽으로 미는 최대 거리 (텍셀 크기가 달라서). w는 안 씀
        // M14 시차 매핑
        float parallaxEnabled;          // 1이면 노멀맵이 있는 오브젝트에 시차 매핑 (노멀맵 알파 = 높이)
        float parallaxScale;            // 가장 깊은 곳의 깊이 (UV 단위). 클수록 깊게 파여 보인다
        float lightCount;               // t8 빛 목록에서 읽을 개수 (M17, 예전 padding 자리)
        float sunIntensity;             // 방향광(해) 세기 배율 (M17, 예전 padding 자리)
        // M18 디퍼드: 화면 좌표 + 깊이 → 월드 위치로 되돌릴 때 쓰는 (view * projection)의 역행렬. 448 → 512바이트
        core::Mat4 inverseViewProjection;
        // M19 포워드+: x = 1이면 타일 빛 목록(t13)만 계산, y = 가로 타일 수, z = 1이면 타일 빛 수를 색으로 표시, w 안 씀
        float forwardPlus[4];
    };

    // t8: 점광원 / 스포트 하나 (M17). 프레임마다 씬의 빛을 모아 배열로 올린다 (StructuredBuffer, 루트 SRV)
    // [주의] Mesh.hlsl의 PointLightData와 배치가 같아야 한다
    struct LightData
    {
        float position[3];
        float range;            // 이 거리에서 빛이 0
        float color[3];         // 색 (sRGB 그대로. 셰이더가 감마 설정에 따라 선형으로 바꾼다)
        float intensity;
        float direction[3];     // 스포트가 비추는 방향 (정규화됨)
        float type;             // 0 = 점광원, 1 = 스포트
        float spotCosOuter;     // cos(바깥 각도). 이보다 바깥이면 0
        float spotCosInner;     // cos(안쪽 각도). 이보다 안쪽이면 100%
        float padding[2];
    };

    // 한 프레임에 계산하는 빛의 최대 개수. 넘으면 앞에서부터 이만큼만 쓴다
    const uint32_t kMaxLights = 256;

    // b1: 오브젝트마다 한 번
    // GPU 인스턴싱에서는 이 구조체의 배열을 그대로 StructuredBuffer(t0)로 올린다 (Mesh.hlsl의 InstanceData)
    struct ObjectConstantData
    {
        core::Mat4 world;
        core::Mat4 normalMatrix;
        float color[4];
        float material[4];              // x = metallic, y = roughness, z / w는 안 씀
    };

    static_assert(sizeof(FrameConstantData) == 528, "Mesh.hlsl의 FrameConstants 크기와 달라졌습니다");
    static_assert(sizeof(ObjectConstantData) == 160, "Mesh.hlsl의 ObjectConstants 크기와 달라졌습니다");
    static_assert(sizeof(LightData) == 64, "Mesh.hlsl의 PointLightData 크기와 달라졌습니다");
}
