#pragma once

#include "ShaderConstants.h"

#include "Core/Geometry.h"
#include "Core/Math.h"
#include "Renderer/Camera.h"

#include <cstdint>

namespace le::renderer
{
    // CSM(Cascaded Shadow Maps) 구간 계산 결과. 구간마다 섀도우맵 한 장을 쓴다
    struct ShadowCascades
    {
        uint32_t count = 1;
        core::Mat4 lightViewProjections[kMaxShadowCascades]; // 구간 i: 월드 → 섀도우맵 공간
        float splitDepths[kMaxShadowCascades] = {};          // 구간 i가 끝나는 카메라 깊이 (뷰 공간 z)
        float texelWorldSizes[kMaxShadowCascades] = {};      // 구간 i의 섀도우맵 텍셀 하나가 덮는 월드 크기
        float fadeStartDepth = 0.0f;                         // 이 카메라 깊이부터 그림자가 서서히 사라진다
    };

    // 그림자를 그리지 않을 때의 값 (구간 1개, 행렬은 단위 행렬, 거리 제한 없음)
    ShadowCascades MakeEmptyShadowCascades();

    // CSM을 끈 경우: 구간 1개가 씬 상자를 감싸는 구 전체를 덮는다 (M8 방식)
    // 카메라가 움직여도 그림자가 떨리지 않지만, 씬이 넓으면 텍셀 하나가 커서 그림자가 계단진다
    ShadowCascades MakeSingleShadowCascade(const core::Vec3& lightDirection, const core::AABB& sceneBounds,
                                           uint32_t shadowMapSize);

    // CSM을 켠 경우: 카메라 near ~ shadowDistance를 cascadeCount개 구간으로 나누고, 구간마다 그 부분 절두체만 덮는다.
    // 가까운 구간은 좁은 곳에 섀도우맵 한 장을 다 써서 선명하다.
    //   aspectRatio: 씬 뷰 가로 / 세로 (카메라 투영과 같은 값)
    //   sceneBounds: 그림자를 드리우는 오브젝트 전부. 구간 밖이라도 빛 쪽에 있는 물체가 섀도우맵에 들어가게 깊이 범위에 쓴다
    // [설계] "어디를 덮을지" 계산(CPU 수학)만 하고 GPU 리소스는 모른다. 텍스처는 ShadowMapPass가 맡는다
    ShadowCascades MakeShadowCascades(const Camera& camera, float aspectRatio, float shadowDistance,
                                      uint32_t cascadeCount, const core::Vec3& lightDirection,
                                      const core::AABB& sceneBounds, uint32_t shadowMapSize);
}
