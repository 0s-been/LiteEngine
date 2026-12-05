#include "Editor/Services/ObjectActions.h"

#include "Editor/Services/Selection.h"

#include "Core/Log.h"
#include "Scene/MeshLibrary.h"
#include "Scene/Scene.h"

#include <vector>

namespace le::editor
{
    ObjectActions::ObjectActions(scene::Scene& scene, const scene::MeshLibrary& meshes, Selection& selection)
        : m_scene(scene)
        , m_meshes(meshes)
        , m_selection(selection)
    {
    }

    core::ObjectId ObjectActions::CreatePrimitive(core::PrimitiveType type)
    {
        // 1. 도형 표에서 이름을 찾는다
        const char* name = "Object";
        const std::vector<core::PrimitiveInfo>& table = core::GetPrimitiveTable();
        for (size_t i = 0; i < table.size(); ++i)
        {
            if (table[i].type == type)
            {
                name = table[i].name;
                break;
            }
        }

        // 2. 메시를 가진 오브젝트를 만든다 (메시는 MeshLibrary의 것을 MeshId로 공유)
        scene::SceneObject object;
        object.name = name;
        object.hasMeshRenderer = true;
        object.meshRenderer.mesh = m_meshes.GetPrimitiveMesh(type);

        // TODO(M6): CreateObjectCommand
        core::ObjectId id = m_scene.CreateObject(object);
        m_selection.Select(id);
        core::Log::Info("오브젝트 생성: %s", name);
        return id;
    }

    core::ObjectId ObjectActions::CreateEmpty()
    {
        scene::SceneObject object;
        object.name = "Empty";
        object.hasMeshRenderer = false;

        // TODO(M6): CreateObjectCommand
        core::ObjectId id = m_scene.CreateObject(object);
        m_selection.Select(id);
        core::Log::Info("오브젝트 생성: Empty");
        return id;
    }

    void ObjectActions::DeleteSelected()
    {
        // 선택 목록은 실제 삭제(FlushDestroyed) 때 Selection이 알아서 비운다. 여기서는 표시만 한다
        const std::vector<core::ObjectId>& selected = m_selection.GetSelected();
        if (selected.empty())
        {
            return;
        }

        // TODO(M6): DeleteObjectCommand
        for (size_t i = 0; i < selected.size(); ++i)
        {
            m_scene.DestroyObject(selected[i]);
        }
        core::Log::Info("오브젝트 %zu개 삭제", selected.size());
    }

    bool ObjectActions::Rename(core::ObjectId id, const std::string& newName)
    {
        if (newName.empty())
        {
            core::Log::Warn("이름은 비워 둘 수 없습니다");
            return false;
        }

        // TODO(M6): RenameCommand
        return m_scene.SetObjectName(id, newName);
    }

    void ObjectActions::NewScene()
    {
        // TODO(M6): Undo 기록을 비운다
        m_scene.DestroyAllObjects();
        core::Log::Info("새 씬");
    }
}
