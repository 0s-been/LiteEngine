#pragma once

#include "DX12Common.h"
#include "ScenePipeline.h"
#include "ShaderConstants.h"

#include "Core/Geometry.h"
#include "Core/ObjectId.h"
#include "Renderer/RenderSettings.h"
#include "Scene/MeshLibrary.h"
#include "Scene/SceneObject.h"

#include <vector>

namespace le::core
{
    struct Frustum;
}

namespace le::scene
{
    class Scene;
}

namespace le::renderer
{
    class FrameConstants;
    class MeshBufferCache;

    // 씬 오브젝트를 그리는 데 쓰는 도우미 함수 모음 (메인 패스, 하이라이트, 섀도우 패스가 같이 쓴다).
    // [설계] M7까지 DX12Renderer.cpp 안의 static 함수였는데, 섀도우 패스(M8)도 써야 하고 파일이 600줄을 넘어서 꺼냈다.
    //        DX12Renderer는 "무엇을 어떤 순서로 그릴지"만 정하고, "어떻게 그릴지"는 여기서 한다.

    // GPU 인스턴싱 묶음 하나: 같은 메시, 같은 노멀맵을 쓰는 오브젝트들의 데이터
    // [설계] 드로우콜 하나에는 텍스처를 하나만 묶을 수 있어서 노멀맵이 다르면 다른 묶음이 된다 (M10)
    struct InstanceBatch
    {
        scene::MeshId mesh;
        scene::NormalMap normalMap = scene::NormalMap::None;
        std::vector<ObjectConstantData> instances;
    };

    // 그려야 하는 오브젝트면 돌려준다. 그리지 않는 것: 없는 ID, 지울 표시, 비활성, 메시 없음(Empty), 안 보이기
    const scene::SceneObject* FindDrawableObject(const scene::Scene& scene, core::ObjectId id);

    // 오브젝트의 월드 AABB가 절두체 안에 있는지
    bool IsInFrustum(const scene::SceneObject& object, const scene::MeshLibrary& meshes, const core::Frustum& frustum);

    // 셰이더로 넘길 오브젝트 데이터 (월드, 법선 행렬은 전치해서 넣는다)
    ObjectConstantData MakeObjectData(const core::Mat4& world, const scene::Material& material);

    // 그릴 수 있는 오브젝트를 만든 순서대로 모두 모은다 (카메라 컬링 전)
    // [주의] 포인터는 RenderScene 안에서만 쓴다 (프레임을 넘겨 들고 있지 않는다)
    std::vector<const scene::SceneObject*> CollectDrawableObjects(const scene::Scene& scene);

    // 같은 MeshId + 같은 노멀맵끼리 묶는다
    std::vector<InstanceBatch> BuildInstanceBatches(const std::vector<const scene::SceneObject*>& objects);

    // 메시 하나 / 묶음 하나를 그린다. 그렸으면 true
    bool DrawMesh(ID3D12GraphicsCommandList* commandList, MeshBufferCache& meshCache, FrameConstants& frameConstants,
                  const scene::MeshLibrary& meshes, scene::MeshId meshId, const core::Mat4& world,
                  const scene::Material& material);
    bool DrawInstanceBatch(ID3D12GraphicsCommandList* commandList, MeshBufferCache& meshCache,
                           FrameConstants& frameConstants, const scene::MeshLibrary& meshes, const InstanceBatch& batch);

    // 오브젝트 목록을 그린다. 인스턴싱이면 MeshId별로 묶어서 instancedKind로, 아니면 하나씩 singleKind로.
    // bindings(프레임 상수, 섀도우맵)는 Bind 안에서 같이 넣는다
    void DrawObjectList(ID3D12GraphicsCommandList* commandList, ScenePipeline& pipeline, ScenePipelineKind singleKind,
                        ScenePipelineKind instancedKind, const ScenePassBindings& bindings, MeshBufferCache& meshCache,
                        FrameConstants& frameConstants, const scene::MeshLibrary& meshes,
                        const std::vector<const scene::SceneObject*>& objects, bool instancing, RenderStats& stats);

    // 오브젝트들의 월드 AABB를 모두 감싸는 상자. 상자를 아는 오브젝트가 하나도 없으면 false
    bool ComputeObjectsBounds(const std::vector<const scene::SceneObject*>& objects, const scene::MeshLibrary& meshes,
                              core::AABB& outBounds);

    // yaw / pitch(도)로 빛이 "나아가는" 방향(정규화)을 만든다. pitch가 높을수록 아래로 내리쬔다
    core::Vec3 MakeLightDirection(float yawDegrees, float pitchDegrees);

    // 방향광 섀도우맵용 view * projection. 씬 상자를 감싸는 구가 섀도우맵에 꼭 맞게 들어간다
    // [설계] 카메라 절두체에 맞추는 방식(화질 좋음)보다 단순하고, 카메라가 움직여도 그림자가 떨리지 않는다
    core::Mat4 MakeDirectionalLightViewProjection(const core::Vec3& lightDirection, const core::AABB& sceneBounds);

    // 섀도우맵 텍셀 하나가 월드에서 덮는 크기 (빛 투영의 가로 폭 / 섀도우맵 크기).
    // normal offset(그림자 비교 위치를 노멀 쪽으로 미는 거리)을 텍셀 크기에 맞출 때 쓴다
    float ComputeShadowTexelWorldSize(const core::AABB& sceneBounds, uint32_t shadowMapSize);
}
