#include "Editor/Services/Commands/CommandHistory.h"

#include "Core/Log.h"

namespace le::editor
{
    // 이보다 많아지면 가장 오래된 것부터 버린다
    const size_t kMaxHistoryCount = 100;

    CommandHistory::CommandHistory()
    {
    }

    void CommandHistory::Execute(std::unique_ptr<ICommand> command)
    {
        // 1. 실행
        command->Execute();

        // 2. Undo 스택에 넣고, 넘치면 가장 오래된 것을 버린다
        m_undoStack.push_back(std::move(command));
        if (m_undoStack.size() > kMaxHistoryCount)
        {
            m_undoStack.erase(m_undoStack.begin());
        }

        // 3. 새로운 일을 했으니 Redo는 버린다
        m_redoStack.clear();
    }

    void CommandHistory::Undo()
    {
        if (m_undoStack.empty())
        {
            return;
        }

        std::unique_ptr<ICommand> command = std::move(m_undoStack.back());
        m_undoStack.pop_back();

        command->Undo();
        core::Log::Info("Undo: %s", command->GetName());
        m_redoStack.push_back(std::move(command));
    }

    void CommandHistory::Redo()
    {
        if (m_redoStack.empty())
        {
            return;
        }

        std::unique_ptr<ICommand> command = std::move(m_redoStack.back());
        m_redoStack.pop_back();

        command->Execute();
        core::Log::Info("Redo: %s", command->GetName());
        m_undoStack.push_back(std::move(command));
    }

    bool CommandHistory::CanUndo() const
    {
        return !m_undoStack.empty();
    }

    bool CommandHistory::CanRedo() const
    {
        return !m_redoStack.empty();
    }

    const char* CommandHistory::GetUndoName() const
    {
        if (m_undoStack.empty())
        {
            return "";
        }
        return m_undoStack.back()->GetName();
    }

    const char* CommandHistory::GetRedoName() const
    {
        if (m_redoStack.empty())
        {
            return "";
        }
        return m_redoStack.back()->GetName();
    }

    void CommandHistory::Clear()
    {
        m_undoStack.clear();
        m_redoStack.clear();
    }
}
