#include "DescriptorAllocator.h"

#include "Core/Assert.h"
#include "Core/Log.h"

namespace le::renderer
{
    DescriptorAllocator::DescriptorAllocator()
        : m_cpuStart{ 0 }
        , m_gpuStart{ 0 }
        , m_descriptorSize(0)
        , m_capacity(0)
        , m_shaderVisible(false)
    {
    }

    bool DescriptorAllocator::Init(ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE type, uint32_t capacity,
                                   bool shaderVisible, const wchar_t* debugName)
    {
        // 1. 힙 생성
        D3D12_DESCRIPTOR_HEAP_DESC desc = {};
        desc.Type = type;
        desc.NumDescriptors = capacity;
        if (shaderVisible)
        {
            desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        }
        else
        {
            desc.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_NONE;
        }

        HRESULT hr = device->CreateDescriptorHeap(&desc, IID_PPV_ARGS(&m_heap));
        if (FAILED(hr))
        {
            core::Log::Error("디스크립터 힙 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        m_heap->SetName(debugName);

        // 2. 핸들 계산에 쓸 값 저장
        m_descriptorSize = device->GetDescriptorHandleIncrementSize(type);
        m_capacity = capacity;
        m_shaderVisible = shaderVisible;
        m_cpuStart = m_heap->GetCPUDescriptorHandleForHeapStart();
        if (shaderVisible)
        {
            // [주의] 셰이더에서 안 보이는 힙에 GPU 핸들을 물어보면 Debug Layer 에러가 난다
            m_gpuStart = m_heap->GetGPUDescriptorHandleForHeapStart();
        }

        // 3. 모든 슬롯을 빈 슬롯 목록에 넣는다
        //    뒤에서부터 넣어야 pop_back 했을 때 0번부터 나온다 (디버깅할 때 보기 편함)
        m_freeIndices.clear();
        for (uint32_t i = capacity; i > 0; --i)
        {
            m_freeIndices.push_back(i - 1);
        }

        return true;
    }

    bool DescriptorAllocator::Allocate(uint32_t& outIndex)
    {
        if (m_freeIndices.empty())
        {
            core::Log::Error("디스크립터 힙이 가득 찼습니다 (크기 %u)", m_capacity);
            return false;
        }

        outIndex = m_freeIndices.back();
        m_freeIndices.pop_back();
        return true;
    }

    void DescriptorAllocator::Free(uint32_t index)
    {
        LE_ASSERT(index < m_capacity, "범위를 벗어난 디스크립터 번호");
        m_freeIndices.push_back(index);
    }

    D3D12_CPU_DESCRIPTOR_HANDLE DescriptorAllocator::GetCpuHandle(uint32_t index) const
    {
        D3D12_CPU_DESCRIPTOR_HANDLE handle = m_cpuStart;
        handle.ptr += static_cast<SIZE_T>(index) * m_descriptorSize;
        return handle;
    }

    D3D12_GPU_DESCRIPTOR_HANDLE DescriptorAllocator::GetGpuHandle(uint32_t index) const
    {
        LE_ASSERT(m_shaderVisible, "셰이더에서 안 보이는 힙은 GPU 핸들이 없습니다");
        D3D12_GPU_DESCRIPTOR_HANDLE handle = m_gpuStart;
        handle.ptr += static_cast<UINT64>(index) * m_descriptorSize;
        return handle;
    }

    uint32_t DescriptorAllocator::GetIndexFromCpuHandle(D3D12_CPU_DESCRIPTOR_HANDLE handle) const
    {
        SIZE_T offset = handle.ptr - m_cpuStart.ptr;
        uint32_t index = static_cast<uint32_t>(offset / m_descriptorSize);
        return index;
    }

    ID3D12DescriptorHeap* DescriptorAllocator::GetHeap() const
    {
        return m_heap.Get();
    }
}
