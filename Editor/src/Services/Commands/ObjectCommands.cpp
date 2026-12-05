#include "Editor/Services/Commands/ObjectCommands.h"

#include "Scene/Scene.h"

namespace le::editor
{
    // ---- CreateObjectCommand ----

    CreateObjectCommand::CreateObjectCommand(scene::Scene& scene, const std::vector<scene::SceneObject>& objects,
                                             const std::string& name)
        : m_scene(scene)
        , m_objects(objects)
        , m_name(name)
    {
    }

    void CreateObjectCommand::Execute()
    {
        // 1. 처음 실행: 새로 만들고 ID와 목록 위치를 기억한다
        if (m_createdIds.empty())
        {
            for (size_t i = 0; i < m_objects.size(); ++i)
            {
                core::ObjectId id = m_scene.CreateObject(m_objects[i]);
                m_createdIds.push_back(id);
                m_orderIndices.push_back(m_scene.GetOrderIndex(id));
            }
            return;
        }

        // 2. Redo: 같은 ID, 같은 자리로 되살린다 (앞에서부터 넣어야 목록 위치가 맞는다)
        for (size_t i = 0; i < m_createdIds.size(); ++i)
        {
            m_scene.RestoreObject(m_createdIds[i], m_objects[i], m_orderIndices[i]);
        }
    }

    void CreateObjectCommand::Undo()
    {
        for (size_t i = 0; i < m_createdIds.size(); ++i)
        {
            m_scene.DestroyObject(m_createdIds[i]);
        }
    }

    const char* CreateObjectCommand::GetName() const
    {
        return m_name.c_str();
    }

    const std::vector<core::ObjectId>& CreateObjectCommand::GetCreatedIds() const
    {
        return m_createdIds;
    }

    // ---- DeleteObjectCommand ----

    DeleteObjectCommand::DeleteObjectCommand(scene::Scene& scene, const std::vector<core::ObjectId>& ids)
        : m_scene(scene)
        , m_ids(ids)
    {
    }

    void DeleteObjectCommand::Execute()
    {
        // 1. 지우기 전에 값과 목록 위치를 모두 저장한다 (지우면 위치가 당겨지므로 먼저 전부 저장)
        m_snapshots.clear();
        for (size_t i = 0; i < m_ids.size(); ++i)
        {
            const scene::SceneObject* object = m_scene.FindObject(m_ids[i]);
            if (object == nullptr)
            {
                continue;
            }

            Snapshot snapshot;
            snapshot.id = m_ids[i];
            snapshot.object = *object;
            snapshot.orderIndex = m_scene.GetOrderIndex(m_ids[i]);
            m_snapshots.push_back(snapshot);
        }

        // 2. 지운다 (실제 삭제는 프레임 끝)
        for (size_t i = 0; i < m_snapshots.size(); ++i)
        {
            m_scene.DestroyObject(m_snapshots[i].id);
        }
    }

    void DeleteObjectCommand::Undo()
    {
        // 목록 위치가 작은 것부터 넣어야 각자 원래 자리로 들어간다.
        // 그래서 남은 것 중 위치가 가장 작은 것을 하나씩 골라서 되살린다 (개수가 적어서 단순하게 했다)
        std::vector<bool> restored(m_snapshots.size(), false);
        for (size_t count = 0; count < m_snapshots.size(); ++count)
        {
            int smallest = -1;
            for (size_t i = 0; i < m_snapshots.size(); ++i)
            {
                if (restored[i])
                {
                    continue;
                }
                if (smallest < 0 || m_snapshots[i].orderIndex < m_snapshots[smallest].orderIndex)
                {
                    smallest = static_cast<int>(i);
                }
            }

            const Snapshot& snapshot = m_snapshots[smallest];
            m_scene.RestoreObject(snapshot.id, snapshot.object, snapshot.orderIndex);
            restored[smallest] = true;
        }
    }

    const char* DeleteObjectCommand::GetName() const
    {
        return "Delete";
    }
}
