#include "Editor/UI/Views/SceneView.h"

#include <imgui.h>

namespace le::editor
{
    const char* SceneView::GetName() const
    {
        return "Scene";
    }

    void SceneView::Draw(bool* open)
    {
        if (ImGui::Begin(GetName(), open))
        {
            ImGui::TextDisabled("M2에서 구현 예정");
        }
        ImGui::End();
    }
}
