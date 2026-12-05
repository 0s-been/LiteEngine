#include "Editor/Services/Shortcuts.h"

#include "Editor/Services/Commands/CommandHistory.h"
#include "Editor/Services/EditorCamera.h"
#include "Editor/Services/ObjectActions.h"
#include "Editor/Services/Selection.h"

#include "Platform/Input.h"
#include "Scene/MeshLibrary.h"
#include "Scene/Scene.h"

namespace le::editor
{
    Shortcuts::Shortcuts(scene::Scene& scene, const scene::MeshLibrary& meshes, Selection& selection,
                         ObjectActions& actions, CommandHistory& history, EditorCamera& camera)
        : m_scene(scene)
        , m_meshes(meshes)
        , m_selection(selection)
        , m_actions(actions)
        , m_history(history)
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
        AddBinding(ShortcutAction::Undo, platform::KeyCode::Z, true, false, "Z");
        AddBinding(ShortcutAction::Redo, platform::KeyCode::Y, true, false, "Y");
        AddBinding(ShortcutAction::DuplicateSelected, platform::KeyCode::D, true, false, "D");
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
        case ShortcutAction::Undo:
            m_history.Undo();
            break;
        case ShortcutAction::Redo:
            m_history.Redo();
            break;
        case ShortcutAction::DuplicateSelected:
            m_actions.DuplicateSelected();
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

        // 월드 AABB의 가운데를 보고, 대각선 절반(상자를 감싸는 구의 반지름)을 크기로 쓴다
        core::AABB bounds = m_scene.GetWorldBounds(m_selection.GetSelected()[0], m_meshes);
        float radius = core::Length(bounds.GetSize()) * 0.5f;
        m_camera.Focus(bounds.GetCenter(), radius);
    }
}
