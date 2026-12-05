#include "ShadowCascades.h"

#include <cmath>

namespace le::renderer
{
    // "그림자 거리 제한 없음"을 나타내는 아주 큰 깊이
    const float kNoShadowLimit = 1.0e30f;
    // 구간 나누기에서 로그 분할을 섞는 비율 (0 = 균등, 1 = 로그). 가까운 곳을 촘촘하게 하려고 로그 쪽을 많이 섞었다
    const float kSplitLogWeight = 0.75f;
    // 마지막 구간에서 그림자가 사라지기 시작하는 위치 (구간 길이의 비율)
    const float kFadeStartRatio = 0.9f;

    // 빛 방향으로 보는 뷰 행렬 (눈은 원점). 빛이 거의 수직이면 위 방향 (0, 1, 0)과 겹쳐서 z축을 위로 쓴다
    static core::Mat4 MakeLightRotation(const core::Vec3& lightDirection)
    {
        core::Vec3 direction = core::Normalize(lightDirection);
        core::Vec3 up(0.0f, 1.0f, 0.0f);
        if (std::fabs(direction.y) > 0.99f)
        {
            up = core::Vec3(0.0f, 0.0f, 1.0f);
        }
        core::Vec3 origin(0.0f, 0.0f, 0.0f);
        return core::Mat4::LookAtLH(origin, direction, up);
    }

    // 빛 투영이 감싸는 구의 반지름 (씬 상자의 대각선 절반)
    static float GetSceneSphereRadius(const core::AABB& sceneBounds)
    {
        float radius = core::Length(sceneBounds.GetSize()) * 0.5f;
        if (radius < 0.01f)
        {
            radius = 0.01f;
        }
        return radius;
    }

    // 구(center, radius)를 덮는 빛 직교 투영. 깊이 범위는 씬 전체 구까지 넓혀서 구 밖의 물체가 드리우는 그림자도 담는다
    //   snapToTexel: true면 구 중심을 섀도우맵 텍셀 단위로 맞춘다
    static core::Mat4 MakeLightViewProjectionForSphere(const core::Mat4& lightRotation, const core::Vec3& center,
                                                      float radius, const core::AABB& sceneBounds,
                                                      uint32_t shadowMapSize, bool snapToTexel)
    {
        // 1. 구 중심을 빛 공간으로
        core::Vec3 lightCenter = core::TransformPoint(center, lightRotation);

        // 2. 텍셀 스냅: 카메라가 조금 움직이면 구 중심도 조금 움직이는데, 텍셀보다 작게 움직이면 섀도우맵 격자가
        //    물체 위에서 미끄러져 그림자 가장자리가 반짝인다. 중심을 텍셀 크기의 배수로 맞추면 격자가 고정된다
        if (snapToTexel)
        {
            float texelSize = (radius * 2.0f) / static_cast<float>(shadowMapSize);
            lightCenter.x = std::floor(lightCenter.x / texelSize) * texelSize;
            lightCenter.y = std::floor(lightCenter.y / texelSize) * texelSize;
        }

        // 3. 깊이 범위: 이 구의 앞 ~ 뒤와, 씬 전체 구의 앞 ~ 뒤를 모두 덮는다
        core::Vec3 lightSceneCenter = core::TransformPoint(sceneBounds.GetCenter(), lightRotation);
        float sceneRadius = GetSceneSphereRadius(sceneBounds);
        float nearZ = lightCenter.z - radius;
        if (lightSceneCenter.z - sceneRadius < nearZ)
        {
            nearZ = lightSceneCenter.z - sceneRadius;
        }
        float farZ = lightCenter.z + radius;
        if (lightSceneCenter.z + sceneRadius > farZ)
        {
            farZ = lightSceneCenter.z + sceneRadius;
        }

        // 4. 가로 / 세로는 구의 지름
        core::Mat4 lightProjection = core::Mat4::OrthographicOffCenterLH(
            lightCenter.x - radius, lightCenter.x + radius, lightCenter.y - radius, lightCenter.y + radius, nearZ, farZ);
        return lightRotation * lightProjection;
    }

    ShadowCascades MakeEmptyShadowCascades()
    {
        ShadowCascades cascades;
        cascades.count = 1;
        for (uint32_t i = 0; i < kMaxShadowCascades; ++i)
        {
            cascades.lightViewProjections[i] = core::Mat4::Identity();
            cascades.splitDepths[i] = kNoShadowLimit;
            cascades.texelWorldSizes[i] = 0.0f;
        }
        cascades.fadeStartDepth = kNoShadowLimit;
        return cascades;
    }

    ShadowCascades MakeSingleShadowCascade(const core::Vec3& lightDirection, const core::AABB& sceneBounds,
                                           uint32_t shadowMapSize)
    {
        // 씬 상자를 감싸는 구 하나. 빛이 어느 방향이든 구는 같은 크기라서 그림자가 떨리지 않는다
        ShadowCascades cascades = MakeEmptyShadowCascades();
        core::Mat4 lightRotation = MakeLightRotation(lightDirection);
        float radius = GetSceneSphereRadius(sceneBounds);
        cascades.lightViewProjections[0] = MakeLightViewProjectionForSphere(lightRotation, sceneBounds.GetCenter(),
                                                                            radius, sceneBounds, shadowMapSize, false);
        cascades.texelWorldSizes[0] = (radius * 2.0f) / static_cast<float>(shadowMapSize);
        return cascades;
    }

