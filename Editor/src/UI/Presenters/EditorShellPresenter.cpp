#include "Editor/UI/Presenters/EditorShellPresenter.h"

#include "Editor/Services/ObjectActions.h"
#include "Editor/Services/Selection.h"
#include "Editor/Services/Shortcuts.h"

#include "Core/Log.h"

namespace le::editor
{
    EditorShellPresenter::EditorShellPresenter(ObjectActions& actions, Selection& selection, const Shortcuts& shortcuts)
        : m_actions(actions)
        , m_selection(selection)
        , m_shortcuts(shortcuts)
        , m_exitRequested(false)
    {
    }

    void EditorShellPresenter::OnNewSceneClicked()
    {
        m_actions.NewScene();
    }

    void EditorShellPresenter::OnExitClicked()
    {
        core::Log::Info("메뉴에서 종료 요청");
        m_exitRequested = true;
    }

    bool EditorShellPresenter::IsExitRequested() const
    {
        return m_exitRequested;
    }

    const std::string& EditorShellPresenter::GetNewSceneShortcutLabel() const
    {
        return m_shortcuts.GetLabel(ShortcutAction::NewScene);
    }

    const std::string& EditorShellPresenter::GetDeleteShortcutLabel() const
    {
        return m_shortcuts.GetLabel(ShortcutAction::DeleteSelected);
    }

    void EditorShellPresenter::OnDeleteClicked()
    {
        m_actions.DeleteSelected();
    }

    bool EditorShellPresenter::CanDelete() const
    {
        return m_selection.GetCount() > 0;
    }

    const std::vector<core::PrimitiveInfo>& EditorShellPresenter::GetCreatableTypes() const
    {
        return core::GetPrimitiveTable();
    }

    void EditorShellPresenter::OnCreatePrimitiveClicked(core::PrimitiveType type)
    {
        m_actions.CreatePrimitive(type);
    }

    void EditorShellPresenter::OnCreateEmptyClicked()
    {
        m_actions.CreateEmpty();
    }
}
