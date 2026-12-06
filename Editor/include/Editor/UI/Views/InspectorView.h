#pragma once

#include "Editor/UI/Views/IPanel.h"

#include "Core/ObjectId.h"

namespace le::editor
{
    class InspectorPresenter;

    // Inspector 패널. 선택한 오브젝트 1개의 이름, 활성 여부, 트랜스폼, 색을 편집한다.
    // 여러 개를 선택하면 "N개 선택됨"만 보여 준다.
    class InspectorView : public IPanel
    {
    public:
        explicit InspectorView(InspectorPresenter& presenter);

        const char* GetName() const override;
        void Draw(bool* open) override;

    private:
        // 방금 그린 위젯을 잡았는지 / 놓았는지 Presenter에 알린다
        void ReportEditState();

        InspectorPresenter& m_presenter;

        // 이름 입력 칸의 글자. 입력 중에는 Presenter 값으로 덮어쓰지 않으려고 따로 들고 있다
        char m_nameBuffer[128];
        bool m_nameEditing;
        core::ObjectId m_nameBufferOwner; // 이 버퍼가 어느 오브젝트의 이름인지
        bool m_colorWasActive;            // 지난 프레임에 색 위젯(팝업 포함)을 잡고 있었는지
        bool m_lightColorWasActive;       // 빛 색 위젯도 같은 방식 (M17)
    };
}
