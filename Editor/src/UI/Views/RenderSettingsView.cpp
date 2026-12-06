#include "Editor/UI/Views/RenderSettingsView.h"

#include "Editor/UI/Presenters/RenderSettingsPresenter.h"

#include <imgui.h>

namespace le::editor
{
    RenderSettingsView::RenderSettingsView(RenderSettingsPresenter& presenter)
        : m_presenter(presenter)
    {
    }

    const char* RenderSettingsView::GetName() const
    {
        return "Render Settings";
    }

    void RenderSettingsView::Draw(bool* open)
    {
        if (!ImGui::Begin(GetName(), open))
        {
            ImGui::End();
            return;
        }

        const renderer::RenderSettings& settings = m_presenter.GetSettings();

        // 1. 화면 표시
        ImGui::SeparatorText("View");
        int currentView = static_cast<int>(settings.debugView);
        if (ImGui::BeginCombo("Debug View", m_presenter.GetDebugViewName(currentView)))
        {
            for (int i = 0; i < m_presenter.GetDebugViewCount(); ++i)
            {
                bool isSelected = (i == currentView);
                if (ImGui::Selectable(m_presenter.GetDebugViewName(i), isSelected))
                {
                    m_presenter.OnDebugViewChanged(i);
                }
            }
            ImGui::EndCombo();
        }

        // 1-0. 렌더링 경로 (M18)
        int currentPath = static_cast<int>(settings.renderPath);
        if (ImGui::BeginCombo("Render Path", m_presenter.GetRenderPathName(currentPath)))
        {
            for (int i = 0; i < m_presenter.GetRenderPathCount(); ++i)
            {
                bool isSelected = (i == currentPath);
                if (ImGui::Selectable(m_presenter.GetRenderPathName(i), isSelected))
                {
                    m_presenter.OnRenderPathChanged(i);
                }
            }
            ImGui::EndCombo();
        }

        if (settings.renderPath == renderer::RenderPath::ForwardPlus)
        {
            bool showLightTiles = settings.showLightTiles;
            if (ImGui::Checkbox("Show Light Tiles", &showLightTiles))
            {
                m_presenter.OnShowLightTilesChanged(showLightTiles);
            }
        }

        // 1-1. 이미지: HDR 색을 화면 색으로 바꾸는 방법 (톤 매핑 패스)
        ImGui::SeparatorText("Image");
        bool toneMapping = settings.toneMapping;
        if (ImGui::Checkbox("Tone Mapping (ACES)", &toneMapping))
        {
            m_presenter.OnToneMappingChanged(toneMapping);
        }
        bool gammaCorrection = settings.gammaCorrection;
        if (ImGui::Checkbox("Gamma Correction (sRGB)", &gammaCorrection))
        {
            m_presenter.OnGammaCorrectionChanged(gammaCorrection);
        }
        float exposure = settings.exposure;
        if (ImGui::SliderFloat("Exposure", &exposure, m_presenter.GetMinExposure(), m_presenter.GetMaxExposure(),
                               "%+.1f EV"))
        {
            m_presenter.OnExposureChanged(exposure);
        }
        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            m_presenter.OnExposureEditFinished();
        }

