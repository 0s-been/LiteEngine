#include "SceneDrawing.h"

#include "FrameConstants.h"
#include "MeshBufferCache.h"
#include "TextureCache.h"

#include "Core/Frustum.h"
#include "Scene/MeshLibrary.h"
#include "Scene/Scene.h"

#include <algorithm>
#include <cmath>

namespace le::renderer
{
    // 이 오브젝트를 그려야 하는지. 일반 그리기와 하이라이트가 같은 조건을 쓴다
    // 그리지 않는 것: 없는 ID, 지울 표시, 비활성, 메시 없음(Empty), 안 보이기
    const scene::SceneObject* FindDrawableObject(const scene::Scene& scene, core::ObjectId id)
    {
        const scene::SceneObject* object = scene.FindObject(id);
        if (object == nullptr || scene.IsPendingDestroy(id))
        {
            return nullptr;
        }
        if (!object->active || !object->hasMeshRenderer || !object->meshRenderer.visible)
        {
            return nullptr;
        }
        return object;
    }

    // 오브젝트의 월드 AABB가 절두체 안에 있는지 (밖이면 그리지 않는다)
    bool IsInFrustum(const scene::SceneObject& object, const scene::MeshLibrary& meshes,
                            const core::Frustum& frustum)
    {
        core::AABB localBounds;
        if (!meshes.GetMeshBounds(object.meshRenderer.mesh, localBounds))
        {
            return true; // 상자를 모르면 일단 그린다
        }
        core::AABB worldBounds = core::TransformBounds(localBounds, object.transform.GetWorldMatrix());
        return core::IsAABBInFrustum(frustum, worldBounds);
    }

    // 오브젝트 하나의 셰이더 데이터 (월드, 법선 행렬, 색, metallic / roughness). 일반 그리기와 인스턴싱이 같이 쓴다
    //   법선 행렬 = world의 역행렬의 전치. 셰이더로 넘기는 행렬은 전부 한 번 더 전치한다
    ObjectConstantData MakeObjectData(const core::Mat4& world, const scene::Material& material)
    {
        const scene::Color& color = material.baseColor;
        ObjectConstantData objectData;
        core::Mat4 normalMatrix = core::Mat4::Transpose(core::Mat4::Inverse(world));
        objectData.world = core::Mat4::Transpose(world);
        objectData.normalMatrix = core::Mat4::Transpose(normalMatrix);
        objectData.color[0] = color.r;
        objectData.color[1] = color.g;
        objectData.color[2] = color.b;
        objectData.color[3] = color.a;
        objectData.material[0] = material.metallic;
        objectData.material[1] = material.roughness;
        // 노멀맵이 없으면 셰이더가 텍스처를 읽지 않는다 (평평한 노멀맵을 읽어도 결과는 같지만 조금이라도 덜 하려고)
        objectData.material[2] = (material.normalMap != scene::NormalMap::None) ? 1.0f : 0.0f;
        objectData.material[3] = 0.0f;
        return objectData;
    }

    // 묶음 하나를 DrawIndexedInstanced 한 번으로 그린다. 그렸으면 true
    bool DrawInstanceBatch(ID3D12GraphicsCommandList* commandList, MeshBufferCache& meshCache,
                                  FrameConstants& frameConstants, const scene::MeshLibrary& meshes,
                                  const InstanceBatch& batch)
    {
        // 1. GPU 버퍼 (처음이면 여기서 업로드)
        const core::MeshData* meshData = meshes.GetMesh(batch.mesh);
        if (meshData == nullptr)
        {
            return false;
        }
        const MeshGpuBuffers* buffers = meshCache.GetOrCreate(commandList, batch.mesh, *meshData);
        if (buffers == nullptr)
        {
            return false;
        }

        // 2. 인스턴스 배열을 한 번에 올리고 루트 SRV(t0)로 넘긴다
        uint32_t bytes = static_cast<uint32_t>(sizeof(ObjectConstantData) * batch.instances.size());
        uint64_t instanceAddress = frameConstants.Push(batch.instances.data(), bytes);
        if (instanceAddress == 0)
        {
            return false;
        }
        commandList->SetGraphicsRootShaderResourceView(kRootParamInstances, instanceAddress);

        // 3. 그리기: 인스턴스 수만큼 한 번에
        commandList->IASetVertexBuffers(0, 1, &buffers->vertexView);
        commandList->IASetIndexBuffer(&buffers->indexView);
        commandList->DrawIndexedInstanced(buffers->indexCount, static_cast<UINT>(batch.instances.size()), 0, 0, 0);
        return true;
    }

