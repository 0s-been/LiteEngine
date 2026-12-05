#include "Editor/UI/Views/StatsView.h"

#include "Editor/UI/Presenters/StatsPresenter.h"

#include <imgui.h>

namespace le::editor
{
    StatsView::StatsView(StatsPresenter& presenter)
        : m_presenter(presenter)
    {
    }

    const char* StatsView::GetName() const
    {
        return "Stats";
    }

    void StatsView::Draw(bool* open)
    {
        if (!ImGui::Begin(GetName(), open))
        {
            ImGui::End();
            return;
        }

        const StatsState& state = m_presenter.GetState();
        ImGui::Text("FPS        %.1f (%.2f ms)", state.fps, state.frameMs);
        ImGui::Text("Objects    %u", state.objectCount);
        ImGui::Text("Draw calls %u", state.drawCallCount);

        ImGui::End();
    }
}
