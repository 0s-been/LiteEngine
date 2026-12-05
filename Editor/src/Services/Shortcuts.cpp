#include "Editor/Services/Shortcuts.h"

#include "Editor/Services/EditorCamera.h"
#include "Editor/Services/ObjectActions.h"
#include "Editor/Services/Selection.h"

#include "Platform/Input.h"
#include "Scene/Scene.h"

namespace le::editor
{
    Shortcuts::Shortcuts(scene::Scene& scene, Selection& selection, ObjectActions& actions, EditorCamera& camera)
        : m_scene(scene)
        , m_selection(selection)
        , m_actions(actions)
        , m_camera(camera)
    {
        for (int i = 0; i < static_cast<int>(ShortcutAction::Count); ++i)
        {
            m_triggered[i] = false;
        }

        // 단축키 표 (03_Features.md F5)
        AddBinding(ShortcutAction::DeleteSelected, platform::KeyCode::Delete, false, false, "Delete");
        AddBinding(ShortcutAction::NewScene, platform::KeyCode::N, true, false, "N");
        AddBinding(ShortcutAction::FocusSelected, platform::KeyCode::F, false, false, "F");
        AddBinding(ShortcutAction::RenameSelected, platform::KeyCode::F2, false, false, "F2");
    }

    void Shortcuts::Update(const platform::Input& input, bool keyboardBlocked)
    {
        // 1. 지난 프레임 결과 지우기
        for (int i = 0; i < static_cast<int>(ShortcutAction::Count); ++i)
        {
            m_triggered[i] = false;
        }

        if (keyboardBlocked)
        {
            return;
        }

        // 2. 표를 돌면서 "키가 이번 프레임에 눌렸고, Ctrl / Shift 상태가 정확히 같은" 줄을 찾는다
        //    (Ctrl+N을 눌렀을 때 Ctrl 없는 N 단축키가 같이 실행되면 안 되니까 정확히 같아야 한다)
        bool ctrlDown = input.IsDown(platform::KeyCode::Ctrl);
        bool shiftDown = input.IsDown(platform::KeyCode::Shift);

        for (size_t i = 0; i < m_bindings.size(); ++i)
        {
            const Binding& binding = m_bindings[i];
            if (!input.IsPressed(binding.key))
            {
                continue;
            }
            if (binding.ctrl != ctrlDown || binding.shift != shiftDown)
            {
                continue;
            }

            m_triggered[static_cast<int>(binding.action)] = true;
            Execute(binding.action);
        }
    }

    bool Shortcuts::WasTriggered(ShortcutAction action) const
    {
        return m_triggered[static_cast<int>(action)];
    }

    const std::string& Shortcuts::GetLabel(ShortcutAction action) const
    {
        for (size_t i = 0; i < m_bindings.size(); ++i)
        {
            if (m_bindings[i].action == action)
            {
                return m_bindings[i].label;
            }
        }
        return m_emptyLabel;
    }

    void Shortcuts::AddBinding(ShortcutAction action, platform::KeyCode key, bool ctrl, bool shift, const char* keyName)
    {
        Binding binding;
        binding.action = action;
        binding.key = key;
        binding.ctrl = ctrl;
        binding.shift = shift;

        // 메뉴 표시용 글자: "Ctrl+Shift+N" 형태
        binding.label = "";
        if (ctrl)
        {
            binding.label += "Ctrl+";
        }
        if (shift)
        {
            binding.label += "Shift+";
        }
        binding.label += keyName;

        m_bindings.push_back(binding);
    }

    void Shortcuts::Execute(ShortcutAction action)
    {
        switch (action)
        {
        case ShortcutAction::DeleteSelected:
            m_actions.DeleteSelected();
            break;
        case ShortcutAction::NewScene:
            m_actions.NewScene();
            break;
        case ShortcutAction::FocusSelected:
            FocusSelected();
            break;
        case ShortcutAction::RenameSelected:
            // Objects 패널이 WasTriggered로 가져간다
            break;
        case ShortcutAction::Count:
            break;
        }
    }

    void Shortcuts::FocusSelected()
    {
        // 선택된 첫 오브젝트로 간다
        if (m_selection.GetCount() == 0)
        {
            return;
        }
        const scene::SceneObject* object = m_scene.FindObject(m_selection.GetSelected()[0]);
        if (object == nullptr)
        {
            return;
        }

        // 크기는 스케일 중 가장 큰 값으로 어림한다 (기본 도형은 크기 1 정도)
        // TODO(M5): AABB가 생기면 실제 메시 크기로 계산한다 (지금은 크기 10인 Plane이 너무 가깝게 잡힌다)
        const core::Vec3& scale = object->transform.GetScale();
        float size = scale.x;
        if (scale.y > size)
        {
            size = scale.y;
        }
        if (scale.z > size)
        {
            size = scale.z;
        }

        m_camera.Focus(object->transform.GetPosition(), size);
    }
}
