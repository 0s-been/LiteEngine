#pragma once

#include "Core/ObjectId.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace le::core
{
    // 이미 일어난 일의 종류.
    // [주의] "~해 줘" 같은 명령은 이벤트로 보내지 않는다. 명령은 직접 함수를 호출한다. (01_Architecture.md 4절)
    enum class EventType
    {
        ObjectCreated,    // 오브젝트가 생겼다 (objectId)
        ObjectDestroyed,  // 오브젝트가 실제로 지워졌다 (objectId: 지워지기 전의 ID)
        ObjectChanged,    // 오브젝트의 이름, 활성 여부처럼 목록에 보이는 값이 바뀌었다 (objectId)
        SelectionChanged, // 선택 목록이 바뀌었다 (objectId는 쓰지 않음)
    };

    struct Event
    {
        EventType type;
        ObjectId objectId;
    };

    using EventHandler = std::function<void(const Event&)>;

    // 관찰자(Observer) 패턴. 이벤트를 발행하면 그 종류를 구독한 함수들을 순서대로 부른다.
    // [설계] 발행하는 쪽(Scene, Selection)이 받는 쪽(Presenter들)을 몰라도 된다.
    //        받는 쪽이 늘어나도 발행하는 쪽 코드는 바뀌지 않는다.
    // [주의] 구독한 객체는 사라지기 전에 반드시 Unsubscribe 한다. EventBus는 구독자보다 오래 살아야 한다.
    class EventBus
    {
    public:
        EventBus();

        EventBus(const EventBus&) = delete;
        EventBus& operator=(const EventBus&) = delete;

        // 돌려준 번호는 Unsubscribe에 쓴다
        uint32_t Subscribe(EventType type, EventHandler handler);
        void Unsubscribe(uint32_t subscriptionId);

        void Publish(const Event& event);
        // objectId가 필요 없는 이벤트용
        void Publish(EventType type);

    private:
        struct Subscription
        {
            uint32_t id;
            EventType type;
            EventHandler handler;
        };

        std::vector<Subscription> m_subscriptions;
        uint32_t m_nextSubscriptionId;
    };
}
