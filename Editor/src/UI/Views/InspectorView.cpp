#include "Editor/UI/Views/InspectorView.h"

#include <imgui.h>

namespace le::editor
{
    const char* InspectorView::GetName() const
    {
        return "Inspector";
    }

    void InspectorView::Draw(bool* open)
    {
        if (ImGui::Begin(GetName(), open))
        {
            ImGui::TextDisabled("M3에서 구현 예정");
        }
        ImGui::End();
    }
}
