#pragma once

#include "Editor/UI/Views/IPanel.h"

#include "Core/ObjectId.h"

namespace le::editor
{
    class ObjectListPresenter;

    // Objects 패널. 오브젝트 목록, 클릭 / Ctrl+클릭 선택, 이름 바꾸기(F2는 Shortcuts에서, 더블클릭), 우클릭 메뉴.
    // [설계] "지금 어떤 줄의 이름을 고치는 중인지"와 입력 칸의 글자는 화면에만 필요한 상태라서 View가 들고 있다.
    //        이름이 확정되면 그때 Presenter에 넘긴다.
    class ObjectListView : public IPanel
    {
    public:
        explicit ObjectListView(ObjectListPresenter& presenter);

        const char* GetName() const override;
        void Draw(bool* open) override;

    private:
        void DrawContextMenu();
        void BeginRename(core::ObjectId id, const char* currentName);

        ObjectListPresenter& m_presenter;

        // 이름 바꾸기 중인 오브젝트 (없으면 IsValid() == false)
        core::ObjectId m_renamingId;
        char m_renameBuffer[128];
        bool m_focusRenameInput;
    };
}
