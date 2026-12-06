#include "Editor/UI/Presenters/EditorShellPresenter.h"

#include "Editor/Services/Commands/CommandHistory.h"
#include "Editor/Services/ObjectActions.h"
#include "Editor/Services/Selection.h"
#include "Editor/Services/Shortcuts.h"

#include "Core/Log.h"

namespace le::editor
{
    EditorShellPresenter::EditorShellPresenter(ObjectActions& actions, CommandHistory& history, Selection& selection,
                                               const Shortcuts& shortcuts)
        : m_actions(actions)
        , m_history(history)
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

    std::string EditorShellPresenter::GetUndoMenuText() const
    {
        if (!m_history.CanUndo())
        {
            return "Undo";
        }
        return std::string("Undo ") + m_history.GetUndoName();
    }

    std::string EditorShellPresenter::GetRedoMenuText() const
    {
        if (!m_history.CanRedo())
        {
            return "Redo";
        }
        return std::string("Redo ") + m_history.GetRedoName();
    }

    bool EditorShellPresenter::CanUndo() const
    {
        return m_history.CanUndo();
    }

    bool EditorShellPresenter::CanRedo() const
    {
        return m_history.CanRedo();
    }

    void EditorShellPresenter::OnUndoClicked()
    {
        m_history.Undo();
    }

    void EditorShellPresenter::OnRedoClicked()
    {
        m_history.Redo();
    }

    void EditorShellPresenter::OnDuplicateClicked()
    {
        m_actions.DuplicateSelected();
    }

    const std::string& EditorShellPresenter::GetShortcutLabel(ShortcutAction action) const
    {
        return m_shortcuts.GetLabel(action);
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

    void EditorShellPresenter::OnCreateTestGridClicked()
    {
        m_actions.CreateTestGrid();
    }

    void EditorShellPresenter::OnCreateMaterialTestClicked()
    {
        m_actions.CreateMaterialTest();
    }

    void EditorShellPresenter::OnCreateTextureTestClicked()
    {
        m_actions.CreateTextureTest();
    }

    void EditorShellPresenter::OnCreateTransparencyTestClicked()
    {
        m_actions.CreateTransparencyTest();
    }

    void EditorShellPresenter::OnCreateEmptyClicked()
    {
        m_actions.CreateEmpty();
    }

    void EditorShellPresenter::OnCreateLightClicked(scene::LightType type)
    {
        m_actions.CreateLight(type);
    }

    void EditorShellPresenter::OnCreateLightTestClicked(int gridSize)
    {
        m_actions.CreateLightTest(gridSize);
    }
}