    ShadowCascades MakeShadowCascades(const Camera& camera, float aspectRatio, float shadowDistance,
                                      uint32_t cascadeCount, const core::Vec3& lightDirection,
                                      const core::AABB& sceneBounds, uint32_t shadowMapSize)
    {
        ShadowCascades cascades = MakeEmptyShadowCascades();
        if (cascadeCount < 1)
        {
            cascadeCount = 1;
        }
        if (cascadeCount > kMaxShadowCascades)
        {
            cascadeCount = kMaxShadowCascades;
        }
        cascades.count = cascadeCount;

        // 1. 그림자를 그릴 깊이 범위: near ~ min(그림자 거리, far)
        float nearDepth = camera.nearPlane;
        float farDepth = shadowDistance;
        if (camera.farPlane < farDepth)
        {
            farDepth = camera.farPlane;
        }

        // 2. 구간 경계: 균등 분할과 로그 분할을 섞는다
        //    균등만 쓰면 가까운 구간이 너무 길어서 선명해지지 않고, 로그만 쓰면 가까운 구간이 너무 짧다
        for (uint32_t i = 0; i < cascadeCount; ++i)
        {
            float ratio = static_cast<float>(i + 1) / static_cast<float>(cascadeCount);
            float uniformSplit = nearDepth + (farDepth - nearDepth) * ratio;
            float logSplit = nearDepth * std::pow(farDepth / nearDepth, ratio);
            cascades.splitDepths[i] = kSplitLogWeight * logSplit + (1.0f - kSplitLogWeight) * uniformSplit;
        }
        cascades.splitDepths[cascadeCount - 1] = farDepth;

        // 3. 그림자가 사라지기 시작하는 곳: 마지막 구간의 90% 지점
        float lastStart = nearDepth;
        if (cascadeCount > 1)
        {
            lastStart = cascades.splitDepths[cascadeCount - 2];
        }
        cascades.fadeStartDepth = lastStart + (farDepth - lastStart) * kFadeStartRatio;

        // 4. 구간마다 부분 절두체의 꼭짓점 8개 → 감싸는 구 → 빛 행렬
        core::Mat4 cameraToWorld = core::Mat4::Inverse(camera.view);
        core::Mat4 lightRotation = MakeLightRotation(lightDirection);
        float tanHalfFov = std::tan(core::ToRadians(camera.verticalFovDegrees) * 0.5f);
        float sliceStart = nearDepth;
        for (uint32_t i = 0; i < cascadeCount; ++i)
        {
            float sliceEnd = cascades.splitDepths[i];

            // 4-1. 꼭짓점: 앞면(sliceStart)과 뒷면(sliceEnd)의 네 모서리 (뷰 공간 → 월드)
            core::Vec3 corners[8];
            float depths[2] = { sliceStart, sliceEnd };
            int cornerIndex = 0;
            for (int d = 0; d < 2; ++d)
            {
                float halfHeight = depths[d] * tanHalfFov;
                float halfWidth = halfHeight * aspectRatio;
                corners[cornerIndex + 0] = core::TransformPoint(core::Vec3(-halfWidth, halfHeight, depths[d]), cameraToWorld);
                corners[cornerIndex + 1] = core::TransformPoint(core::Vec3(halfWidth, halfHeight, depths[d]), cameraToWorld);
                corners[cornerIndex + 2] = core::TransformPoint(core::Vec3(-halfWidth, -halfHeight, depths[d]), cameraToWorld);
                corners[cornerIndex + 3] = core::TransformPoint(core::Vec3(halfWidth, -halfHeight, depths[d]), cameraToWorld);
                cornerIndex = cornerIndex + 4;
            }

            // 4-2. 구: 중심은 꼭짓점 평균, 반지름은 가장 먼 꼭짓점까지 거리
            //      카메라가 돌아도 부분 절두체 모양은 같아서 반지름이 변하지 않는다 (섀도우맵 텍셀 크기가 고정 = 떨림 없음)
            core::Vec3 center(0.0f, 0.0f, 0.0f);
            for (int c = 0; c < 8; ++c)
            {
                center = center + corners[c];
            }
            center = center * (1.0f / 8.0f);
            float radius = 0.0f;
            for (int c = 0; c < 8; ++c)
            {
                float distance = core::Length(corners[c] - center);
                if (distance > radius)
                {
                    radius = distance;
                }
            }
            // 소수점 오차로 반지름이 프레임마다 아주 조금씩 달라지지 않게 1/16 단위로 올림
            radius = std::ceil(radius * 16.0f) / 16.0f;

            // 4-3. 빛 행렬 (텍셀 스냅 포함)
            cascades.lightViewProjections[i] = MakeLightViewProjectionForSphere(lightRotation, center, radius,
                                                                                sceneBounds, shadowMapSize, true);
            cascades.texelWorldSizes[i] = (radius * 2.0f) / static_cast<float>(shadowMapSize);

            sliceStart = sliceEnd;
        }
        return cascades;
    }
}
