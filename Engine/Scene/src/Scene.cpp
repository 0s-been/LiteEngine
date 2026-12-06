#include "Scene/Scene.h"

#include "Scene/MeshLibrary.h"

#include "Core/EventBus.h"
#include "Core/Intersect.h"

namespace le::scene
{
    Scene::Scene(core::EventBus& events)
        : m_events(events)
    {
    }

    core::ObjectId Scene::CreateObject(const SceneObject& initial)
    {
        // 1. 빈 칸이 있으면 다시 쓰고, 없으면 새 칸을 만든다
        uint32_t index = 0;
        if (!m_freeIndices.empty())
        {
            index = m_freeIndices.back();
            m_freeIndices.pop_back();
        }
        else
        {
            index = static_cast<uint32_t>(m_slots.size());
            m_slots.push_back(Slot());
        }

        // 2. 칸 채우기. generation은 지울 때 올렸으니 여기서는 그대로 쓴다
        Slot& slot = m_slots[index];
        slot.object = initial;
        slot.alive = true;
        slot.pendingDestroy = false;

        core::ObjectId id;
        id.index = index;
        id.generation = slot.generation;
        m_order.push_back(id);

        // 3. 알림
        core::Event event;
        event.type = core::EventType::ObjectCreated;
        event.objectId = id;
        m_events.Publish(event);
        return id;
    }

    bool Scene::RestoreObject(core::ObjectId id, const SceneObject& object, int orderIndex)
    {
        if (!id.IsValid() || id.index >= m_slots.size())
        {
            return false;
        }
        Slot& slot = m_slots[id.index];

        // 1. 같은 프레임 안이라 아직 지울 표시만 된 상태: 표시를 취소하고 값만 되돌린다
        if (slot.alive)
        {
            if (slot.generation != id.generation || !slot.pendingDestroy)
            {
                return false; // 다른 오브젝트가 쓰는 칸이다
            }

            slot.pendingDestroy = false;
            slot.object = object;
            for (size_t i = 0; i < m_pendingDestroy.size(); ++i)
            {
                if (m_pendingDestroy[i] == id)
                {
                    m_pendingDestroy.erase(m_pendingDestroy.begin() + i);
                    break;
                }
            }
            return true;
        }

        // 2. 빈 칸 목록에서 이 칸을 뺀다
        for (size_t i = 0; i < m_freeIndices.size(); ++i)
        {
            if (m_freeIndices[i] == id.index)
            {
                m_freeIndices.erase(m_freeIndices.begin() + i);
                break;
            }
        }

        // 3. 칸을 채우고 generation을 예전 값으로 돌린다
        //    [주의] generation이 뒤로 가는 셈이다. Undo / Redo는 항상 순서대로 되돌리기 때문에
        //           이 칸을 그 사이에 다른 오브젝트가 쓰고 있지 않다 (쓰고 있으면 위 1에서 false).
        slot.object = object;
        slot.alive = true;
        slot.pendingDestroy = false;
        slot.generation = id.generation;

        // 4. 목록의 원래 자리에 넣는다
        if (orderIndex < 0 || orderIndex > static_cast<int>(m_order.size()))
        {
            orderIndex = static_cast<int>(m_order.size());
        }
        m_order.insert(m_order.begin() + orderIndex, id);

        core::Event event;
        event.type = core::EventType::ObjectCreated;
        event.objectId = id;
        m_events.Publish(event);
        return true;
    }

    int Scene::GetOrderIndex(core::ObjectId id) const
    {
        for (size_t i = 0; i < m_order.size(); ++i)
        {
            if (m_order[i] == id)
            {
                return static_cast<int>(i);
            }
        }
        return -1;
    }

    bool Scene::DestroyObject(core::ObjectId id)
    {
        Slot* slot = FindSlot(id);
        if (slot == nullptr)
        {
            return false;
        }
        if (slot->pendingDestroy)
        {
            // 같은 프레임에 두 번 지워도 한 번만 처리한다
            return true;
        }

        slot->pendingDestroy = true;
        m_pendingDestroy.push_back(id);
        return true;
    }

