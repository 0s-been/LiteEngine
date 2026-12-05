#pragma once

#include "Core/ILogSink.h"
#include "Core/Log.h"

#include <string>
#include <vector>

namespace le::editor
{
    // Console 패널에 보여 줄 로그 한 줄 (ViewModel)
    struct ConsoleLine
    {
        core::LogLevel level;
        std::string text;
    };

    // 로그를 모아 두고, 레벨 / 글자 필터를 적용한 목록을 만든다.
    // [설계] ILogSink를 구현해서 Log에 등록된다. 로그를 모으고 거르는 일은 UI와 상관없는 로직이라서
    //        Presenter가 맡고, ConsoleView는 이 목록을 색 입혀서 그리기만 한다. (ImGui 없이 테스트할 수 있다)
    class ConsolePresenter : public core::ILogSink
    {
    public:
        ConsolePresenter();

        ConsolePresenter(const ConsolePresenter&) = delete;
        ConsolePresenter& operator=(const ConsolePresenter&) = delete;

        // ILogSink
        void OnLog(core::LogLevel level, const char* message) override;

        // View가 그릴 목록. 필터나 로그가 바뀌었을 때만 다시 만든다
        const std::vector<ConsoleLine>& GetVisibleLines();
        bool IsLevelShown(core::LogLevel level) const;

        // View에서 들어오는 사용자 조작
        void OnLevelToggled(core::LogLevel level, bool shown);
        void OnFilterChanged(const std::string& filterText);
        void OnClearClicked();

    private:
        bool PassesFilter(const ConsoleLine& line) const;
        void RebuildVisibleLines();

        std::vector<ConsoleLine> m_lines;        // 받은 로그 전부 (최대 개수까지)
        std::vector<ConsoleLine> m_visibleLines; // 필터를 통과한 것
        std::string m_filterText;
        bool m_showInfo;
        bool m_showWarn;
        bool m_showError;
        bool m_visibleLinesDirty;
    };
}
