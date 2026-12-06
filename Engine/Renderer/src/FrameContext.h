#pragma once

#include "DX12Common.h"
#include "SceneDrawing.h"
#include "ShaderConstants.h"
#include "ShadowCascades.h"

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
    struct MeshGpuBuffers;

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

        // 3. 그릴 목록
        //    drawableObjects: 불투명 오브젝트 전부 (섀도우 패스용, 카메라 컬링 전)
        //    visibleObjects: 그중 절두체 안 (프리패스, 메인 패스용)
        //    transparentObjects: 반투명이면서 절두체 안. 카메라에서 먼 것부터 (M15)
        std::vector<const scene::SceneObject*> drawableObjects;
        std::vector<const scene::SceneObject*> visibleObjects;
        std::vector<const scene::SceneObject*> transparentObjects;

        // 4. 빛과 그림자
        core::Vec3 lightDirection;
        bool drawShadows = false;
        // CSM 구간. 끄면 구간 1개가 씬 전체를 덮는다
        ShadowCascades shadowCascades;

        // 5. 프레임 상수의 GPU 주소 (섀도우 패스용 빛 시점, 나머지 패스용 카메라 시점)
        uint64_t shadowFrameAddresses[kMaxShadowCascades] = {}; // 구간마다 빛 시점 하나
        uint64_t frameAddress = 0;
        uint64_t transparentFrameAddress = 0; // 반투명 패스용 (SSAO를 끈 것만 다르다)

        // 5-1. 빛 목록 (M17): 점광원 / 스포트. 셰이더는 t8로 읽는다
        std::vector<LightData> lights;
        uint64_t lightsAddress = 0;
        bool forwardPlus = false;   // 이번 프레임을 포워드+로 그리는지 (빛 컬링을 하고 타일 목록으로 계산, M19)

        // 6. GPU 컬링 (M16). gpuCulling이면 visibleObjects는 CPU 컬링 전(불투명 전부)이고,
        //    프리패스와 메인 패스는 gpuBatches를 GPU 컬링 결과로 그린다
        bool gpuCulling = false;
        std::vector<InstanceBatch> gpuBatches;
        std::vector<const MeshGpuBuffers*> gpuBatchBuffers; // 묶음마다 메시 버퍼 (없으면 nullptr, 그 묶음은 건너뛴다)
    };
}
