#include "Core/EventBus.h"

namespace le::core
{
    EventBus::EventBus()
        : m_nextSubscriptionId(1)
    {
    }

    uint32_t EventBus::Subscribe(EventType type, EventHandler handler)
    {
        Subscription subscription;
        subscription.id = m_nextSubscriptionId;
        subscription.type = type;
        subscription.handler = handler;
        m_subscriptions.push_back(subscription);

        m_nextSubscriptionId = m_nextSubscriptionId + 1;
        return subscription.id;
    }

    void EventBus::Unsubscribe(uint32_t subscriptionId)
    {
        for (size_t i = 0; i < m_subscriptions.size(); ++i)
        {
            if (m_subscriptions[i].id == subscriptionId)
            {
                m_subscriptions.erase(m_subscriptions.begin() + i);
                return;
            }
        }
    }

    void EventBus::Publish(const Event& event)
    {
        // 1. 부를 함수들을 먼저 따로 모은다
        //    [주의] 받는 함수 안에서 또 Subscribe / Publish를 하면 m_subscriptions가 바뀔 수 있다.
        //           (예: Selection이 ObjectDestroyed를 받고 SelectionChanged를 발행한다)
        //           그래서 원본 목록을 돌면서 바로 부르지 않는다.
        std::vector<EventHandler> handlers;
        for (size_t i = 0; i < m_subscriptions.size(); ++i)
        {
            if (m_subscriptions[i].type == event.type)
            {
                handlers.push_back(m_subscriptions[i].handler);
            }
        }

        // 2. 모은 순서대로 부른다
        for (size_t i = 0; i < handlers.size(); ++i)
        {
            handlers[i](event);
        }
    }

    void EventBus::Publish(EventType type)
    {
        Event event;
        event.type = type;
        event.objectId = ObjectId();
        Publish(event);
    }
}
