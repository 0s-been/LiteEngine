#pragma once

#include "Scene/SceneObject.h"

#include "Core/Geometry.h"
#include "Core/ObjectId.h"

#include <cstdint>
#include <string>
#include <vector>

namespace le::core
{
    class EventBus;
}

namespace le::scene
{
    class MeshLibrary;

    // 레이캐스트 결과
    struct RaycastHit
    {
        core::ObjectId id;
        float t = 0.0f;       // 레이 위의 위치. 월드 레이 방향이 정규화되어 있으면 이게 곧 거리다
        core::Vec3 point;     // 월드 공간에서 맞은 점
    };

    // 오브젝트들을 담는 그릇. 만들기 / 지우기 / 찾기 / 순회를 한다.
    // [설계] 오브젝트는 칸(Slot) 배열에 들어 있고 밖에는 ObjectId만 나간다. 지워진 칸은 다음 생성 때 다시 쓴다.
    // [설계] 지우기는 바로 하지 않고 표시만 한다(DestroyObject). 프레임 끝의 FlushDestroyed에서 실제로 지운다.
    //        한 프레임 안에서 UI와 렌더러가 보고 있는 오브젝트가 중간에 사라지지 않게 하려는 것이다.
    class Scene
    {
    public:
        explicit Scene(core::EventBus& events);

        Scene(const Scene&) = delete;
        Scene& operator=(const Scene&) = delete;

        // initial을 복사해서 새 오브젝트를 만든다. ObjectCreated 발행
        core::ObjectId CreateObject(const SceneObject& initial);

        // 지웠던 오브젝트를 "같은 ID"로 되살린다 (Undo용). orderIndex는 목록에서 있던 자리
        // 그 칸을 다른 오브젝트가 쓰고 있으면 false. 아직 지울 표시만 된 상태면 표시를 취소한다
        bool RestoreObject(core::ObjectId id, const SceneObject& object, int orderIndex);

        // 목록(GetObjectIds)에서 몇 번째인지. 없으면 -1
        int GetOrderIndex(core::ObjectId id) const;

        // 지울 오브젝트로 표시만 한다. 없는 ID면 false
        bool DestroyObject(core::ObjectId id);
        // 모든 오브젝트를 지울 오브젝트로 표시한다 (File > New Scene)
        void DestroyAllObjects();
        // 표시된 오브젝트를 실제로 지운다. 지울 때마다 ObjectDestroyed 발행. 프레임마다 한 번 부른다
        void FlushDestroyed();

        // 없거나 이미 지워진 ID면 nullptr. 지울 표시만 된 오브젝트는 FlushDestroyed 전까지 찾을 수 있다
        // [주의] 이름이 GetObject가 아닌 이유: windows.h(wingdi.h)에 GetObject 매크로가 있어서 이름이 바뀌어 버린다
        SceneObject* FindObject(core::ObjectId id);
        const SceneObject* FindObject(core::ObjectId id) const;

        bool IsPendingDestroy(core::ObjectId id) const;

        // 이름은 Objects 목록에 보이는 값이라서 바꿀 때 ObjectChanged를 발행한다. 없는 ID면 false
        bool SetObjectName(core::ObjectId id, const std::string& name);
        // 활성 여부도 목록에 보이는 값(흐린 글씨)이라서 ObjectChanged를 발행한다
        bool SetObjectActive(core::ObjectId id, bool active);

        // 월드 레이에 맞는 가장 가까운 오브젝트를 찾는다. 하나도 안 맞으면 false
        // 비활성, 메시 없음, 안 보이기, 지울 표시가 된 오브젝트는 건너뛴다
        bool Raycast(const core::Ray& worldRay, const MeshLibrary& meshes, RaycastHit& outHit) const;

        // 오브젝트의 월드 경계 상자. 메시가 없으면 위치에 크기 0인 상자
        core::AABB GetWorldBounds(core::ObjectId id, const MeshLibrary& meshes) const;

        // 살아 있는 오브젝트 ID (만든 순서)
        const std::vector<core::ObjectId>& GetObjectIds() const;
        uint32_t GetObjectCount() const;

    private:
        struct Slot
        {
            SceneObject object;
            uint32_t generation = 0;
            bool alive = false;
            bool pendingDestroy = false;
        };

        Slot* FindSlot(core::ObjectId id);
        const Slot* FindSlot(core::ObjectId id) const;
        void RemoveFromOrder(core::ObjectId id);

        core::EventBus& m_events;
        std::vector<Slot> m_slots;
        std::vector<uint32_t> m_freeIndices;     // 비어 있는 칸 번호
        std::vector<core::ObjectId> m_order;     // 만든 순서 (Objects 목록 순서)
        std::vector<core::ObjectId> m_pendingDestroy;
    };
}
