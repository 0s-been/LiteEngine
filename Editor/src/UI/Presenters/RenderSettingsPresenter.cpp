#include "Editor/UI/Presenters/RenderSettingsPresenter.h"

#include "Editor/Services/EditorCamera.h"
#include "Editor/Services/RenderSettingsStore.h"

#include "Core/Log.h"

namespace le::editor
{
    // 그림자 bias 슬라이더의 최댓값. 이보다 크면 그림자가 물체에서 떨어져 보이는 게 너무 커서 의미가 없다
    const float kMaxShadowBias = 0.01f;
    // CSM 그림자 거리 범위. 짧을수록 가까운 그림자가 선명하고, 길수록 먼 곳까지 그림자가 생긴다
    const float kMinShadowDistance = 10.0f;
    const float kMaxShadowDistance = 200.0f;
    // 시차 깊이 범위 (UV 단위). 너무 크면 홈 안쪽이 늘어나 보이고 층 사이 계단이 보인다
    const float kMaxParallaxScale = 0.1f;
    // 빛 높이 범위. 0에 가까우면 그림자가 끝없이 길어져서 섀도우맵 해상도가 부족해진다
    const float kMinLightPitch = 5.0f;
    const float kMaxLightPitch = 90.0f;
    // SSAO 범위. 반지름이 너무 크면 멀리 있는 물체까지 가림으로 세서 화면 전체가 어두워진다
    const float kMinSsaoRadius = 0.05f;
    const float kMaxSsaoRadius = 2.0f;
    const float kMinSsaoIntensity = 0.5f;
    const float kMaxSsaoIntensity = 4.0f;
    // 노출 범위 (EV). ±3이면 8배 어둡게 ~ 8배 밝게
    const float kMinExposure = -3.0f;
    const float kMaxExposure = 3.0f;
    // IBL 세기 범위. 0이면 간접광이 없어진다 (직접광만 보고 싶을 때)
    const float kMinIblIntensity = 0.0f;
    const float kMaxIblIntensity = 2.0f;

    // 화면에 보여 줄 DebugView 이름. 순서는 DebugView enum과 같다
    static const char* kDebugViewNames[] = { "Final", "Depth", "Shadow Map", "Normal", "SSAO" };
    static_assert(sizeof(kDebugViewNames) / sizeof(kDebugViewNames[0]) == static_cast<size_t>(renderer::DebugView::Count),
                  "DebugView를 추가하면 kDebugViewNames에도 이름을 추가해야 한다");

    static const char* kRenderPathNames[] = { "Forward", "Deferred", "Forward+" };
    static_assert(sizeof(kRenderPathNames) / sizeof(kRenderPathNames[0]) ==
                      static_cast<size_t>(renderer::RenderPath::Count),
                  "RenderPath를 추가하면 kRenderPathNames에도 이름을 추가해야 한다");

    RenderSettingsPresenter::RenderSettingsPresenter(RenderSettingsStore& store, EditorCamera& camera)
        : m_store(store)
        , m_camera(camera)
        , m_settings()
        , m_stats()
    {
        float farPlane = m_camera.GetFarPlane();
        m_store.Load(m_settings, farPlane);
        ClampLightAngles();
        ClampSsaoValues();
        ClampExposure();
        ClampIblIntensity();
        ClampShadowDistance();
        ClampParallaxScale();
        m_camera.SetFarPlane(farPlane);
    }

    const renderer::RenderSettings& RenderSettingsPresenter::GetSettings() const
    {
        return m_settings;
    }

    void RenderSettingsPresenter::SetStats(const renderer::RenderStats& stats)
    {
        m_stats = stats;
    }

    const renderer::RenderStats& RenderSettingsPresenter::GetStats() const
    {
        return m_stats;
    }

    int RenderSettingsPresenter::GetDebugViewCount() const
    {
        return static_cast<int>(renderer::DebugView::Count);
    }

    const char* RenderSettingsPresenter::GetDebugViewName(int index) const
    {
        if (index < 0 || index >= GetDebugViewCount())
        {
            return "";
        }
        return kDebugViewNames[index];
    }

    int RenderSettingsPresenter::GetRenderPathCount() const
    {
        return static_cast<int>(renderer::RenderPath::Count);
    }

    const char* RenderSettingsPresenter::GetRenderPathName(int index) const
    {
        if (index < 0 || index >= GetRenderPathCount())
        {
            return "";
        }
        return kRenderPathNames[index];
    }

    void RenderSettingsPresenter::OnRenderPathChanged(int index)
    {
        if (index < 0 || index >= GetRenderPathCount())
        {
            return;
        }
        m_settings.renderPath = static_cast<renderer::RenderPath>(index);
        SaveSettings();
    }

    void RenderSettingsPresenter::OnShowLightTilesChanged(bool enabled)
    {
        m_settings.showLightTiles = enabled;
        SaveSettings();
    }

    float RenderSettingsPresenter::GetFarPlane() const
    {
        return m_camera.GetFarPlane();
    }

    float RenderSettingsPresenter::GetMinFarPlane() const
    {
        return EditorCamera::GetMinFarPlane();
    }

