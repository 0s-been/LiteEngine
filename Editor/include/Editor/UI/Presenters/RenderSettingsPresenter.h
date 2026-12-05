#pragma once

#include "Renderer/RenderSettings.h"

namespace le::editor
{
    class RenderSettingsStore;

    // Render Settings 패널: 그래픽스 기술 켜기 / 끄기, 디버그 화면 선택, 렌더 통계.
    // [설계] Editor는 IRenderer를 모른다(의존성 표). 설정은 App이 GetSettings()로 가져가 렌더러에 넘기고,
    //        통계는 App이 렌더러에서 받아 SetStats()로 넣어 준다. (씬 뷰 텍스처 ID와 같은 방식)
    // [주의] 렌더 설정은 씬 데이터가 아니라서 Undo 대상이 아니다. 바뀔 때마다 파일에 저장한다.
    class RenderSettingsPresenter
    {
    public:
        // 만들 때 저장된 설정을 읽는다
        explicit RenderSettingsPresenter(RenderSettingsStore& store);

        RenderSettingsPresenter(const RenderSettingsPresenter&) = delete;
        RenderSettingsPresenter& operator=(const RenderSettingsPresenter&) = delete;

        // App이 쓰는 함수
        const renderer::RenderSettings& GetSettings() const;
        void SetStats(const renderer::RenderStats& stats);

        // View가 읽는 값
        const renderer::RenderStats& GetStats() const;
        int GetDebugViewCount() const;
        const char* GetDebugViewName(int index) const;

        // View에서 들어오는 사용자 조작
        void OnDebugViewChanged(int index);
        void OnFrustumCullingChanged(bool enabled);
        void OnInstancingChanged(bool enabled);
        void OnResetClicked();

    private:
        void SaveSettings();

        RenderSettingsStore& m_store;
        renderer::RenderSettings m_settings;
        renderer::RenderStats m_stats;
    };
}
