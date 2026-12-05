#include "Editor/UI/Views/ConsoleView.h"

#include "Editor/UI/Presenters/ConsolePresenter.h"

#include <imgui.h>

namespace le::editor
{
    const float kFilterInputWidth = 200.0f;

    // 레벨별 글자 색
    static ImVec4 GetLevelColor(core::LogLevel level)
    {
        switch (level)
        {
        case core::LogLevel::Warn:
            return ImVec4(1.0f, 0.85f, 0.3f, 1.0f);
        case core::LogLevel::Error:
            return ImVec4(1.0f, 0.4f, 0.4f, 1.0f);
        default:
            return ImVec4(0.85f, 0.85f, 0.85f, 1.0f);
        }
    }

    ConsoleView::ConsoleView(ConsolePresenter& presenter)
        : m_presenter(presenter)
        , m_filterBuffer{}
        , m_autoScroll(true)
    {
    }

    const char* ConsoleView::GetName() const
    {
        return "Console";
    }

    void ConsoleView::Draw(bool* open)
    {
        if (!ImGui::Begin(GetName(), open))
        {
            // 접혀 있거나 다른 탭 뒤에 있으면 내용은 그리지 않는다 (End는 항상 호출해야 함)
            ImGui::End();
            return;
        }

        // 1. 도구 줄: Clear, 레벨 체크박스, 자동 스크롤, 필터
        if (ImGui::Button("Clear"))
        {
            m_presenter.OnClearClicked();
        }

        ImGui::SameLine();
        bool showInfo = m_presenter.IsLevelShown(core::LogLevel::Info);
        if (ImGui::Checkbox("Info", &showInfo))
        {
            m_presenter.OnLevelToggled(core::LogLevel::Info, showInfo);
        }

        ImGui::SameLine();
        bool showWarn = m_presenter.IsLevelShown(core::LogLevel::Warn);
        if (ImGui::Checkbox("Warn", &showWarn))
        {
            m_presenter.OnLevelToggled(core::LogLevel::Warn, showWarn);
        }

        ImGui::SameLine();
        bool showError = m_presenter.IsLevelShown(core::LogLevel::Error);
        if (ImGui::Checkbox("Error", &showError))
        {
            m_presenter.OnLevelToggled(core::LogLevel::Error, showError);
        }

        ImGui::SameLine();
        ImGui::Checkbox("Auto-scroll", &m_autoScroll);

        ImGui::SameLine();
        ImGui::SetNextItemWidth(kFilterInputWidth);
        if (ImGui::InputTextWithHint("##Filter", "Filter", m_filterBuffer, sizeof(m_filterBuffer)))
        {
            m_presenter.OnFilterChanged(m_filterBuffer);
        }

        ImGui::Separator();

        // 2. 로그 목록 (스크롤되는 자식 영역)
        ImGui::BeginChild("ConsoleLines", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None, ImGuiWindowFlags_HorizontalScrollbar);

        const std::vector<ConsoleLine>& lines = m_presenter.GetVisibleLines();
        for (size_t i = 0; i < lines.size(); ++i)
        {
            const ConsoleLine& line = lines[i];
            // [주의] TextColored는 printf 형식이라 로그에 %가 있으면 깨진다. TextUnformatted를 쓴다
            ImGui::PushStyleColor(ImGuiCol_Text, GetLevelColor(line.level));
            ImGui::TextUnformatted(line.text.c_str());
            ImGui::PopStyleColor();
        }

        // 3. 자동 스크롤: 사용자가 맨 아래를 보고 있을 때만 따라 내려간다 (위로 올려서 읽는 중이면 그대로 둔다)
        if (m_autoScroll && ImGui::GetScrollY() >= ImGui::GetScrollMaxY())
        {
            ImGui::SetScrollHereY(1.0f);
        }

        ImGui::EndChild();
        ImGui::End();
    }
}
