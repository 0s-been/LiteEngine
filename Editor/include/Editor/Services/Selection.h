#pragma once

#include "Core/ObjectId.h"

#include <cstdint>
#include <vector>

namespace le::core
{
    struct Event;
    class EventBus;
}

namespace le::editor
{
    // 선택된 오브젝트 목록 (Model).
    // [설계] 선택이 바뀌면 SelectionChanged를 발행한다. Objects / Inspector가 각자 이걸 보고 다시 그린다.
    //        오브젝트가 실제로 지워지면(ObjectDestroyed) 그 ID를 목록에서 뺀다. 그래서 지워진 ID가 선택에 남지 않는다.
    // [주의] 선택 변경은 Undo 대상이 아니다. (03_Features.md F3)
    class Selection
    {
    public:
        explicit Selection(core::EventBus& events);
        ~Selection();

        Selection(const Selection&) = delete;
        Selection& operator=(const Selection&) = delete;

        // id 하나만 선택한다
        void Select(core::ObjectId id);
        // 선택되어 있으면 빼고, 아니면 추가한다 (Ctrl+클릭)
        void Toggle(core::ObjectId id);
        void Clear();

        bool Contains(core::ObjectId id) const;
        const std::vector<core::ObjectId>& GetSelected() const;
        uint32_t GetCount() const;

    private:
        void OnObjectDestroyed(const core::Event& event);
        void RemoveAt(size_t index);
        void NotifyChanged();

        core::EventBus& m_events;
        uint32_t m_destroyedSubscription;
        std::vector<core::ObjectId> m_selected;
    };
}
