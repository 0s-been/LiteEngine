#include "Editor/UI/Views/InspectorView.h"

#include "Editor/UI/Presenters/InspectorPresenter.h"

#include <imgui.h>

#include <cstdio>

namespace le::editor
{
    // 드래그할 때 마우스 1픽셀당 바뀌는 양
    const float kPositionDragSpeed = 0.05f;
    const float kRotationDragSpeed = 0.5f;
    const float kScaleDragSpeed = 0.01f;

    InspectorView::InspectorView(InspectorPresenter& presenter)
        : m_presenter(presenter)
        , m_nameBuffer()
        , m_nameEditing(false)
        , m_nameBufferOwner()
    {
    }

    const char* InspectorView::GetName() const
    {
        return "Inspector";
    }

    void InspectorView::Draw(bool* open)
    {
        if (!ImGui::Begin(GetName(), open))
        {
            ImGui::End();
            return;
        }

        const InspectorState& state = m_presenter.GetState();

        // 1. 선택이 없거나 여러 개
        if (!state.hasObject)
        {
            if (state.selectedCount == 0)
            {
                ImGui::TextDisabled("선택된 오브젝트 없음");
            }
            else
            {
                ImGui::Text("%u개 선택됨", state.selectedCount);
            }
            m_nameEditing = false;
            ImGui::End();
            return;
        }

        // 2. 이름: 입력 중이 아니거나 다른 오브젝트로 바뀌었으면 버퍼를 새 값으로 채운다
        if (!m_nameEditing || state.id != m_nameBufferOwner)
        {
            std::snprintf(m_nameBuffer, sizeof(m_nameBuffer), "%s", state.name.c_str());
            m_nameBufferOwner = state.id;
        }
        ImGui::InputText("Name", m_nameBuffer, sizeof(m_nameBuffer));
        m_nameEditing = ImGui::IsItemActive();
        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            m_presenter.OnNameCommitted(m_nameBuffer);
        }

        bool active = state.active;
        if (ImGui::Checkbox("Active", &active))
        {
            m_presenter.OnActiveChanged(active);
        }

        // 3. Transform
        ImGui::SeparatorText("Transform");

        float position[3] = { state.position.x, state.position.y, state.position.z };
        if (ImGui::DragFloat3("Position", position, kPositionDragSpeed))
        {
            m_presenter.OnPositionChanged(core::Vec3(position[0], position[1], position[2]));
        }

        float rotation[3] = { state.rotationDegrees.x, state.rotationDegrees.y, state.rotationDegrees.z };
        if (ImGui::DragFloat3("Rotation", rotation, kRotationDragSpeed, 0.0f, 0.0f, "%.1f°"))
        {
            m_presenter.OnRotationChanged(core::Vec3(rotation[0], rotation[1], rotation[2]));
        }

        float scale[3] = { state.scale.x, state.scale.y, state.scale.z };
        if (ImGui::DragFloat3("Scale", scale, kScaleDragSpeed))
        {
            m_presenter.OnScaleChanged(core::Vec3(scale[0], scale[1], scale[2]));
        }

        // 4. Mesh Renderer (Empty 오브젝트에는 없다)
        if (state.hasMeshRenderer)
        {
            ImGui::SeparatorText("Mesh Renderer");
            ImGui::Text("Mesh: %s", state.meshName.c_str());

            float color[3] = { state.color.r, state.color.g, state.color.b };
            if (ImGui::ColorEdit3("Color", color))
            {
                scene::Color newColor = state.color;
                newColor.r = color[0];
                newColor.g = color[1];
                newColor.b = color[2];
                m_presenter.OnColorChanged(newColor);
            }
        }

        ImGui::End();
    }
}