    float RenderSettingsPresenter::GetMaxFarPlane() const
    {
        return EditorCamera::GetMaxFarPlane();
    }

    void RenderSettingsPresenter::OnFarPlaneChanged(float farPlane)
    {
        m_camera.SetFarPlane(farPlane);
    }

    void RenderSettingsPresenter::OnFarPlaneEditFinished()
    {
        SaveSettings();
    }

    void RenderSettingsPresenter::OnDebugViewChanged(int index)
    {
        if (index < 0 || index >= GetDebugViewCount())
        {
            return;
        }
        m_settings.debugView = static_cast<renderer::DebugView>(index);
        SaveSettings();
    }

    void RenderSettingsPresenter::OnFrustumCullingChanged(bool enabled)
    {
        m_settings.frustumCulling = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnInstancingChanged(bool enabled)
    {
        m_settings.instancing = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnGpuCullingChanged(bool enabled)
    {
        m_settings.gpuCulling = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnSkyboxChanged(bool enabled)
    {
        m_settings.skybox = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnIblChanged(bool enabled)
    {
        m_settings.ibl = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnIblIntensityChanged(float intensity)
    {
        m_settings.iblIntensity = intensity;
        ClampIblIntensity();
    }

    void RenderSettingsPresenter::OnIblEditFinished()
    {
        SaveSettings();
    }

    float RenderSettingsPresenter::GetMinIblIntensity() const
    {
        return kMinIblIntensity;
    }

    float RenderSettingsPresenter::GetMaxIblIntensity() const
    {
        return kMaxIblIntensity;
    }

    void RenderSettingsPresenter::ClampIblIntensity()
    {
        if (m_settings.iblIntensity < kMinIblIntensity)
        {
            m_settings.iblIntensity = kMinIblIntensity;
        }
        if (m_settings.iblIntensity > kMaxIblIntensity)
        {
            m_settings.iblIntensity = kMaxIblIntensity;
        }
    }

    void RenderSettingsPresenter::OnMsaaChanged(bool enabled)
    {
        m_settings.msaa = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnFxaaChanged(bool enabled)
    {
        m_settings.fxaa = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnToneMappingChanged(bool enabled)
    {
        m_settings.toneMapping = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnGammaCorrectionChanged(bool enabled)
    {
        m_settings.gammaCorrection = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnExposureChanged(float exposure)
    {
        m_settings.exposure = exposure;
        ClampExposure();
    }

    void RenderSettingsPresenter::OnExposureEditFinished()
    {
        SaveSettings();
    }

    float RenderSettingsPresenter::GetMinExposure() const
    {
        return kMinExposure;
    }

    float RenderSettingsPresenter::GetMaxExposure() const
    {
        return kMaxExposure;
    }

    void RenderSettingsPresenter::ClampExposure()
    {
        if (m_settings.exposure < kMinExposure)
        {
            m_settings.exposure = kMinExposure;
        }
        if (m_settings.exposure > kMaxExposure)
        {
            m_settings.exposure = kMaxExposure;
        }
    }

    void RenderSettingsPresenter::OnPbrChanged(bool enabled)
    {
        m_settings.pbr = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnNormalMappingChanged(bool enabled)
    {
        m_settings.normalMapping = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnSsaoChanged(bool enabled)
    {
        m_settings.ssao = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnSsaoRadiusChanged(float radius)
    {
        m_settings.ssaoRadius = radius;
        ClampSsaoValues();
    }

    void RenderSettingsPresenter::OnSsaoIntensityChanged(float intensity)
    {
        m_settings.ssaoIntensity = intensity;
        ClampSsaoValues();
    }

    void RenderSettingsPresenter::OnSsaoEditFinished()
    {
        SaveSettings();
    }

    float RenderSettingsPresenter::GetMinSsaoRadius() const
    {
        return kMinSsaoRadius;
    }

    float RenderSettingsPresenter::GetMaxSsaoRadius() const
    {
        return kMaxSsaoRadius;
    }

    float RenderSettingsPresenter::GetMinSsaoIntensity() const
    {
        return kMinSsaoIntensity;
    }

    float RenderSettingsPresenter::GetMaxSsaoIntensity() const
    {
        return kMaxSsaoIntensity;
    }

    void RenderSettingsPresenter::ClampSsaoValues()
    {
        if (m_settings.ssaoRadius < kMinSsaoRadius)
        {
            m_settings.ssaoRadius = kMinSsaoRadius;
        }
        if (m_settings.ssaoRadius > kMaxSsaoRadius)
        {
            m_settings.ssaoRadius = kMaxSsaoRadius;
        }
        if (m_settings.ssaoIntensity < kMinSsaoIntensity)
        {
            m_settings.ssaoIntensity = kMinSsaoIntensity;
        }
        if (m_settings.ssaoIntensity > kMaxSsaoIntensity)
        {
            m_settings.ssaoIntensity = kMaxSsaoIntensity;
        }
    }

    void RenderSettingsPresenter::OnLightYawChanged(float yawDegrees)
    {
        m_settings.lightYaw = yawDegrees;
        ClampLightAngles();
    }

    void RenderSettingsPresenter::OnLightPitchChanged(float pitchDegrees)
    {
        m_settings.lightPitch = pitchDegrees;
        ClampLightAngles();
    }

    void RenderSettingsPresenter::OnSunIntensityChanged(float intensity)
    {
        // 0 ~ 3 (슬라이더에 직접 숫자를 넣어도 이 범위로)
        if (intensity < 0.0f)
        {
            intensity = 0.0f;
        }
        if (intensity > 3.0f)
        {
            intensity = 3.0f;
        }
        m_settings.sunIntensity = intensity;
    }

    void RenderSettingsPresenter::OnLightEditFinished()
    {
        SaveSettings();
    }

    float RenderSettingsPresenter::GetMinLightPitch() const
    {
        return kMinLightPitch;
    }

    float RenderSettingsPresenter::GetMaxLightPitch() const
    {
        return kMaxLightPitch;
    }

    void RenderSettingsPresenter::ClampLightAngles()
    {
        // yaw는 0 ~ 360으로 감는다 (370도 = 10도)
        while (m_settings.lightYaw < 0.0f)
        {
            m_settings.lightYaw = m_settings.lightYaw + 360.0f;
        }
        while (m_settings.lightYaw > 360.0f)
        {
            m_settings.lightYaw = m_settings.lightYaw - 360.0f;
        }
        if (m_settings.lightPitch < kMinLightPitch)
        {
            m_settings.lightPitch = kMinLightPitch;
        }
        if (m_settings.lightPitch > kMaxLightPitch)
        {
            m_settings.lightPitch = kMaxLightPitch;
        }
    }

    void RenderSettingsPresenter::OnShadowsChanged(bool enabled)
    {
        m_settings.shadows = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnSoftShadowsChanged(bool enabled)
    {
        m_settings.softShadows = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnShadowBiasChanged(float bias)
    {
        // 슬라이더에 Ctrl+클릭으로 직접 쓴 값도 범위 안으로 자른다
        if (bias < 0.0f)
        {
            bias = 0.0f;
        }
        if (bias > kMaxShadowBias)
        {
            bias = kMaxShadowBias;
        }
        m_settings.shadowBias = bias;
    }

    void RenderSettingsPresenter::OnShadowBiasEditFinished()
    {
        SaveSettings();
    }

    float RenderSettingsPresenter::GetMaxShadowBias() const
    {
        return kMaxShadowBias;
    }

    void RenderSettingsPresenter::OnCascadedShadowsChanged(bool enabled)
    {
        m_settings.cascadedShadows = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnShowCascadesChanged(bool enabled)
    {
        m_settings.showCascades = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnShadowDistanceChanged(float distance)
    {
        m_settings.shadowDistance = distance;
        ClampShadowDistance();
    }

    void RenderSettingsPresenter::OnShadowDistanceEditFinished()
    {
        SaveSettings();
    }

    float RenderSettingsPresenter::GetMinShadowDistance() const
    {
        return kMinShadowDistance;
    }

    float RenderSettingsPresenter::GetMaxShadowDistance() const
    {
        return kMaxShadowDistance;
    }

    void RenderSettingsPresenter::ClampShadowDistance()
    {
        if (m_settings.shadowDistance < kMinShadowDistance)
        {
            m_settings.shadowDistance = kMinShadowDistance;
        }
        if (m_settings.shadowDistance > kMaxShadowDistance)
        {
            m_settings.shadowDistance = kMaxShadowDistance;
        }
    }

    void RenderSettingsPresenter::OnPointLightsChanged(bool enabled)
    {
        m_settings.pointLights = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnLightIconsChanged(bool enabled)
    {
        m_settings.lightIcons = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnAlphaBlendingChanged(bool enabled)
    {
        m_settings.alphaBlending = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnTintedGlassChanged(bool enabled)
    {
        m_settings.tintedGlass = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnParallaxChanged(bool enabled)
    {
        m_settings.parallax = enabled;
        SaveSettings();
    }

    void RenderSettingsPresenter::OnParallaxScaleChanged(float scale)
    {
        m_settings.parallaxScale = scale;
        ClampParallaxScale();
    }

    void RenderSettingsPresenter::OnParallaxScaleEditFinished()
    {
        SaveSettings();
    }

    float RenderSettingsPresenter::GetMaxParallaxScale() const
    {
        return kMaxParallaxScale;
    }

    void RenderSettingsPresenter::ClampParallaxScale()
    {
        if (m_settings.parallaxScale < 0.0f)
        {
            m_settings.parallaxScale = 0.0f;
        }
        if (m_settings.parallaxScale > kMaxParallaxScale)
        {
            m_settings.parallaxScale = kMaxParallaxScale;
        }
    }

    void RenderSettingsPresenter::OnResetClicked()
    {
        m_settings = renderer::RenderSettings();
        m_camera.SetFarPlane(EditorCamera::GetDefaultFarPlane());
        SaveSettings();
        core::Log::Info("렌더 설정을 기본값으로 되돌렸습니다");
    }

    void RenderSettingsPresenter::SaveSettings()
    {
        m_store.Save(m_settings, m_camera.GetFarPlane());
    }
}
