#pragma once

#include "Core/Primitives.h"

#include <string>
#include <vector>

namespace le::editor
{
    class ObjectActions;
    class Selection;
    class Shortcuts;

    // 메인 메뉴에서 들어온 요청을 처리한다: File(New Scene, Exit), Edit(Delete), Create(도형, Empty).
    // [설계] 종료는 "화면"이 아니라 "앱의 동작"이라서 View가 직접 처리하지 않고 Presenter를 거친다.
    //        EditorApp은 매 프레임 IsExitRequested를 보고 루프를 끝낸다.
    // [설계] 오브젝트 생성 / 삭제는 ObjectActions에 맡긴다. Objects 패널 우클릭 메뉴와 같은 코드를 쓴다.
    // TODO(M6): Edit 메뉴에 Undo / Redo / Duplicate 추가
    class EditorShellPresenter
    {
    public:
        EditorShellPresenter(ObjectActions& actions, Selection& selection, const Shortcuts& shortcuts);

        EditorShellPresenter(const EditorShellPresenter&) = delete;
        EditorShellPresenter& operator=(const EditorShellPresenter&) = delete;

        // File
        void OnNewSceneClicked();
        void OnExitClicked();
        bool IsExitRequested() const;
        const std::string& GetNewSceneShortcutLabel() const;

        // Edit
        void OnDeleteClicked();
        bool CanDelete() const;
        const std::string& GetDeleteShortcutLabel() const;

        // Create: 메뉴 항목은 기본 도형 표를 그대로 읽는다 (도형이 늘면 메뉴도 저절로 는다)
        const std::vector<core::PrimitiveInfo>& GetCreatableTypes() const;
        void OnCreatePrimitiveClicked(core::PrimitiveType type);
        void OnCreateEmptyClicked();

    private:
        ObjectActions& m_actions;
        Selection& m_selection;
        const Shortcuts& m_shortcuts;
        bool m_exitRequested;
    };
}
