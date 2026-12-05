#pragma once

#include "Editor/UI/Views/IPanel.h"

namespace le::editor
{
    class ConsolePresenter;

    // Console 패널. Presenter가 만든 로그 목록을 레벨별 색으로 그리고, 사용자 조작을 Presenter에 전달한다.
    class ConsoleView : public IPanel
    {
    public:
        explicit ConsoleView(ConsolePresenter& presenter);

        const char* GetName() const override;
        void Draw(bool* open) override;

    private:
        ConsolePresenter& m_presenter;
        char m_filterBuffer[128];   // ImGui 입력창은 char 버퍼가 필요하다
        bool m_autoScroll;          // 화면 동작 옵션이라 View가 들고 있다
    };
}
