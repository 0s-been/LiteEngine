#pragma once

#include "Editor/Services/Commands/ICommand.h"

#include <memory>
#include <vector>

namespace le::editor
{
    // Undo / Redo 스택.
    // [설계] 새 Command를 실행하면 Redo 스택을 비운다. 되돌린 뒤 다른 일을 하면 "되돌렸던 미래"는 더 이상 이어지지 않기 때문이다.
    // [주의] 선택 변경은 Undo 대상이 아니다. (03_Features.md F3)
    class CommandHistory
    {
    public:
        CommandHistory();

        CommandHistory(const CommandHistory&) = delete;
        CommandHistory& operator=(const CommandHistory&) = delete;

        void Execute(std::unique_ptr<ICommand> command);
        void Undo();
        void Redo();

        bool CanUndo() const;
        bool CanRedo() const;
        // 다음에 되돌릴 / 다시 할 Command 이름. 없으면 빈 문자열
        const char* GetUndoName() const;
        const char* GetRedoName() const;

        // 새 씬처럼 되돌릴 수 없는 일을 한 뒤에 부른다
        void Clear();

    private:
        std::vector<std::unique_ptr<ICommand>> m_undoStack; // 뒤쪽이 가장 최근
        std::vector<std::unique_ptr<ICommand>> m_redoStack;
    };
}
