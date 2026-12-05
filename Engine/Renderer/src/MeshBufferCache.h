#pragma once

#include "DX12Common.h"
#include "GpuResource.h"

#include "Core/Geometry.h"
#include "Scene/MeshLibrary.h"

#include <memory>
#include <unordered_map>

namespace le::renderer
{
    class DX12Device;
    class DeferredReleaseQueue;

    // 메시 하나의 GPU 버퍼
    struct MeshGpuBuffers
    {
        GpuResource vertexBuffer;
        GpuResource indexBuffer;
        D3D12_VERTEX_BUFFER_VIEW vertexView;
        D3D12_INDEX_BUFFER_VIEW indexView;
        uint32_t indexCount;
    };

    // MeshId별 GPU 정점 / 인덱스 버퍼를 들고 있다. 처음 그릴 때 업로드하고, 그 다음부터는 재사용한다.
    // [설계] 키가 MeshId라서 같은 도형 오브젝트가 여러 개여도 GPU 버퍼는 도형당 하나다. (F2 완료 기준)
    class MeshBufferCache
    {
    public:
        MeshBufferCache(DX12Device& device, DeferredReleaseQueue& deferredRelease);

        MeshBufferCache(const MeshBufferCache&) = delete;
        MeshBufferCache& operator=(const MeshBufferCache&) = delete;

        // 캐시에 없으면 버퍼를 만들고 업로드 명령을 commandList에 기록한다. 실패하면 nullptr
        const MeshGpuBuffers* GetOrCreate(ID3D12GraphicsCommandList* commandList, scene::MeshId id,
                                          const core::MeshData& data);

        // [주의] GPU를 기다린(WaitIdle) 뒤에 호출한다
        void Shutdown();

    private:
        // DEFAULT 힙 버퍼를 만들고, 업로드 버퍼를 거쳐 data를 복사하는 명령을 기록한다
        bool CreateBuffer(ID3D12GraphicsCommandList* commandList, const void* data, uint64_t size,
                          const wchar_t* name, D3D12_RESOURCE_STATES finalState, GpuResource& outBuffer);

        DX12Device& m_device;
        DeferredReleaseQueue& m_deferredRelease;
        std::unordered_map<uint32_t, std::unique_ptr<MeshGpuBuffers>> m_buffers; // key: MeshId.value
    };
}