        // 2. 카메라: 절두체 길이(far). 거리라서 가까운 쪽을 세밀하게 고를 수 있게 로그 눈금 슬라이더를 쓴다
        ImGui::SeparatorText("Camera");
        float farPlane = m_presenter.GetFarPlane();
        if (ImGui::SliderFloat("Far Plane", &farPlane, m_presenter.GetMinFarPlane(), m_presenter.GetMaxFarPlane(),
                               "%.1f", ImGuiSliderFlags_Logarithmic))
        {
            m_presenter.OnFarPlaneChanged(farPlane);
        }
        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            m_presenter.OnFarPlaneEditFinished();
        }

        // 3. 환경
        ImGui::SeparatorText("Environment");
        bool skybox = settings.skybox;
        if (ImGui::Checkbox("Skybox", &skybox))
        {
            m_presenter.OnSkyboxChanged(skybox);
        }
        bool ibl = settings.ibl;
        if (ImGui::Checkbox("IBL (Image Based Lighting)", &ibl))
        {
            m_presenter.OnIblChanged(ibl);
        }
        // IBL을 끄면 세기는 의미가 없어서 흐리게 막는다
        ImGui::BeginDisabled(!settings.ibl);
        float iblIntensity = settings.iblIntensity;
        if (ImGui::SliderFloat("IBL Intensity", &iblIntensity, m_presenter.GetMinIblIntensity(),
                               m_presenter.GetMaxIblIntensity(), "%.2f"))
        {
            m_presenter.OnIblIntensityChanged(iblIntensity);
        }
        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            m_presenter.OnIblEditFinished();
        }
        ImGui::EndDisabled();

        // 4. 안티에일리어싱
        ImGui::SeparatorText("Anti-Aliasing");
        bool msaa = settings.msaa;
        if (ImGui::Checkbox("MSAA 4x", &msaa))
        {
            m_presenter.OnMsaaChanged(msaa);
        }
        if (settings.renderPath == renderer::RenderPath::Deferred)
        {
            // G-Buffer는 픽셀마다 표면 하나만 저장해서 MSAA를 같이 쓸 수 없다
            ImGui::TextDisabled("(Deferred에서는 MSAA가 꺼집니다. FXAA를 쓰세요)");
        }
        bool fxaa = settings.fxaa;
        if (ImGui::Checkbox("FXAA", &fxaa))
        {
            m_presenter.OnFxaaChanged(fxaa);
        }

        // 5. SSAO
        ImGui::SeparatorText("SSAO");
        bool ssao = settings.ssao;
        if (ImGui::Checkbox("SSAO", &ssao))
        {
            m_presenter.OnSsaoChanged(ssao);
        }
        // SSAO를 끄면 아래 값은 의미가 없어서 흐리게 막는다 (SSAO 디버그 화면은 꺼져 있어도 볼 수 있다)
        ImGui::BeginDisabled(!settings.ssao);
        float ssaoRadius = settings.ssaoRadius;
        if (ImGui::SliderFloat("Radius", &ssaoRadius, m_presenter.GetMinSsaoRadius(), m_presenter.GetMaxSsaoRadius(),
                               "%.2f"))
        {
            m_presenter.OnSsaoRadiusChanged(ssaoRadius);
        }
        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            m_presenter.OnSsaoEditFinished();
        }
        float ssaoIntensity = settings.ssaoIntensity;
        if (ImGui::SliderFloat("Intensity", &ssaoIntensity, m_presenter.GetMinSsaoIntensity(),
                               m_presenter.GetMaxSsaoIntensity(), "%.2f"))
        {
            m_presenter.OnSsaoIntensityChanged(ssaoIntensity);
        }
        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            m_presenter.OnSsaoEditFinished();
        }
        ImGui::EndDisabled();

        // 6. 빛 방향 (그림자가 따라 움직이는지 보려고)
        ImGui::SeparatorText("Light");
        bool pbr = settings.pbr;
        if (ImGui::Checkbox("PBR (Cook-Torrance)", &pbr))
        {
            m_presenter.OnPbrChanged(pbr);
        }
        bool normalMapping = settings.normalMapping;
        if (ImGui::Checkbox("Normal Mapping", &normalMapping))
        {
            m_presenter.OnNormalMappingChanged(normalMapping);
        }
        bool parallax = settings.parallax;
        if (ImGui::Checkbox("Parallax Mapping", &parallax))
        {
            m_presenter.OnParallaxChanged(parallax);
        }
        ImGui::BeginDisabled(!settings.parallax);
        float parallaxScale = settings.parallaxScale;
        if (ImGui::SliderFloat("Height Scale", &parallaxScale, 0.0f, m_presenter.GetMaxParallaxScale(), "%.3f"))
        {
            m_presenter.OnParallaxScaleChanged(parallaxScale);
        }
        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            m_presenter.OnParallaxScaleEditFinished();
        }
        ImGui::EndDisabled();
        float lightYaw = settings.lightYaw;
        if (ImGui::SliderFloat("Yaw", &lightYaw, 0.0f, 360.0f, "%.0f deg"))
        {
            m_presenter.OnLightYawChanged(lightYaw);
        }
        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            m_presenter.OnLightEditFinished();
        }
        float lightPitch = settings.lightPitch;
        if (ImGui::SliderFloat("Pitch", &lightPitch, m_presenter.GetMinLightPitch(), m_presenter.GetMaxLightPitch(),
                               "%.0f deg"))
        {
            m_presenter.OnLightPitchChanged(lightPitch);
        }
        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            m_presenter.OnLightEditFinished();
        }
        float sunIntensity = settings.sunIntensity;
        if (ImGui::SliderFloat("Sun Intensity", &sunIntensity, 0.0f, 3.0f, "%.2f"))
        {
            m_presenter.OnSunIntensityChanged(sunIntensity);
        }
        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            m_presenter.OnLightEditFinished();
        }

        // 7. 그림자
        ImGui::SeparatorText("Shadows");
        bool shadows = settings.shadows;
        if (ImGui::Checkbox("Shadows", &shadows))
        {
            m_presenter.OnShadowsChanged(shadows);
        }
        // 그림자를 끄면 아래 항목은 의미가 없어서 흐리게 막는다
        ImGui::BeginDisabled(!settings.shadows);
        bool softShadows = settings.softShadows;
        if (ImGui::Checkbox("Soft Shadows (PCF 3x3)", &softShadows))
        {
            m_presenter.OnSoftShadowsChanged(softShadows);
        }
        float shadowBias = settings.shadowBias;
        if (ImGui::SliderFloat("Depth Bias", &shadowBias, 0.0f, m_presenter.GetMaxShadowBias(), "%.4f"))
        {
            m_presenter.OnShadowBiasChanged(shadowBias);
        }
        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            m_presenter.OnShadowBiasEditFinished();
        }
        bool cascadedShadows = settings.cascadedShadows;
        if (ImGui::Checkbox("Cascaded Shadows (CSM 3)", &cascadedShadows))
        {
            m_presenter.OnCascadedShadowsChanged(cascadedShadows);
        }
        // 그림자 거리와 구간 색칠은 CSM일 때만 의미가 있다
        ImGui::BeginDisabled(!settings.cascadedShadows);
        float shadowDistance = settings.shadowDistance;
        if (ImGui::SliderFloat("Shadow Distance", &shadowDistance, m_presenter.GetMinShadowDistance(),
                               m_presenter.GetMaxShadowDistance(), "%.0f"))
        {
            m_presenter.OnShadowDistanceChanged(shadowDistance);
        }
        if (ImGui::IsItemDeactivatedAfterEdit())
        {
            m_presenter.OnShadowDistanceEditFinished();
        }
        bool showCascades = settings.showCascades;
        if (ImGui::Checkbox("Show Cascades", &showCascades))
        {
            m_presenter.OnShowCascadesChanged(showCascades);
        }
        ImGui::EndDisabled();
        ImGui::EndDisabled();

        // 점광원 / 스포트 (M17)
        ImGui::SeparatorText("Local Lights");
        bool pointLights = settings.pointLights;
        if (ImGui::Checkbox("Point / Spot Lights", &pointLights))
        {
            m_presenter.OnPointLightsChanged(pointLights);
        }
        bool lightIcons = settings.lightIcons;
        if (ImGui::Checkbox("Light Icons", &lightIcons))
        {
            m_presenter.OnLightIconsChanged(lightIcons);
        }

        // 투명도
        ImGui::SeparatorText("Transparency");
        bool alphaBlending = settings.alphaBlending;
        if (ImGui::Checkbox("Alpha Blending (back to front)", &alphaBlending))
        {
            m_presenter.OnAlphaBlendingChanged(alphaBlending);
        }
        // 블렌딩 방식: 0 = Alpha(색을 섞음), 1 = Tinted Glass(뒤 색을 유리 색으로 거름)
        const char* blendModeNames[2] = { "Alpha", "Tinted Glass" };
        int blendMode = 0;
        if (settings.tintedGlass)
        {
            blendMode = 1;
        }
        if (ImGui::Combo("Blend Mode", &blendMode, blendModeNames, 2))
        {
            m_presenter.OnTintedGlassChanged(blendMode == 1);
        }

        // 8. 최적화 기술
        ImGui::SeparatorText("Optimization");
        bool frustumCulling = settings.frustumCulling;
        if (ImGui::Checkbox("Frustum Culling", &frustumCulling))
        {
            m_presenter.OnFrustumCullingChanged(frustumCulling);
        }
        bool instancing = settings.instancing;
        if (ImGui::Checkbox("GPU Instancing", &instancing))
        {
            m_presenter.OnInstancingChanged(instancing);
        }
        // GPU 컬링은 절두체 컬링을 GPU에서 하는 것이라 위 두 개가 켜져 있어야 동작한다
        bool gpuCulling = settings.gpuCulling;
        if (ImGui::Checkbox("GPU Culling (compute + ExecuteIndirect)", &gpuCulling))
        {
            m_presenter.OnGpuCullingChanged(gpuCulling);
        }
        if (settings.gpuCulling && (!settings.frustumCulling || !settings.instancing))
        {
            ImGui::TextDisabled("  needs Frustum Culling + GPU Instancing");
        }

        // 9. 통계 (지난 프레임 값)
        ImGui::SeparatorText("Stats");
        const renderer::RenderStats& stats = m_presenter.GetStats();
        ImGui::Text("Objects     %u (drawn %u / culled %u)", stats.totalObjects, stats.drawnObjects, stats.culledObjects);
        ImGui::Text("Draw calls  %u (instanced batches %u)", stats.drawCalls, stats.instanceBatches);
        ImGui::Text("Shadow pass %u draw calls", stats.shadowDrawCalls);
        ImGui::Text("Prepass     %u draw calls", stats.prepassDrawCalls);
        ImGui::Text("Transparent %u objects", stats.transparentObjects);
        ImGui::Text("Lights      %u point / spot", stats.lightCount);
        if (stats.gpuTimes)
        {
            // GPU가 실제로 명령을 실행한 시간 (타임스탬프, 2프레임 전 값). 렌더링 경로를 비교할 때 본다
            float total = stats.gpuShadowMs + stats.gpuPrepassMs + stats.gpuLightCullingMs + stats.gpuGBufferMs +
                          stats.gpuMainMs + stats.gpuPostMs;
            ImGui::Text("GPU time    %.2f ms", total);
            ImGui::Text("  Shadow %.2f  Prepass/SSAO %.2f", stats.gpuShadowMs, stats.gpuPrepassMs);
            ImGui::Text("  Light Culling %.2f  G-Buffer %.2f", stats.gpuLightCullingMs, stats.gpuGBufferMs);
            ImGui::Text("  Main %.2f  Post %.2f", stats.gpuMainMs, stats.gpuPostMs);
        }
        if (stats.gpuCulling)
        {
            // GPU가 고른 결과는 같은 버퍼를 쓰는 프레임이 다시 돌아왔을 때 읽어서, 2프레임 전 값이다
            ImGui::TextDisabled("GPU culling: drawn / culled are from 2 frames ago");
        }

        ImGui::Separator();
        if (ImGui::Button("Reset to Default"))
        {
            m_presenter.OnResetClicked();
        }

        ImGui::End();
    }
}