    // 메시 하나를 그린다: 오브젝트 상수 올리기 → 루트 CBV 지정 → 버퍼 지정 → DrawIndexed
    // 실제로 그렸으면 true (드로우콜 수를 세려고)
    bool DrawMesh(ID3D12GraphicsCommandList* commandList, MeshBufferCache& meshCache,
                         FrameConstants& frameConstants, const scene::MeshLibrary& meshes,
                         scene::MeshId meshId, const core::Mat4& world, const scene::Material& material)
    {
        // 1. CPU 메시 데이터와 GPU 버퍼 (처음이면 여기서 업로드)
        const core::MeshData* meshData = meshes.GetMesh(meshId);
        if (meshData == nullptr)
        {
            return false;
        }
        const MeshGpuBuffers* buffers = meshCache.GetOrCreate(commandList, meshId, *meshData);
        if (buffers == nullptr)
        {
            return false;
        }

        // 2. 오브젝트 상수
        ObjectConstantData objectData = MakeObjectData(world, material);

        uint64_t objectAddress = frameConstants.Push(&objectData, sizeof(objectData));
        if (objectAddress == 0)
        {
            return false;
        }

        // 3. 그리기
        commandList->SetGraphicsRootConstantBufferView(kRootParamObjectConstants, objectAddress);
        commandList->IASetVertexBuffers(0, 1, &buffers->vertexView);
        commandList->IASetIndexBuffer(&buffers->indexView);
        commandList->DrawIndexedInstanced(buffers->indexCount, 1, 0, 0, 0);
        return true;
    }

    // 그릴 수 있는 오브젝트를 만든 순서대로 모두 모은다 (카메라 컬링 전)
    // [주의] 포인터는 RenderScene 안에서만 쓴다 (프레임을 넘겨 들고 있지 않는다)
    std::vector<const scene::SceneObject*> CollectDrawableObjects(const scene::Scene& scene)
    {
        std::vector<const scene::SceneObject*> objects;
        const std::vector<core::ObjectId>& objectIds = scene.GetObjectIds();
        for (size_t i = 0; i < objectIds.size(); ++i)
        {
            const scene::SceneObject* object = FindDrawableObject(scene, objectIds[i]);
            if (object != nullptr)
            {
                objects.push_back(object);
            }
        }
        return objects;
    }

    // 같은 MeshId + 같은 노멀맵 + 같은 알베도끼리 묶는다 (텍스처는 묶음마다 하나만 바인딩할 수 있어서).
    // 묶음 수는 (도형 종류 x 텍스처 조합) 정도라서 목록을 직접 찾아도 충분하다
    std::vector<InstanceBatch> BuildInstanceBatches(const std::vector<const scene::SceneObject*>& objects)
    {
        std::vector<InstanceBatch> batches;
        for (size_t i = 0; i < objects.size(); ++i)
        {
            const scene::SceneObject* object = objects[i];

            int batchIndex = -1;
            for (size_t b = 0; b < batches.size(); ++b)
            {
                bool sameMesh = (batches[b].mesh.value == object->meshRenderer.mesh.value);
                bool sameNormalMap = (batches[b].normalMap == object->meshRenderer.material.normalMap);
                bool sameAlbedoMap = (batches[b].albedoMap == object->meshRenderer.material.albedoMap);
                if (sameMesh && sameNormalMap && sameAlbedoMap)
                {
                    batchIndex = static_cast<int>(b);
                    break;
                }
            }
            if (batchIndex < 0)
            {
                InstanceBatch newBatch;
                newBatch.mesh = object->meshRenderer.mesh;
                newBatch.normalMap = object->meshRenderer.material.normalMap;
                newBatch.albedoMap = object->meshRenderer.material.albedoMap;
                batches.push_back(newBatch);
                batchIndex = static_cast<int>(batches.size()) - 1;
            }

            batches[batchIndex].instances.push_back(
                MakeObjectData(object->transform.GetWorldMatrix(), object->meshRenderer.material));
        }
        return batches;
    }

