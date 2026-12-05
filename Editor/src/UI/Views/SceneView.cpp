#include "Editor/UI/Views/SceneView.h"

#include "Editor/UI/Presenters/ScenePresenter.h"

#include <imgui.h>

namespace le::editor
{
    SceneView::SceneView(ScenePresenter& presenter)
        : m_presenter(presenter)
    {
    }

    const char* SceneView::GetName() const
    {
        return "Scene";
    }

    void SceneView::Draw(bool* open)
    {
        // 씬 이미지가 패널을 꽉 채우도록 안쪽 여백을 없앤다
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        bool visible = ImGui::Begin(GetName(), open);
        ImGui::PopStyleVar();

        if (visible)
        {
            // 1. 이미지가 들어갈 영역 크기를 Presenter에 알린다 (렌더러가 이 크기로 텍스처를 만든다)
            ImVec2 size = ImGui::GetContentRegionAvail();
            if (size.x >= 1.0f && size.y >= 1.0f)
            {
                m_presenter.OnViewportResized(static_cast<uint32_t>(size.x), static_cast<uint32_t>(size.y));
            }

            // 2. 텍스처가 있으면 그린다
            uint64_t textureId = m_presenter.GetTextureId();
            if (textureId != 0)
            {
                ImGui::Image(ImTextureRef(static_cast<ImTextureID>(textureId)), size);

                // 3. 마우스가 이미지 위에 있으면 알린다 (다른 창이 위에 겹쳐 있으면 false가 나온다)
                m_presenter.OnViewportHovered(ImGui::IsItemHovered());
            }
        }
        ImGui::End();
    }
}
