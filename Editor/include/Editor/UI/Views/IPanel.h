#pragma once

namespace le::editor
{
    // 도킹되는 패널 하나. EditorShellView가 목록으로 들고 있다가 열려 있는 것만 그린다.
    // [설계] 새 패널을 추가할 때 기존 코드는 EditorApp의 등록 한 줄만 바뀌게 하려고 인터페이스로 뺐다. (OCP)
    class IPanel
    {
    public:
        virtual ~IPanel() = default;

        // ImGui 창 이름. 도킹 레이아웃과 imgui.ini가 이 이름으로 창을 찾기 때문에 바꾸면 레이아웃이 초기화된다
        virtual const char* GetName() const = 0;

        // open: 창의 X 버튼을 누르면 false가 된다
        virtual void Draw(bool* open) = 0;
    };
}
