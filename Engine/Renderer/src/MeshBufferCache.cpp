#include "MeshBufferCache.h"

#include "DX12Device.h"
#include "DeferredReleaseQueue.h"

#include "Core/Log.h"

#include <d3dx12.h>

#include <cstring>
#include <string>

namespace le::renderer
{
    MeshBufferCache::MeshBufferCache(DX12Device& device, DeferredReleaseQueue& deferredRelease)
        : m_device(device)
        , m_deferredRelease(deferredRelease)
    {
    }

    const MeshGpuBuffers* MeshBufferCache::GetOrCreate(ID3D12GraphicsCommandList* commandList, scene::MeshId id,
                                                       const core::MeshData& data)
    {
        // 1. 이미 있으면 그대로 쓴다
        std::unordered_map<uint32_t, std::unique_ptr<MeshGpuBuffers>>::iterator found = m_buffers.find(id.value);
        if (found != m_buffers.end())
        {
            return found->second.get();
        }

        // 2. 없으면 정점 / 인덱스 버퍼를 만든다
        std::unique_ptr<MeshGpuBuffers> buffers = std::make_unique<MeshGpuBuffers>();

        uint64_t vertexBytes = sizeof(core::Vertex) * data.vertices.size();
        uint64_t indexBytes = sizeof(uint32_t) * data.indices.size();
        std::wstring vertexName = L"VertexBuffer_Mesh" + std::to_wstring(id.value);
        std::wstring indexName = L"IndexBuffer_Mesh" + std::to_wstring(id.value);

        if (!CreateBuffer(commandList, data.vertices.data(), vertexBytes, vertexName.c_str(),
                          D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER, buffers->vertexBuffer))
        {
            return nullptr;
        }
        if (!CreateBuffer(commandList, data.indices.data(), indexBytes, indexName.c_str(),
                          D3D12_RESOURCE_STATE_INDEX_BUFFER, buffers->indexBuffer))
        {
            return nullptr;
        }

        // 3. 그릴 때 쓸 뷰
        buffers->vertexView.BufferLocation = buffers->vertexBuffer.Get()->GetGPUVirtualAddress();
        buffers->vertexView.SizeInBytes = static_cast<UINT>(vertexBytes);
        buffers->vertexView.StrideInBytes = sizeof(core::Vertex);

        buffers->indexView.BufferLocation = buffers->indexBuffer.Get()->GetGPUVirtualAddress();
        buffers->indexView.SizeInBytes = static_cast<UINT>(indexBytes);
        buffers->indexView.Format = DXGI_FORMAT_R32_UINT;

        buffers->indexCount = static_cast<uint32_t>(data.indices.size());

        core::Log::Info("메시 GPU 버퍼 생성: MeshId %u (정점 %zu개, 인덱스 %zu개)",
                        id.value, data.vertices.size(), data.indices.size());

        MeshGpuBuffers* result = buffers.get();
        m_buffers[id.value] = std::move(buffers);
        return result;
    }

    void MeshBufferCache::Shutdown()
    {
        m_buffers.clear();
    }

    bool MeshBufferCache::CreateBuffer(ID3D12GraphicsCommandList* commandList, const void* data, uint64_t size,
                                       const wchar_t* name, D3D12_RESOURCE_STATES finalState, GpuResource& outBuffer)
    {
        ID3D12Device* device = m_device.GetDevice();
        CD3DX12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(size);

        // 1. GPU 전용(DEFAULT) 버퍼. 그릴 때 빠르게 읽히지만 CPU가 직접 쓸 수 없다
        //    [주의] 버퍼는 만들 때 준 상태가 무시되고 COMMON으로 만들어진다. 그래서 COMMON으로 만들고 직접 전환한다
        CD3DX12_HEAP_PROPERTIES defaultHeap(D3D12_HEAP_TYPE_DEFAULT);
        ComPtr<ID3D12Resource> gpuBuffer;
        HRESULT hr = device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &desc,
                                                     D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(&gpuBuffer));
        if (FAILED(hr))
        {
            core::Log::Error("GPU 버퍼 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        gpuBuffer->SetName(name);
        outBuffer.Attach(gpuBuffer.Get(), D3D12_RESOURCE_STATE_COMMON);

        // 2. CPU가 쓸 수 있는 업로드 버퍼에 데이터를 복사한다
        CD3DX12_HEAP_PROPERTIES uploadHeap(D3D12_HEAP_TYPE_UPLOAD);
        ComPtr<ID3D12Resource> uploadBuffer;
        hr = device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &desc,
                                             D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&uploadBuffer));
        if (FAILED(hr))
        {
            core::Log::Error("업로드 버퍼 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        uploadBuffer->SetName(L"MeshUploadBuffer");

        void* mapped = nullptr;
        D3D12_RANGE readRange = { 0, 0 };
        LE_HR(uploadBuffer->Map(0, &readRange, &mapped));
        std::memcpy(mapped, data, static_cast<size_t>(size));
        uploadBuffer->Unmap(0, nullptr);

        // 3. 업로드 버퍼 → GPU 버퍼 복사 명령을 기록하고, 다 쓰면 그릴 때의 상태로 바꾼다
        outBuffer.Transition(commandList, D3D12_RESOURCE_STATE_COPY_DEST);
        commandList->CopyBufferRegion(outBuffer.Get(), 0, uploadBuffer.Get(), 0, size);
        outBuffer.Transition(commandList, finalState);

        // 4. 업로드 버퍼는 복사 명령이 GPU에서 끝난 뒤에 지운다
        uint64_t fenceValue = m_device.GetLastSignaledValue() + 1;
        m_deferredRelease.ReleaseResource(uploadBuffer.Get(), fenceValue);
        return true;
    }
}
