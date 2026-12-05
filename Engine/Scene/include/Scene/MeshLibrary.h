#pragma once

#include "Core/Geometry.h"
#include "Core/Primitives.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace le::scene
{
    // MeshLibrary 안의 메시 번호.
    // [설계] 오브젝트는 메시 데이터를 직접 들지 않고 이 번호만 든다. 같은 도형 오브젝트가 100개여도
    //        메시 데이터(와 GPU 버퍼)는 하나만 있다.
    struct MeshId
    {
        static const uint32_t kInvalidValue = 0xFFFFFFFF;

        uint32_t value = kInvalidValue;

        bool IsValid() const
        {
            return value != kInvalidValue;
        }
    };

    // 메시 데이터를 모아 두는 저장소. 시작할 때 기본 도형을 한 번씩만 만든다.
    // 메시는 추가만 하고 지우지 않는다. (지금은 기본 도형뿐이라 지울 일이 없다)
    class MeshLibrary
    {
    public:
        MeshLibrary();

        MeshLibrary(const MeshLibrary&) = delete;
        MeshLibrary& operator=(const MeshLibrary&) = delete;

        // core::GetPrimitiveTable()의 도형을 전부 만들어 넣는다
        void CreatePrimitiveMeshes();

        MeshId AddMesh(const std::string& name, const core::MeshData& data);

        // 없는 번호면 nullptr
        const core::MeshData* GetMesh(MeshId id) const;
        const std::string* GetMeshName(MeshId id) const;
        // 메시 로컬 공간의 경계 상자. 없는 번호면 false
        bool GetMeshBounds(MeshId id, core::AABB& outBounds) const;
        uint32_t GetMeshCount() const;

        // 기본 도형의 번호. CreatePrimitiveMeshes 전이면 잘못된 번호(IsValid() == false)
        MeshId GetPrimitiveMesh(core::PrimitiveType type) const;

    private:
        struct Entry
        {
            std::string name;
            core::MeshData data;
            core::AABB bounds;   // 추가할 때 한 번만 계산한다 (픽킹, 포커스, 나중에 컬링에 쓴다)
        };

        std::vector<Entry> m_meshes;
        std::unordered_map<int, MeshId> m_primitiveMeshes; // key: PrimitiveType을 int로 바꾼 값
    };
}
