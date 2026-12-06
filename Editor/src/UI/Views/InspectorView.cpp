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
        , m_colorWasActive(false)
        , m_lightColorWasActive(false)
    {
    }

    const char* InspectorView::GetName() const
    {
        return "Inspector";
    }

    void InspectorView::ReportEditState()
    {
        // 방금 그린 위젯을 기준으로 판단한다
        if (ImGui::IsItemActivated())
        {
            m_presenter.OnEditBegin();
        }
        // AfterEdit가 아닌 Deactivated를 쓴다: 잡았다가 값을 안 바꾸고 놓아도 편집 상태를 끝내야 한다
        if (ImGui::IsItemDeactivated())
        {
            m_presenter.OnEditEnd();
        }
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

        // 위젯마다: 잡으면 OnEditBegin, 값이 바뀌면 미리 보기, 놓으면 OnEditEnd (드래그 한 번 = Undo 한 번)
        float position[3] = { state.position.x, state.position.y, state.position.z };
        bool positionChanged = ImGui::DragFloat3("Position", position, kPositionDragSpeed);
        ReportEditState();
        if (positionChanged)
        {
            m_presenter.OnPositionChanged(core::Vec3(position[0], position[1], position[2]));
        }

        float rotation[3] = { state.rotationDegrees.x, state.rotationDegrees.y, state.rotationDegrees.z };
        bool rotationChanged = ImGui::DragFloat3("Rotation", rotation, kRotationDragSpeed, 0.0f, 0.0f, "%.1f°");
        ReportEditState();
        if (rotationChanged)
        {
            m_presenter.OnRotationChanged(core::Vec3(rotation[0], rotation[1], rotation[2]));
        }

        float scale[3] = { state.scale.x, state.scale.y, state.scale.z };
        bool scaleChanged = ImGui::DragFloat3("Scale", scale, kScaleDragSpeed);
        ReportEditState();
        if (scaleChanged)
        {
            m_presenter.OnScaleChanged(core::Vec3(scale[0], scale[1], scale[2]));
        }

        // 4. Mesh Renderer (Empty 오브젝트에는 없다)
        if (state.hasMeshRenderer)
        {
            ImGui::SeparatorText("Mesh Renderer");
            ImGui::Text("Mesh: %s", state.meshName.c_str());

            // 5. Material
            ImGui::SeparatorText("Material");

            // [주의] 색 위젯은 다른 위젯과 다르게 "지난 프레임에 잡고 있었나"를 직접 기억해서 시작 / 끝을 판단한다.
            //        색 고르기 팝업(picker) 안에서 드래그하면 IsItemActive는 맞게 나오지만,
            //        놓을 때 IsItemDeactivated가 오지 않는다 (ImGui 소스 ColorEdit4 끝부분 확인).
            float color[3] = { state.material.baseColor.r, state.material.baseColor.g, state.material.baseColor.b };
            bool colorChanged = ImGui::ColorEdit3("Base Color", color);
            bool colorActive = ImGui::IsItemActive();

            // 1. 잡기 시작
            if (colorActive && !m_colorWasActive)
            {
                m_presenter.OnEditBegin();
            }

            // 2. 값 반영. 잡지 않고 바뀐 경우(팝업의 원래 색 버튼 클릭 등)는 그 자리에서 시작 + 끝으로 한 번 기록한다
            if (colorChanged)
            {
                bool singleEdit = !colorActive && !m_colorWasActive;
                if (singleEdit)
                {
                    m_presenter.OnEditBegin();
                }

                scene::Material newMaterial = state.material;
                newMaterial.baseColor.r = color[0];
                newMaterial.baseColor.g = color[1];
                newMaterial.baseColor.b = color[2];
                m_presenter.OnMaterialChanged(newMaterial);

                if (singleEdit)
                {
                    m_presenter.OnEditEnd();
                }
            }

            // 3. 놓음
            if (!colorActive && m_colorWasActive)
            {
                m_presenter.OnEditEnd();
            }
            m_colorWasActive = colorActive;

            // Opacity(Base Color 알파): 1보다 작으면 반투명으로 그린다 (M15). 드래그 한 번 = Undo 한 번
            float opacity = state.material.baseColor.a;
            bool opacityChanged = ImGui::SliderFloat("Opacity", &opacity, 0.0f, 1.0f, "%.2f");
            ReportEditState();
            if (opacityChanged)
            {
                scene::Material newMaterial = state.material;
                newMaterial.baseColor.a = opacity;
                m_presenter.OnMaterialChanged(newMaterial);
            }

            // Metallic / Roughness: 드래그 한 번 = Undo 한 번 (Transform과 같은 방식)
            float metallic = state.material.metallic;
            bool metallicChanged = ImGui::SliderFloat("Metallic", &metallic, 0.0f, 1.0f, "%.2f");
            ReportEditState();
            if (metallicChanged)
            {
                scene::Material newMaterial = state.material;
                newMaterial.metallic = metallic;
                m_presenter.OnMaterialChanged(newMaterial);
            }

            float roughness = state.material.roughness;
            bool roughnessChanged = ImGui::SliderFloat("Roughness", &roughness, 0.0f, 1.0f, "%.2f");
            ReportEditState();
            if (roughnessChanged)
            {
                scene::Material newMaterial = state.material;
                newMaterial.roughness = roughness;
                m_presenter.OnMaterialChanged(newMaterial);
            }

            // 알베도 콤보: 노멀맵 콤보와 같은 방식
            int currentAlbedoMap = static_cast<int>(state.material.albedoMap);
            if (ImGui::BeginCombo("Albedo Map", m_presenter.GetAlbedoMapName(currentAlbedoMap)))
            {
                for (int i = 0; i < m_presenter.GetAlbedoMapCount(); ++i)
                {
                    bool isSelected = (i == currentAlbedoMap);
                    if (ImGui::Selectable(m_presenter.GetAlbedoMapName(i), isSelected) && !isSelected)
                    {
                        scene::Material newMaterial = state.material;
                        newMaterial.albedoMap = static_cast<scene::AlbedoMap>(i);
                        m_presenter.OnEditBegin();
                        m_presenter.OnMaterialChanged(newMaterial);
                        m_presenter.OnEditEnd();
                    }
                    if (isSelected)
                    {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }

            // 노멀맵 콤보: 고르는 순간 끝나는 편집이라 시작 + 반영 + 끝을 한 번에 부른다
            int currentNormalMap = static_cast<int>(state.material.normalMap);
            if (ImGui::BeginCombo("Normal Map", m_presenter.GetNormalMapName(currentNormalMap)))
            {
                for (int i = 0; i < m_presenter.GetNormalMapCount(); ++i)
                {
                    bool isSelected = (i == currentNormalMap);
                    if (ImGui::Selectable(m_presenter.GetNormalMapName(i), isSelected) && !isSelected)
                    {
                        scene::Material newMaterial = state.material;
                        newMaterial.normalMap = static_cast<scene::NormalMap>(i);
                        m_presenter.OnEditBegin();
                        m_presenter.OnMaterialChanged(newMaterial);
                        m_presenter.OnEditEnd();
                    }
                    if (isSelected)
                    {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }
        }

        // 6. Light (빛 오브젝트만, M17)
        if (state.hasLight)
        {
            ImGui::SeparatorText("Light");

            // 종류 콤보: 고르는 순간 끝나는 편집이라 시작 + 반영 + 끝을 한 번에 부른다
            int currentType = static_cast<int>(state.light.type);
            if (ImGui::BeginCombo("Type", m_presenter.GetLightTypeName(currentType)))
            {
                for (int i = 0; i < m_presenter.GetLightTypeCount(); ++i)
                {
                    bool isSelected = (i == currentType);
                    if (ImGui::Selectable(m_presenter.GetLightTypeName(i), isSelected) && !isSelected)
                    {
                        scene::Light newLight = state.light;
                        newLight.type = static_cast<scene::LightType>(i);
                        m_presenter.OnEditBegin();
                        m_presenter.OnLightChanged(newLight);
                        m_presenter.OnEditEnd();
                    }
                    if (isSelected)
                    {
                        ImGui::SetItemDefaultFocus();
                    }
                }
                ImGui::EndCombo();
            }

            // 색: Base Color와 같은 방식 (지난 프레임에 잡고 있었는지로 시작 / 끝을 판단한다)
            float lightColor[3] = { state.light.color.r, state.light.color.g, state.light.color.b };
            bool lightColorChanged = ImGui::ColorEdit3("Color", lightColor);
            bool lightColorActive = ImGui::IsItemActive();
            if (lightColorActive && !m_lightColorWasActive)
            {
                m_presenter.OnEditBegin();
            }
            if (lightColorChanged)
            {
                bool singleEdit = !lightColorActive && !m_lightColorWasActive;
                if (singleEdit)
                {
                    m_presenter.OnEditBegin();
                }
                scene::Light newLight = state.light;
                newLight.color.r = lightColor[0];
                newLight.color.g = lightColor[1];
                newLight.color.b = lightColor[2];
                m_presenter.OnLightChanged(newLight);
                if (singleEdit)
                {
                    m_presenter.OnEditEnd();
                }
            }
            if (!lightColorActive && m_lightColorWasActive)
            {
                m_presenter.OnEditEnd();
            }
            m_lightColorWasActive = lightColorActive;

            // 세기, 범위: 드래그 한 번 = Undo 한 번
            float intensity = state.light.intensity;
            bool intensityChanged = ImGui::DragFloat("Intensity", &intensity, 0.05f, 0.0f, 100.0f, "%.2f");
            ReportEditState();
            if (intensityChanged)
            {
                scene::Light newLight = state.light;
                newLight.intensity = intensity;
                m_presenter.OnLightChanged(newLight);
            }

            float range = state.light.range;
            bool rangeChanged = ImGui::DragFloat("Range", &range, 0.05f, 0.5f, 50.0f, "%.2f");
            ReportEditState();
            if (rangeChanged)
            {
                scene::Light newLight = state.light;
                newLight.range = range;
                m_presenter.OnLightChanged(newLight);
            }

            // 스포트 각도 (방향은 Transform의 회전. 앞쪽 +Z를 비춘다)
            if (state.light.type == scene::LightType::Spot)
            {
                float inner = state.light.spotInnerDegrees;
                bool innerChanged = ImGui::SliderFloat("Inner Angle", &inner, 0.0f, 80.0f, "%.1f");
                ReportEditState();
                if (innerChanged)
                {
                    scene::Light newLight = state.light;
                    newLight.spotInnerDegrees = inner;
                    m_presenter.OnLightChanged(newLight);
                }

                float outer = state.light.spotOuterDegrees;
                bool outerChanged = ImGui::SliderFloat("Outer Angle", &outer, 1.0f, 80.0f, "%.1f");
                ReportEditState();
                if (outerChanged)
                {
                    scene::Light newLight = state.light;
                    newLight.spotOuterDegrees = outer;
                    m_presenter.OnLightChanged(newLight);
                }
                ImGui::TextDisabled("Direction: object forward (+Z)");
            }
        }

        ImGui::End();
    }
}
