#pragma once

#include "Editor/UI/Views/IPanel.h"

namespace le::editor
{
    class RenderSettingsPresenter;

    // Render Settings 패널. 기술별 체크박스, 디버그 화면 선택, 통계를 그린다
    class RenderSettingsView : public IPanel
    {
    public:
        explicit RenderSettingsView(RenderSettingsPresenter& presenter);

        const char* GetName() const override;
        void Draw(bool* open) override;

    private:
        RenderSettingsPresenter& m_presenter;
    };
}
