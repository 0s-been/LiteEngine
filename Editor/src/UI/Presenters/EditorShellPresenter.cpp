#include "Editor/UI/Presenters/EditorShellPresenter.h"

#include "Core/Log.h"

namespace le::editor
{
    EditorShellPresenter::EditorShellPresenter()
        : m_exitRequested(false)
    {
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
}
