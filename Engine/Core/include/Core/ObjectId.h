#pragma once

#include <cstdint>

namespace le::core
{
    // 씬 오브젝트를 가리키는 번호. 포인터 대신 이 값을 들고 다닌다.
    // [설계] index는 Scene 안의 칸 번호, generation은 그 칸이 몇 번째로 쓰이는지다.
    //        오브젝트가 지워지면 그 칸의 generation이 1 올라가서, 예전 ID로 조회하면 "없음"이 나온다.
    //        (지워진 칸을 새 오브젝트가 다시 써도 예전 ID와 헷갈리지 않는다)
    // [주의] 원래 Scene 모듈에 두려고 했는데, Core의 EventBus가 이벤트에 오브젝트 ID를 실어야 해서 Core에 두었다.
    struct ObjectId
    {
        static const uint32_t kInvalidIndex = 0xFFFFFFFF;

        uint32_t index = kInvalidIndex;
        uint32_t generation = 0;

        bool IsValid() const
        {
            return index != kInvalidIndex;
        }
    };

    inline bool operator==(const ObjectId& a, const ObjectId& b)
    {
        return a.index == b.index && a.generation == b.generation;
    }

    inline bool operator!=(const ObjectId& a, const ObjectId& b)
    {
        return !(a == b);
    }
}
