#pragma once

#include "Editor/UI/Views/IPanel.h"

namespace le::editor
{
    class StatsPresenter;

    // Stats 패널. Presenter의 값을 글자로만 보여 준다 (사용자 조작 없음)
    class StatsView : public IPanel
    {
    public:
        explicit StatsView(StatsPresenter& presenter);

        const char* GetName() const override;
        void Draw(bool* open) override;

    private:
        StatsPresenter& m_presenter;
    };
}
