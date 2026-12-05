#include "Scene/MeshLibrary.h"

#include "Core/Log.h"

namespace le::scene
{
    MeshLibrary::MeshLibrary()
    {
    }

    void MeshLibrary::CreatePrimitiveMeshes()
    {
        const std::vector<core::PrimitiveInfo>& table = core::GetPrimitiveTable();
        for (size_t i = 0; i < table.size(); ++i)
        {
            const core::PrimitiveInfo& info = table[i];

            // 이미 만든 도형이면 다시 만들지 않는다
            int key = static_cast<int>(info.type);
            if (m_primitiveMeshes.find(key) != m_primitiveMeshes.end())
            {
                continue;
            }

            core::MeshData data = info.create();
            MeshId id = AddMesh(info.name, data);
            m_primitiveMeshes[key] = id;

            core::Log::Info("기본 도형 생성: %s (정점 %zu개, 인덱스 %zu개)",
                            info.name, data.vertices.size(), data.indices.size());
        }
    }

    MeshId MeshLibrary::AddMesh(const std::string& name, const core::MeshData& data)
    {
        Entry entry;
        entry.name = name;
        entry.data = data;
        entry.bounds = core::ComputeBounds(data);
        m_meshes.push_back(entry);

        MeshId id;
        id.value = static_cast<uint32_t>(m_meshes.size() - 1);
        return id;
    }

    const core::MeshData* MeshLibrary::GetMesh(MeshId id) const
    {
        if (!id.IsValid() || id.value >= m_meshes.size())
        {
            return nullptr;
        }
        return &m_meshes[id.value].data;
    }

    const std::string* MeshLibrary::GetMeshName(MeshId id) const
    {
        if (!id.IsValid() || id.value >= m_meshes.size())
        {
            return nullptr;
        }
        return &m_meshes[id.value].name;
    }

    bool MeshLibrary::GetMeshBounds(MeshId id, core::AABB& outBounds) const
    {
        if (!id.IsValid() || id.value >= m_meshes.size())
        {
            return false;
        }
        outBounds = m_meshes[id.value].bounds;
        return true;
    }

    uint32_t MeshLibrary::GetMeshCount() const
    {
        return static_cast<uint32_t>(m_meshes.size());
    }

    MeshId MeshLibrary::GetPrimitiveMesh(core::PrimitiveType type) const
    {
        int key = static_cast<int>(type);
        std::unordered_map<int, MeshId>::const_iterator found = m_primitiveMeshes.find(key);
        if (found == m_primitiveMeshes.end())
        {
            return MeshId();
        }
        return found->second;
    }
}
