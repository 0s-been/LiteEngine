#pragma once

#include "DX12Common.h"

#include <vector>

namespace le::renderer
{
    // 디스크립터 힙 하나를 만들고, 그 안의 슬롯을 하나씩 빌려주고 돌려받는다.
    // RTV 힙(셰이더에서 안 보임)과 CBV_SRV_UAV 힙(셰이더에서 보임, ImGui와 공유) 둘 다 이 클래스로 만든다.
    // [설계] 빈 슬롯 번호를 vector에 모아 두는 단순한 방식이다. 슬롯이 수백 개 정도라 이걸로 충분하다.
    class DescriptorAllocator
    {
    public:
        DescriptorAllocator();

        DescriptorAllocator(const DescriptorAllocator&) = delete;
        DescriptorAllocator& operator=(const DescriptorAllocator&) = delete;

        bool Init(ID3D12Device* device, D3D12_DESCRIPTOR_HEAP_TYPE type, uint32_t capacity,
                  bool shaderVisible, const wchar_t* debugName);

        // 빈 슬롯이 없으면 false
        bool Allocate(uint32_t& outIndex);
        void Free(uint32_t index);

        D3D12_CPU_DESCRIPTOR_HANDLE GetCpuHandle(uint32_t index) const;
        D3D12_GPU_DESCRIPTOR_HANDLE GetGpuHandle(uint32_t index) const;

        // ImGui가 CPU 핸들로 슬롯을 돌려줄 때 번호를 다시 계산하는 데 쓴다
        uint32_t GetIndexFromCpuHandle(D3D12_CPU_DESCRIPTOR_HANDLE handle) const;

        ID3D12DescriptorHeap* GetHeap() const;

    private:
        ComPtr<ID3D12DescriptorHeap> m_heap;
        D3D12_CPU_DESCRIPTOR_HANDLE m_cpuStart;
        D3D12_GPU_DESCRIPTOR_HANDLE m_gpuStart;
        uint32_t m_descriptorSize;
        uint32_t m_capacity;
        bool m_shaderVisible;
        std::vector<uint32_t> m_freeIndices;
    };
}
