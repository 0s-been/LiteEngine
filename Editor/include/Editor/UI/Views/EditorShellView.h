#pragma once

#include "Editor/UI/Views/IPanel.h"

#include <memory>
#include <vector>

namespace le::editor
{
    class EditorShellPresenter;

    // 에디터 화면의 틀: 메인 메뉴, 창 전체를 덮는 DockSpace, 등록된 패널들.
    // 처음 실행할 때(imgui.ini에 레이아웃이 없을 때)와 "Reset Layout"을 눌렀을 때 기본 배치를 만든다.
    // [설계] 패널 보이기 / 숨기기와 레이아웃은 씬 데이터와 상관없는 순수한 화면 상태라서 View가 직접 관리한다.
    class EditorShellView
    {
    public:
        explicit EditorShellView(EditorShellPresenter& presenter);

        EditorShellView(const EditorShellView&) = delete;
        EditorShellView& operator=(const EditorShellView&) = delete;

        void AddPanel(std::unique_ptr<IPanel> panel);
        void Draw();

    private:
        struct PanelSlot
        {
            std::unique_ptr<IPanel> panel;
            bool open;
        };

        void DrawMainMenu();
        void BuildDefaultLayout(unsigned int dockSpaceId); // ImGuiID = unsigned int (헤더에 imgui.h를 넣지 않으려고)

        EditorShellPresenter& m_presenter;
        std::vector<PanelSlot> m_panels;
        bool m_resetLayoutRequested;
    };
}
