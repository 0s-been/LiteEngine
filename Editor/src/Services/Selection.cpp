#include "Editor/Services/Selection.h"

#include "Core/EventBus.h"

namespace le::editor
{
    Selection::Selection(core::EventBus& events)
        : m_events(events)
        , m_destroyedSubscription(0)
    {
        m_destroyedSubscription = m_events.Subscribe(core::EventType::ObjectDestroyed,
            [this](const core::Event& event) { OnObjectDestroyed(event); });
    }

    Selection::~Selection()
    {
        m_events.Unsubscribe(m_destroyedSubscription);
    }

    void Selection::Select(core::ObjectId id)
    {
        // 이미 그 하나만 선택되어 있으면 바뀐 게 없다
        if (m_selected.size() == 1 && m_selected[0] == id)
        {
            return;
        }

        m_selected.clear();
        m_selected.push_back(id);
        NotifyChanged();
    }

    void Selection::Toggle(core::ObjectId id)
    {
        for (size_t i = 0; i < m_selected.size(); ++i)
        {
            if (m_selected[i] == id)
            {
                RemoveAt(i);
                NotifyChanged();
                return;
            }
        }

        m_selected.push_back(id);
        NotifyChanged();
    }

    void Selection::Clear()
    {
        if (m_selected.empty())
        {
            return;
        }

        m_selected.clear();
        NotifyChanged();
    }

    bool Selection::Contains(core::ObjectId id) const
    {
        for (size_t i = 0; i < m_selected.size(); ++i)
        {
            if (m_selected[i] == id)
            {
                return true;
            }
        }
        return false;
    }

    const std::vector<core::ObjectId>& Selection::GetSelected() const
    {
        return m_selected;
    }

    uint32_t Selection::GetCount() const
    {
        return static_cast<uint32_t>(m_selected.size());
    }

    void Selection::OnObjectDestroyed(const core::Event& event)
    {
        for (size_t i = 0; i < m_selected.size(); ++i)
        {
            if (m_selected[i] == event.objectId)
            {
                RemoveAt(i);
                NotifyChanged();
                return;
            }
        }
    }

    void Selection::RemoveAt(size_t index)
    {
        m_selected.erase(m_selected.begin() + index);
    }

    void Selection::NotifyChanged()
    {
        m_events.Publish(core::EventType::SelectionChanged);
    }
}
