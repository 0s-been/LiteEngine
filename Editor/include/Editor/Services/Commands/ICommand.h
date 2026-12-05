#pragma once

namespace le::editor
{
    // 되돌릴 수 있는 사용자 조작 하나 (Command 패턴).
    // [설계] 씬을 바꾸는 조작은 전부 Command로 만들고 CommandHistory로 실행한다.
    //        "한 일"과 "되돌리는 법"을 한 객체에 같이 담아 두면 Undo / Redo가 스택 두 개로 끝난다.
    // [주의] Redo는 Execute를 한 번 더 부른다. 그래서 Execute는 두 번째로 불려도 같은 결과가 나와야 한다.
    class ICommand
    {
    public:
        virtual ~ICommand() = default;

        virtual void Execute() = 0;
        virtual void Undo() = 0;

        // 메뉴에 "Undo Create Cube"처럼 보여 줄 이름
        virtual const char* GetName() const = 0;
    };
}
