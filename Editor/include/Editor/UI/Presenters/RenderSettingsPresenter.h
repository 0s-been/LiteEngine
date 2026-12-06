#pragma once

#include "Renderer/RenderSettings.h"

namespace le::editor
{
    class EditorCamera;
    class RenderSettingsStore;

    // Render Settings 패널: 그래픽스 기술 켜기 / 끄기, 디버그 화면 선택, 렌더 통계.
    // [설계] Editor는 IRenderer를 모른다(의존성 표). 설정은 App이 GetSettings()로 가져가 렌더러에 넘기고,
    //        통계는 App이 렌더러에서 받아 SetStats()로 넣어 준다. (씬 뷰 텍스처 ID와 같은 방식)
    // [주의] 렌더 설정은 씬 데이터가 아니라서 Undo 대상이 아니다. 바뀔 때마다 파일에 저장한다.
    class RenderSettingsPresenter
    {
    public:
        // 만들 때 저장된 설정을 읽고, 카메라 far도 적용한다
        RenderSettingsPresenter(RenderSettingsStore& store, EditorCamera& camera);

        RenderSettingsPresenter(const RenderSettingsPresenter&) = delete;
        RenderSettingsPresenter& operator=(const RenderSettingsPresenter&) = delete;

        // App이 쓰는 함수
        const renderer::RenderSettings& GetSettings() const;
        void SetStats(const renderer::RenderStats& stats);

        // View가 읽는 값
        const renderer::RenderStats& GetStats() const;
        int GetDebugViewCount() const;
        int GetRenderPathCount() const;
        const char* GetRenderPathName(int index) const;
        const char* GetDebugViewName(int index) const;
        float GetFarPlane() const;
        float GetMinFarPlane() const;
        float GetMaxFarPlane() const;

        // View에서 들어오는 사용자 조작
        void OnDebugViewChanged(int index);
        void OnRenderPathChanged(int index);
        void OnShowLightTilesChanged(bool enabled);
        void OnFrustumCullingChanged(bool enabled);
        void OnInstancingChanged(bool enabled);
        void OnGpuCullingChanged(bool enabled);
        void OnSkyboxChanged(bool enabled);
        void OnIblChanged(bool enabled);
        // IBL 세기 슬라이더. 드래그 중에는 값만 바꾸고 놓을 때 저장한다
        void OnIblIntensityChanged(float intensity);
        void OnIblEditFinished();
        float GetMinIblIntensity() const;
        float GetMaxIblIntensity() const;
        void OnMsaaChanged(bool enabled);
        void OnFxaaChanged(bool enabled);
        void OnToneMappingChanged(bool enabled);
        void OnGammaCorrectionChanged(bool enabled);
        // 노출 슬라이더. 드래그 중에는 값만 바꾸고 놓을 때 저장한다
        void OnExposureChanged(float exposure);
        void OnExposureEditFinished();
        float GetMinExposure() const;
        float GetMaxExposure() const;
        void OnSsaoChanged(bool enabled);
        void OnPbrChanged(bool enabled);
        void OnNormalMappingChanged(bool enabled);
        void OnParallaxChanged(bool enabled);
        void OnAlphaBlendingChanged(bool enabled);
        void OnPointLightsChanged(bool enabled);
        void OnLightIconsChanged(bool enabled);
        void OnTintedGlassChanged(bool enabled);
        // 시차 깊이 슬라이더. 드래그 중에는 값만 바꾸고 놓을 때 저장한다
        void OnParallaxScaleChanged(float scale);
        void OnParallaxScaleEditFinished();
        float GetMaxParallaxScale() const;
        // SSAO 슬라이더. 드래그 중에는 값만 바꾸고 놓을 때 저장한다
        void OnSsaoRadiusChanged(float radius);
        void OnSsaoIntensityChanged(float intensity);
        void OnSsaoEditFinished();
        float GetMinSsaoRadius() const;
        float GetMaxSsaoRadius() const;
        float GetMinSsaoIntensity() const;
        float GetMaxSsaoIntensity() const;
        // 빛 방향 슬라이더. 드래그 중에는 값만 바꾸고 놓을 때 저장한다
        void OnLightYawChanged(float yawDegrees);
        void OnLightPitchChanged(float pitchDegrees);
        void OnSunIntensityChanged(float intensity);
        void OnLightEditFinished();
        float GetMinLightPitch() const;
        float GetMaxLightPitch() const;
        void OnShadowsChanged(bool enabled);
        void OnSoftShadowsChanged(bool enabled);
        // Far 슬라이더와 같이, 드래그 중에는 값만 바꾸고 놓을 때 저장한다
        void OnShadowBiasChanged(float bias);
        void OnShadowBiasEditFinished();
        float GetMaxShadowBias() const;
        void OnCascadedShadowsChanged(bool enabled);
        void OnShowCascadesChanged(bool enabled);
        // 그림자 거리 슬라이더 (CSM). 드래그 중에는 값만 바꾸고 놓을 때 저장한다
        void OnShadowDistanceChanged(float distance);
        void OnShadowDistanceEditFinished();
        float GetMinShadowDistance() const;
        float GetMaxShadowDistance() const;
        // 슬라이더를 드래그하는 동안은 값만 바꾸고, 놓을 때(OnFarPlaneEditFinished) 저장한다 (매 프레임 파일 쓰기 방지)
        void OnFarPlaneChanged(float farPlane);
        void OnFarPlaneEditFinished();
        void OnResetClicked();

    private:
        void SaveSettings();
        // 파일에서 읽은 값처럼 범위 밖일 수 있는 값을 자른다
        void ClampLightAngles();
        void ClampSsaoValues();
        void ClampExposure();
        void ClampIblIntensity();
        void ClampShadowDistance();
        void ClampParallaxScale();

        RenderSettingsStore& m_store;
        EditorCamera& m_camera;
        renderer::RenderSettings m_settings;
        renderer::RenderStats m_stats;
    };
}
