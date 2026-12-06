#include "GpuTimer.h"

#include "DX12Device.h"

#include "Core/Log.h"

#include <d3dx12.h>

namespace le::renderer
{
    GpuTimer::GpuTimer(DX12Device& device)
        : m_device(device)
        , m_frequency(0)
    {
        for (uint32_t i = 0; i < kFrameCount; ++i)
        {
            m_markCount[i] = 0;
        }
    }

    bool GpuTimer::Init()
    {
        // 1. 타임스탬프 쿼리 힙: 프레임마다 kMaxGpuTimestamps칸
        D3D12_QUERY_HEAP_DESC heapDesc = {};
        heapDesc.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP;
        heapDesc.Count = kMaxGpuTimestamps * kFrameCount;
        HRESULT hr = m_device.GetDevice()->CreateQueryHeap(&heapDesc, IID_PPV_ARGS(&m_queryHeap));
        if (FAILED(hr))
        {
            core::Log::Error("타임스탬프 쿼리 힙 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        m_queryHeap->SetName(L"GpuTimerQueryHeap");

        // 2. 결과를 CPU가 읽을 버퍼 (readback 힙은 처음부터 COPY_DEST 상태여야 한다)
        CD3DX12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE_READBACK);
        CD3DX12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(sizeof(uint64_t) * kMaxGpuTimestamps * kFrameCount);
        ComPtr<ID3D12Resource> buffer;
        hr = m_device.GetDevice()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                           D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                           IID_PPV_ARGS(&buffer));
        if (FAILED(hr))
        {
            core::Log::Error("타임스탬프 버퍼 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        buffer->SetName(L"GpuTimerReadback");
        m_readback.Attach(buffer.Get(), D3D12_RESOURCE_STATE_COPY_DEST);

        // 3. 틱 → 초 변환에 쓰는 주파수 (명령을 실행하는 큐 기준)
        hr = m_device.GetQueue()->GetTimestampFrequency(&m_frequency);
        if (FAILED(hr) || m_frequency == 0)
        {
            core::Log::Error("타임스탬프 주파수를 얻지 못했습니다");
            return false;
        }
        return true;
    }

    void GpuTimer::Shutdown()
    {
        m_readback.Release();
        m_queryHeap.Reset();
    }

    void GpuTimer::Mark(ID3D12GraphicsCommandList* commandList, uint32_t frameIndex, uint32_t markIndex)
    {
        if (m_queryHeap == nullptr || markIndex >= kMaxGpuTimestamps)
        {
            return;
        }
        uint32_t queryIndex = frameIndex * kMaxGpuTimestamps + markIndex;
        commandList->EndQuery(m_queryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, queryIndex);
    }

    void GpuTimer::Resolve(ID3D12GraphicsCommandList* commandList, uint32_t frameIndex, uint32_t markCount)
    {
        if (m_queryHeap == nullptr || markCount == 0 || markCount > kMaxGpuTimestamps)
        {
            return;
        }
        uint32_t firstQuery = frameIndex * kMaxGpuTimestamps;
        uint64_t offset = sizeof(uint64_t) * firstQuery;
        commandList->ResolveQueryData(m_queryHeap.Get(), D3D12_QUERY_TYPE_TIMESTAMP, firstQuery, markCount,
                                      m_readback.Get(), offset);
        m_markCount[frameIndex] = markCount;
    }

    bool GpuTimer::ReadMilliseconds(uint32_t frameIndex, float* outMilliseconds, uint32_t intervalCount)
    {
        for (uint32_t i = 0; i < intervalCount; ++i)
        {
            outMilliseconds[i] = 0.0f;
        }

        // 1. 이번에 읽을 결과가 있는지. 읽고 나면 지워서 다음 Resolve 전에는 다시 읽지 않는다
        uint32_t markCount = m_markCount[frameIndex];
        m_markCount[frameIndex] = 0;
        if (markCount < 2 || !m_readback.IsValid())
        {
            return false;
        }

        // 2. 이 프레임 칸만 Map 한다
        uint32_t firstQuery = frameIndex * kMaxGpuTimestamps;
        D3D12_RANGE readRange;
        readRange.Begin = sizeof(uint64_t) * firstQuery;
        readRange.End = readRange.Begin + sizeof(uint64_t) * markCount;
        void* mapped = nullptr;
        HRESULT hr = m_readback.Get()->Map(0, &readRange, &mapped);
        if (FAILED(hr))
        {
            return false;
        }

        // 3. 이웃한 두 시각의 차이 → 밀리초
        const uint64_t* ticks = static_cast<const uint64_t*>(mapped) + firstQuery;
        for (uint32_t i = 0; i < intervalCount; ++i)
        {
            if (i + 1 >= markCount)
            {
                break;
            }
            // GPU가 시각을 거꾸로 돌려주는 경우는 없지만, 혹시 그러면 0으로 둔다
            if (ticks[i + 1] > ticks[i])
            {
                uint64_t difference = ticks[i + 1] - ticks[i];
                double milliseconds = static_cast<double>(difference) * 1000.0 / static_cast<double>(m_frequency);
                outMilliseconds[i] = static_cast<float>(milliseconds);
            }
        }

        // 4. CPU는 아무것도 쓰지 않았다
        D3D12_RANGE writtenRange;
        writtenRange.Begin = 0;
        writtenRange.End = 0;
        m_readback.Get()->Unmap(0, &writtenRange);
        return true;
    }
}