    void BindSurfaceTextures(ID3D12GraphicsCommandList* commandList, const ScenePassBindings& bindings,
                             scene::NormalMap normalMap, scene::AlbedoMap albedoMap)
    {
        if (bindings.surfaceTextures == nullptr)
        {
            return;
        }
        D3D12_GPU_DESCRIPTOR_HANDLE normalSrv = bindings.surfaceTextures->GetNormalMapSrv(normalMap);
        if (normalSrv.ptr != 0)
        {
            commandList->SetGraphicsRootDescriptorTable(kRootParamNormalMap, normalSrv);
        }
        D3D12_GPU_DESCRIPTOR_HANDLE albedoSrv = bindings.surfaceTextures->GetAlbedoMapSrv(albedoMap);
        if (albedoSrv.ptr != 0)
        {
            commandList->SetGraphicsRootDescriptorTable(kRootParamAlbedoMap, albedoSrv);
        }
    }

    // 오브젝트 목록을 그린다. 인스턴싱이 켜져 있으면 MeshId별로 묶어서 instancedKind로, 꺼져 있으면 하나씩 singleKind로.
    // 메인 패스와 섀도우 패스가 같이 쓴다 (PSO 종류만 다르다). 그린 수는 stats에 더한다
    void DrawObjectList(ID3D12GraphicsCommandList* commandList, ScenePipeline& pipeline,
                               ScenePipelineKind singleKind, ScenePipelineKind instancedKind,
                               const ScenePassBindings& bindings,
                               MeshBufferCache& meshCache, FrameConstants& frameConstants,
                               const scene::MeshLibrary& meshes, const std::vector<const scene::SceneObject*>& objects,
                               bool instancing, RenderStats& stats)
    {
        if (instancing)
        {
            std::vector<InstanceBatch> batches = BuildInstanceBatches(objects);
            pipeline.Bind(commandList, instancedKind, bindings);
            for (size_t b = 0; b < batches.size(); ++b)
            {
                BindSurfaceTextures(commandList, bindings, batches[b].normalMap, batches[b].albedoMap);
                if (DrawInstanceBatch(commandList, meshCache, frameConstants, meshes, batches[b]))
                {
                    stats.drawnObjects = stats.drawnObjects + static_cast<uint32_t>(batches[b].instances.size());
                    stats.drawCalls = stats.drawCalls + 1;
                    stats.instanceBatches = stats.instanceBatches + 1;
                }
            }
            return;
        }

        pipeline.Bind(commandList, singleKind, bindings);
        for (size_t i = 0; i < objects.size(); ++i)
        {
            const scene::SceneObject* object = objects[i];
            BindSurfaceTextures(commandList, bindings, object->meshRenderer.material.normalMap,
                                object->meshRenderer.material.albedoMap);
            if (DrawMesh(commandList, meshCache, frameConstants, meshes, object->meshRenderer.mesh,
                         object->transform.GetWorldMatrix(), object->meshRenderer.material))
            {
                stats.drawnObjects = stats.drawnObjects + 1;
                stats.drawCalls = stats.drawCalls + 1;
            }
        }
    }

    bool ComputeObjectsBounds(const std::vector<const scene::SceneObject*>& objects, const scene::MeshLibrary& meshes,
                              core::AABB& outBounds)
    {
        bool hasAny = false;
        for (size_t i = 0; i < objects.size(); ++i)
        {
            const scene::SceneObject* object = objects[i];
            core::AABB localBounds;
            if (!meshes.GetMeshBounds(object->meshRenderer.mesh, localBounds))
            {
                continue;
            }
            core::AABB worldBounds = core::TransformBounds(localBounds, object->transform.GetWorldMatrix());

            // 처음 상자는 그대로, 다음부터는 축마다 더 작은 min / 더 큰 max를 고른다
            if (!hasAny)
            {
                outBounds = worldBounds;
                hasAny = true;
                continue;
            }
            outBounds.min.x = std::min(outBounds.min.x, worldBounds.min.x);
            outBounds.min.y = std::min(outBounds.min.y, worldBounds.min.y);
            outBounds.min.z = std::min(outBounds.min.z, worldBounds.min.z);
            outBounds.max.x = std::max(outBounds.max.x, worldBounds.max.x);
            outBounds.max.y = std::max(outBounds.max.y, worldBounds.max.y);
            outBounds.max.z = std::max(outBounds.max.z, worldBounds.max.z);
        }
        return hasAny;
    }

