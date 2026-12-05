#pragma once

#include "DX12Common.h"
#include "ShaderConstants.h"

#include "Core/Frustum.h"
#include "Core/Math.h"
#include "Core/ObjectId.h"
#include "Renderer/Camera.h"

#include <vector>

namespace le::scene
{
    class Scene;
    class MeshLibrary;
    struct SceneObject;
}

namespace le::renderer
{
    // 한 프레임 동안 패스끼리 넘기는 값. RenderScene의 첫 단계(PrepareFrame)에서 채우고, 뒤의 패스들이 읽는다.
    // [설계] M10까지는 RenderScene 한 함수 안의 지역 변수였다. 함수를 패스별로 나누면서 인자가 너무 많아져서 묶었다.
    //        패스마다 필요한 값이 달라서 "공통 패스 인터페이스"는 만들지 않고, 이 구조체 하나만 같이 쓴다.
    // [주의] 포인터는 이번 RenderScene 안에서만 쓴다. 프레임을 넘겨서 들고 있지 않는다
    struct FrameContext
    {
        // 1. RenderScene이 받은 것
        const scene::Scene* scene = nullptr;
        const scene::MeshLibrary* meshes = nullptr;
        const Camera* camera = nullptr;
        const std::vector<core::ObjectId>* selected = nullptr;
        ID3D12GraphicsCommandList* commandList = nullptr;

        // 2. 카메라
        core::Mat4 projection;
        core::Mat4 viewProjection;
        core::Frustum frustum;

        // 3. 그릴 목록: 그릴 수 있는 전부(섀도우 패스용) / 그중 절두체 안(화면용)
        std::vector<const scene::SceneObject*> drawableObjects;
        std::vector<const scene::SceneObject*> visibleObjects;

        // 4. 빛과 그림자
        core::Vec3 lightDirection;
        bool drawShadows = false;
        // CSM 구간. 끄면 구간 1개가 씬 전체를 덮는다
        uint32_t cascadeCount = 1;
        core::Mat4 lightViewProjections[kMaxShadowCascades];
        float cascadeSplits[kMaxShadowCascades] = {};          // 구간 i가 끝나는 카메라 깊이
        float shadowTexelWorldSizes[kMaxShadowCascades] = {};  // 구간 i의 섀도우맵 텍셀 하나가 덮는 월드 크기
        float shadowFadeStart = 0.0f;                           // 그림자가 흐려지기 시작하는 카메라 깊이

        // 5. 프레임 상수의 GPU 주소 (섀도우 패스용 빛 시점, 나머지 패스용 카메라 시점)
        uint64_t shadowFrameAddresses[kMaxShadowCascades] = {}; // 구간마다 빛 시점 하나
        uint64_t frameAddress = 0;
    };
}
