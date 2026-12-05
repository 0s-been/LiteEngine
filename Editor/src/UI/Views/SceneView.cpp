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
                bool hovered = ImGui::IsItemHovered();
                m_presenter.OnViewportHovered(hovered);

                // 4. 픽킹용 클릭. 좌표는 창이 아니라 "이미지 왼쪽 위" 기준이다 (패널을 어디에 도킹해도 맞게)
                ImVec2 imageTopLeft = ImGui::GetItemRectMin();
                ImVec2 mouse = ImGui::GetMousePos();
                float localX = mouse.x - imageTopLeft.x;
                float localY = mouse.y - imageTopLeft.y;
                const ImGuiIO& io = ImGui::GetIO();

                if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                {
                    m_presenter.OnPointerPressed(localX, localY, io.KeyAlt);
                }
                // 뗄 때는 이미지 밖일 수도 있어서 hover를 보지 않는다 (Presenter가 누른 적이 없으면 무시한다)
                if (ImGui::IsMouseReleased(ImGuiMouseButton_Left))
                {
                    m_presenter.OnPointerReleased(localX, localY, io.KeyCtrl);
                }
            }
        }
        ImGui::End();
    }
}
