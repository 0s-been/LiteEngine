#include "Scene/Scene.h"

#include "Core/EventBus.h"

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