    void Scene::DestroyAllObjects()
    {
        for (size_t i = 0; i < m_order.size(); ++i)
        {
            DestroyObject(m_order[i]);
        }
    }

    void Scene::FlushDestroyed()
    {
        // [주의] ObjectDestroyed를 받은 쪽이 또 DestroyObject를 부를 수 있어서, 목록을 먼저 옮겨 놓고 돈다
        std::vector<core::ObjectId> destroyList;
        destroyList.swap(m_pendingDestroy);

        for (size_t i = 0; i < destroyList.size(); ++i)
        {
            core::ObjectId id = destroyList[i];
            Slot* slot = FindSlot(id);
            if (slot == nullptr)
            {
                continue;
            }

            // 1. 칸 비우기. generation을 올려서 예전 ID로는 더 이상 찾을 수 없게 한다
            slot->object = SceneObject();
            slot->alive = false;
            slot->pendingDestroy = false;
            slot->generation = slot->generation + 1;
            m_freeIndices.push_back(id.index);
            RemoveFromOrder(id);

            // 2. 알림 (지워지기 전의 ID)
            core::Event event;
            event.type = core::EventType::ObjectDestroyed;
            event.objectId = id;
            m_events.Publish(event);
        }
    }

    SceneObject* Scene::FindObject(core::ObjectId id)
    {
        Slot* slot = FindSlot(id);
        if (slot == nullptr)
        {
            return nullptr;
        }
        return &slot->object;
    }

    const SceneObject* Scene::FindObject(core::ObjectId id) const
    {
        const Slot* slot = FindSlot(id);
        if (slot == nullptr)
        {
            return nullptr;
        }
        return &slot->object;
    }

    bool Scene::IsPendingDestroy(core::ObjectId id) const
    {
        const Slot* slot = FindSlot(id);
        if (slot == nullptr)
        {
            return false;
        }
        return slot->pendingDestroy;
    }

    bool Scene::SetObjectName(core::ObjectId id, const std::string& name)
    {
        SceneObject* object = FindObject(id);
        if (object == nullptr)
        {
            return false;
        }
        if (object->name == name)
        {
            return true;
        }

        object->name = name;

        core::Event event;
        event.type = core::EventType::ObjectChanged;
        event.objectId = id;
        m_events.Publish(event);
        return true;
    }

