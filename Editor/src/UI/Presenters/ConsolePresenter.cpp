#include "Editor/UI/Presenters/ConsolePresenter.h"

namespace le::editor
{
    // 로그를 무한히 쌓으면 메모리와 그리기 시간이 계속 늘어나서 개수를 제한한다
    const size_t kMaxConsoleLines = 1000;

    ConsolePresenter::ConsolePresenter()
        : m_showInfo(true)
        , m_showWarn(true)
        , m_showError(true)
        , m_visibleLinesDirty(true)
    {
    }

    void ConsolePresenter::OnLog(core::LogLevel level, const char* message)
    {
        // [주의] 여기서는 m_visibleLines를 건드리지 않는다.
        //        View가 m_visibleLines를 돌면서 그리는 도중에 로그가 남을 수도 있기 때문이다.
        ConsoleLine line;
        line.level = level;
        line.text = message;
        m_lines.push_back(line);

        // 가장 오래된 로그부터 지운다
        if (m_lines.size() > kMaxConsoleLines)
        {
            m_lines.erase(m_lines.begin());
        }

        m_visibleLinesDirty = true;
    }

    const std::vector<ConsoleLine>& ConsolePresenter::GetVisibleLines()
    {
        if (m_visibleLinesDirty)
        {
            RebuildVisibleLines();
            m_visibleLinesDirty = false;
        }
        return m_visibleLines;
    }

    bool ConsolePresenter::IsLevelShown(core::LogLevel level) const
    {
        switch (level)
        {
        case core::LogLevel::Info:
            return m_showInfo;
        case core::LogLevel::Warn:
            return m_showWarn;
        case core::LogLevel::Error:
            return m_showError;
        }
        return true;
    }

    void ConsolePresenter::OnLevelToggled(core::LogLevel level, bool shown)
    {
        switch (level)
        {
        case core::LogLevel::Info:
            m_showInfo = shown;
            break;
        case core::LogLevel::Warn:
            m_showWarn = shown;
            break;
        case core::LogLevel::Error:
            m_showError = shown;
            break;
        }
        m_visibleLinesDirty = true;
    }

    void ConsolePresenter::OnFilterChanged(const std::string& filterText)
    {
        m_filterText = filterText;
        m_visibleLinesDirty = true;
    }

    void ConsolePresenter::OnClearClicked()
    {
        m_lines.clear();
        m_visibleLinesDirty = true;
    }

    bool ConsolePresenter::PassesFilter(const ConsoleLine& line) const
    {
        // 1. 레벨 필터
        if (!IsLevelShown(line.level))
        {
            return false;
        }

        // 2. 글자 필터 (비어 있으면 전부 통과, 대소문자 구분)
        if (m_filterText.empty())
        {
            return true;
        }
        size_t found = line.text.find(m_filterText);
        if (found == std::string::npos)
        {
            return false;
        }
        return true;
    }

    void ConsolePresenter::RebuildVisibleLines()
    {
        m_visibleLines.clear();
        for (size_t i = 0; i < m_lines.size(); ++i)
        {
            if (PassesFilter(m_lines[i]))
            {
                m_visibleLines.push_back(m_lines[i]);
            }
        }
    }
}