    std::vector<LightData> CollectLights(const scene::Scene& scene, uint32_t maxCount)
    {
        std::vector<LightData> lights;
        const std::vector<core::ObjectId>& objectIds = scene.GetObjectIds();
        for (size_t i = 0; i < objectIds.size(); ++i)
        {
            const scene::SceneObject* object = scene.FindObject(objectIds[i]);
            if (object == nullptr || !object->active || !object->hasLight)
            {
                continue;
            }
            if (lights.size() >= maxCount)
            {
                break;
            }

            const scene::Light& light = object->light;
            LightData data = {};
            // 1. 위치와 방향: 월드 행렬의 4행이 위치, 3행이 앞쪽(+Z) 축이다 (행 벡터 규칙)
            const core::Mat4& world = object->transform.GetWorldMatrix();
            data.position[0] = world.m[3][0];
            data.position[1] = world.m[3][1];
            data.position[2] = world.m[3][2];
            core::Vec3 forward = core::Normalize(core::Vec3(world.m[2][0], world.m[2][1], world.m[2][2]));
            data.direction[0] = forward.x;
            data.direction[1] = forward.y;
            data.direction[2] = forward.z;

            // 2. 색과 세기, 범위
            data.color[0] = light.color.r;
            data.color[1] = light.color.g;
            data.color[2] = light.color.b;
            data.intensity = light.intensity;
            data.range = light.range;

            // 3. 스포트: 각도 대신 cos 값을 넘긴다 (셰이더에서 dot 결과와 바로 비교할 수 있게)
            const float kDegreesToRadians = 3.14159265f / 180.0f;
            data.type = (light.type == scene::LightType::Spot) ? 1.0f : 0.0f;
            data.spotCosOuter = std::cos(light.spotOuterDegrees * kDegreesToRadians);
            data.spotCosInner = std::cos(light.spotInnerDegrees * kDegreesToRadians);
            lights.push_back(data);
        }
        return lights;
    }

    core::Mat4 MakeLightIconWorld(const scene::SceneObject& lightObject)
    {
        // 기본 구는 반지름 0.5라서 지름 = 아이콘 반지름 x 2로 키운다
        float diameter = scene::kLightIconRadius * 2.0f;
        core::Mat4 scale = core::Mat4::Scale(core::Vec3(diameter, diameter, diameter));
        core::Mat4 translation = core::Mat4::Translation(lightObject.transform.GetPosition());
        return scale * translation;
    }

    bool IsTransparentObject(const scene::SceneObject& object, bool alphaBlending)
    {
        if (!alphaBlending)
        {
            return false;
        }
        return object.meshRenderer.material.baseColor.a < 1.0f;
    }

    // 카메라까지 거리의 제곱 (비교만 하니 제곱근은 구하지 않는다)
    static float GetDistanceSquared(const scene::SceneObject& object, const core::Vec3& cameraPosition)
    {
        core::Vec3 offset = object.transform.GetPosition() - cameraPosition;
        return core::Dot(offset, offset);
    }

    void SortBackToFront(std::vector<const scene::SceneObject*>& objects, const core::Vec3& cameraPosition)
    {
        // 삽입 정렬: 반투명 오브젝트는 보통 몇 개 안 돼서 단순한 방법으로 충분하다
        for (size_t i = 1; i < objects.size(); ++i)
        {
            const scene::SceneObject* current = objects[i];
            float currentDistance = GetDistanceSquared(*current, cameraPosition);
            size_t j = i;
            while (j > 0 && GetDistanceSquared(*objects[j - 1], cameraPosition) < currentDistance)
            {
                objects[j] = objects[j - 1];
                j = j - 1;
            }
            objects[j] = current;
        }
    }

    core::Vec3 MakeLightDirection(float yawDegrees, float pitchDegrees)
    {
        // 수평 성분의 길이가 cos(pitch), 아래로 내려가는 성분이 sin(pitch)
        float yaw = core::ToRadians(yawDegrees);
        float pitch = core::ToRadians(pitchDegrees);
        float horizontal = std::cos(pitch);
        core::Vec3 direction(std::sin(yaw) * horizontal, -std::sin(pitch), std::cos(yaw) * horizontal);
        return core::Normalize(direction);
    }
}
