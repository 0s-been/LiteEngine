#include "Editor/UI/Views/ObjectsView.h"

#include <imgui.h>

namespace le::editor
{
    const char* ObjectsView::GetName() const
    {
        return "Objects";
    }

    void ObjectsView::Draw(bool* open)
    {
        if (ImGui::Begin(GetName(), open))
        {
            ImGui::TextDisabled("M3에서 구현 예정");
        }
        ImGui::End();
    }
}
