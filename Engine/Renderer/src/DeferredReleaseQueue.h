#pragma once

#include "DX12Common.h"

#include <vector>

namespace le::renderer
{
    class DescriptorAllocator;

    // GPU가 아직 쓰고 있을 수 있는 리소스와 SRV 슬롯을 바로 해제하지 않고 모아 둔다.
    // 펜스 값이 지나간(= GPU가 다 쓴) 항목만 Process에서 실제로 해제한다.
    // [설계] 프레임 2개가 동시에 돌기 때문에, "지금 안 쓰는 것 같은" 리소스도 바로 지우면 안 된다.
    class DeferredReleaseQueue
    {
    public:
        explicit DeferredReleaseQueue(DescriptorAllocator& srvAllocator);

        DeferredReleaseQueue(const DeferredReleaseQueue&) = delete;
        DeferredReleaseQueue& operator=(const DeferredReleaseQueue&) = delete;

        // fenceValue: 이 값이 완료되면 GPU가 더 이상 쓰지 않는다
        void ReleaseResource(IUnknown* resource, uint64_t fenceValue);
        void ReleaseSrv(uint32_t srvIndex, uint64_t fenceValue);

        // GPU가 completedFenceValue까지 끝냈을 때 호출한다
        void Process(uint64_t completedFenceValue);

        // 종료할 때 GPU를 기다린 뒤 전부 해제한다
        void ReleaseAll();

    private:
        struct PendingResource
        {
            ComPtr<IUnknown> resource;
            uint64_t fenceValue;
        };

        struct PendingSrv
        {
            uint32_t srvIndex;
            uint64_t fenceValue;
        };

        DescriptorAllocator& m_srvAllocator;
        std::vector<PendingResource> m_resources;
        std::vector<PendingSrv> m_srvs;
    };
}
