#include "Editor/Services/Commands/PropertyCommands.h"

#include "Scene/Scene.h"

namespace le::editor
{
    // ---- RenameCommand ----

    RenameCommand::RenameCommand(scene::Scene& scene, core::ObjectId id, const std::string& oldName,
                                 const std::string& newName)
        : m_scene(scene)
        , m_id(id)
        , m_oldName(oldName)
        , m_newName(newName)
    {
    }

    void RenameCommand::Execute()
    {
        m_scene.SetObjectName(m_id, m_newName);
    }

    void RenameCommand::Undo()
    {
        m_scene.SetObjectName(m_id, m_oldName);
    }

    const char* RenameCommand::GetName() const
    {
        return "Rename";
    }

    // ---- SetTransformCommand ----

    SetTransformCommand::SetTransformCommand(scene::Scene& scene, core::ObjectId id, const scene::Transform& before,
                                             const scene::Transform& after)
        : m_scene(scene)
        , m_id(id)
        , m_before(before)
        , m_after(after)
    {
    }

    void SetTransformCommand::Execute()
    {
        Apply(m_after);
    }

    void SetTransformCommand::Undo()
    {
        Apply(m_before);
    }

    const char* SetTransformCommand::GetName() const
    {
        return "Transform";
    }

    void SetTransformCommand::Apply(const scene::Transform& transform)
    {
        scene::SceneObject* object = m_scene.FindObject(m_id);
        if (object == nullptr)
        {
            return;
        }
        object->transform = transform;
    }

    // ---- SetMaterialCommand ----

    SetMaterialCommand::SetMaterialCommand(scene::Scene& scene, core::ObjectId id, const scene::Material& before,
                                           const scene::Material& after)
        : m_scene(scene)
        , m_id(id)
        , m_before(before)
        , m_after(after)
    {
    }

    void SetMaterialCommand::Execute()
    {
        Apply(m_after);
    }

    void SetMaterialCommand::Undo()
    {
        Apply(m_before);
    }

    const char* SetMaterialCommand::GetName() const
    {
        return "Material";
    }

    void SetMaterialCommand::Apply(const scene::Material& material)
    {
        scene::SceneObject* object = m_scene.FindObject(m_id);
        if (object == nullptr || !object->hasMeshRenderer)
        {
            return;
        }
        object->meshRenderer.material = material;
    }

    // ---- SetActiveCommand ----

    SetActiveCommand::SetActiveCommand(scene::Scene& scene, core::ObjectId id, bool before, bool after)
        : m_scene(scene)
        , m_id(id)
        , m_before(before)
        , m_after(after)
    {
    }

    void SetActiveCommand::Execute()
    {
        Apply(m_after);
    }

    void SetActiveCommand::Undo()
    {
        Apply(m_before);
    }

    const char* SetActiveCommand::GetName() const
    {
        return m_after ? "Activate" : "Deactivate";
    }

    void SetActiveCommand::Apply(bool active)
    {
        m_scene.SetObjectActive(m_id, active);
    }
}