    bool Scene::Raycast(const core::Ray& worldRay, const MeshLibrary& meshes, RaycastHit& outHit) const
    {
        bool found = false;
        float closestT = 1e30f;

        for (size_t i = 0; i < m_order.size(); ++i)
        {
            core::ObjectId id = m_order[i];
            const Slot* slot = FindSlot(id);
            if (slot == nullptr || slot->pendingDestroy)
            {
                continue;
            }

            const SceneObject& object = slot->object;
            if (!object.active)
            {
                continue;
            }

            // 0. 빛 오브젝트: 메시가 없어서 빛 아이콘 크기의 구로 검사한다 (M17)
            if (object.hasLight)
            {
                float lightT = 0.0f;
                if (core::IntersectRaySphere(worldRay, object.transform.GetPosition(), kLightIconRadius, lightT) &&
                    lightT < closestT)
                {
                    closestT = lightT;
                    outHit.id = id;
                    found = true;
                }
            }

            if (!object.hasMeshRenderer || !object.meshRenderer.visible)
            {
                continue;
            }

            const core::MeshData* mesh = meshes.GetMesh(object.meshRenderer.mesh);
            core::AABB localBounds;
            if (mesh == nullptr || !meshes.GetMeshBounds(object.meshRenderer.mesh, localBounds))
            {
                continue;
            }

            // 1. 월드 AABB로 먼저 거른다. 상자에 안 맞거나 이미 찾은 것보다 멀면 삼각형을 볼 필요가 없다
            const core::Mat4& world = object.transform.GetWorldMatrix();
            core::AABB worldBounds = core::TransformBounds(localBounds, world);
            float boxT = 0.0f;
            if (!core::IntersectRayAABB(worldRay, worldBounds, boxT) || boxT > closestT)
            {
                continue;
            }

            // 2. 레이를 오브젝트 로컬 공간으로 바꾼다
            //    [설계] 원점은 점으로, 방향은 방향으로 역행렬을 곱하고 방향을 "정규화하지 않는다".
            //           그러면 로컬 레이 위의 t와 월드 레이 위의 t가 같은 점을 가리킨다.
            //           (로컬 점 = 월드 점 * 역행렬 이고, 이 변환은 직선 위의 비율을 그대로 유지한다)
            //           그래서 회전 / 비균일 스케일이 다른 오브젝트끼리도 t를 그대로 비교할 수 있다.
            //           정규화하면 오브젝트마다 t의 단위가 달라져서 비교할 수 없게 된다.
            core::Mat4 inverseWorld = core::Mat4::Inverse(world);
            core::Ray localRay;
            localRay.origin = core::TransformPoint(worldRay.origin, inverseWorld);
            localRay.direction = core::TransformDirection(worldRay.direction, inverseWorld);

            // 3. 삼각형을 전부 검사해서 가장 가까운 t
            for (size_t index = 0; index + 2 < mesh->indices.size(); index += 3)
            {
                const core::Vec3& a = mesh->vertices[mesh->indices[index]].position;
                const core::Vec3& b = mesh->vertices[mesh->indices[index + 1]].position;
                const core::Vec3& c = mesh->vertices[mesh->indices[index + 2]].position;

                float t = 0.0f;
                // 앞면만: 렌더링이 뒷면을 그리지 않으니 안 보이는 면(Plane 아래쪽 등)은 클릭되지 않게
                if (core::IntersectRayTriangle(localRay, a, b, c, true, t) && t < closestT)
                {
                    closestT = t;
                    outHit.id = id;
                    found = true;
                }
            }
        }

        if (found)
        {
            outHit.t = closestT;
            outHit.point = worldRay.origin + worldRay.direction * closestT;
        }
        return found;
    }

    core::AABB Scene::GetWorldBounds(core::ObjectId id, const MeshLibrary& meshes) const
    {
        core::AABB result;
        const SceneObject* object = FindObject(id);
        if (object == nullptr)
        {
            return result;
        }

        const core::Mat4& world = object->transform.GetWorldMatrix();
        core::AABB localBounds;
        if (!object->hasMeshRenderer || !meshes.GetMeshBounds(object->meshRenderer.mesh, localBounds))
        {
            // 메시가 없으면 위치 한 점
            core::Vec3 position = object->transform.GetPosition();
            result.min = position;
            result.max = position;
            return result;
        }
        return core::TransformBounds(localBounds, world);
    }

    bool Scene::SetObjectActive(core::ObjectId id, bool active)
    {
        SceneObject* object = FindObject(id);
        if (object == nullptr)
        {
            return false;
        }
        if (object->active == active)
        {
            return true;
        }

        object->active = active;

        core::Event event;
        event.type = core::EventType::ObjectChanged;
        event.objectId = id;
        m_events.Publish(event);
        return true;
    }

    const std::vector<core::ObjectId>& Scene::GetObjectIds() const
    {
        return m_order;
    }

    uint32_t Scene::GetObjectCount() const
    {
        return static_cast<uint32_t>(m_order.size());
    }

    Scene::Slot* Scene::FindSlot(core::ObjectId id)
    {
        if (!id.IsValid() || id.index >= m_slots.size())
        {
            return nullptr;
        }

        Slot& slot = m_slots[id.index];
        if (!slot.alive || slot.generation != id.generation)
        {
            return nullptr;
        }
        return &slot;
    }

    const Scene::Slot* Scene::FindSlot(core::ObjectId id) const
    {
        if (!id.IsValid() || id.index >= m_slots.size())
        {
            return nullptr;
        }

        const Slot& slot = m_slots[id.index];
        if (!slot.alive || slot.generation != id.generation)
        {
            return nullptr;
        }
        return &slot;
    }

    void Scene::RemoveFromOrder(core::ObjectId id)
    {
        for (size_t i = 0; i < m_order.size(); ++i)
        {
            if (m_order[i] == id)
            {
                m_order.erase(m_order.begin() + i);
                return;
            }
        }
    }
}
