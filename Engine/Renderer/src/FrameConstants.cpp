#include "FrameConstants.h"

#include "DX12Device.h"

#include "Core/Log.h"

#include <d3dx12.h>

#include <cstring>

namespace le::renderer
{
    // 상수 버퍼 뷰의 주소와 크기는 256바이트 단위여야 한다 (D3D12 규칙)
    const uint32_t kConstantBufferAlignment = 256;

    static uint32_t AlignUp(uint32_t size, uint32_t alignment)
    {
        return (size + alignment - 1) / alignment * alignment;
    }

    FrameConstants::FrameConstants(DX12Device& device)
        : m_device(device)
        , m_mappedData(nullptr)
        , m_bytesPerFrame(0)
        , m_frameStart(0)
        , m_usedBytes(0)
    {
    }

    FrameConstants::~FrameConstants()
    {
        Shutdown();
    }

    bool FrameConstants::Init(uint32_t bytesPerFrame)
    {
        m_bytesPerFrame = AlignUp(bytesPerFrame, kConstantBufferAlignment);
        uint64_t totalSize = static_cast<uint64_t>(m_bytesPerFrame) * kFrameCount;

        // 1. 업로드 힙에 버퍼 하나 (프레임 수만큼의 크기)
        CD3DX12_HEAP_PROPERTIES uploadHeap(D3D12_HEAP_TYPE_UPLOAD);
        CD3DX12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(totalSize);
        HRESULT hr = m_device.GetDevice()->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &desc,
                                                                   D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
                                                                   IID_PPV_ARGS(&m_buffer));
        if (FAILED(hr))
        {
            core::Log::Error("상수 업로드 버퍼 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        m_buffer->SetName(L"FrameConstants");

        // 2. 계속 Map 해 둔다. CPU가 이 버퍼를 읽을 일은 없어서 읽기 범위는 비워 둔다
        D3D12_RANGE readRange = { 0, 0 };
        void* mapped = nullptr;
        LE_HR(m_buffer->Map(0, &readRange, &mapped));
        m_mappedData = static_cast<uint8_t*>(mapped);
        return true;
    }

    void FrameConstants::Shutdown()
    {
        if (m_buffer != nullptr && m_mappedData != nullptr)
        {
            m_buffer->Unmap(0, nullptr);
            m_mappedData = nullptr;
        }
        m_buffer.Reset();
    }

    void FrameConstants::BeginFrame(uint32_t frameIndex)
    {
        m_frameStart = frameIndex * m_bytesPerFrame;
        m_usedBytes = 0;
    }

    uint64_t FrameConstants::Push(const void* data, uint32_t size)
    {
        uint32_t alignedSize = AlignUp(size, kConstantBufferAlignment);
        if (m_usedBytes + alignedSize > m_bytesPerFrame)
        {
            core::Log::Error("이번 프레임의 상수 버퍼 공간이 모자랍니다 (%u 바이트)", m_bytesPerFrame);
            return 0;
        }

        uint32_t offset = m_frameStart + m_usedBytes;
        std::memcpy(m_mappedData + offset, data, size);
        m_usedBytes += alignedSize;

        return m_buffer->GetGPUVirtualAddress() + offset;
    }
}
