#pragma once

namespace le::editor
{
    // 메인 메뉴에서 들어온 앱 단위 요청을 처리한다. 지금은 종료 요청 하나뿐이다.
    // [설계] 종료는 "화면"이 아니라 "앱의 동작"이라서 View가 직접 처리하지 않고 Presenter를 거친다.
    //        EditorApp은 매 프레임 IsExitRequested를 보고 루프를 끝낸다.
    // TODO(M3): Create 메뉴, TODO(M6): Edit 메뉴(Undo / Redo / Duplicate / Delete)를 여기에 추가한다.
    class EditorShellPresenter
    {
    public:
        EditorShellPresenter();

        EditorShellPresenter(const EditorShellPresenter&) = delete;
        EditorShellPresenter& operator=(const EditorShellPresenter&) = delete;

        void OnExitClicked();
        bool IsExitRequested() const;

    private:
        bool m_exitRequested;
    };
}
