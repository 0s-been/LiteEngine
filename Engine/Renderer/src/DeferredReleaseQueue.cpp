#include "DeferredReleaseQueue.h"

#include "DescriptorAllocator.h"

namespace le::renderer
{
    DeferredReleaseQueue::DeferredReleaseQueue(DescriptorAllocator& srvAllocator)
        : m_srvAllocator(srvAllocator)
    {
    }

    void DeferredReleaseQueue::ReleaseResource(IUnknown* resource, uint64_t fenceValue)
    {
        if (resource == nullptr)
        {
            return;
        }

        // ComPtr에 담으면서 참조 카운트가 1 늘어난다. 호출한 쪽이 자기 참조를 놓아도 여기서 살아 있다.
        PendingResource pending;
        pending.resource = resource;
        pending.fenceValue = fenceValue;
        m_resources.push_back(pending);
    }

    void DeferredReleaseQueue::ReleaseSrv(uint32_t srvIndex, uint64_t fenceValue)
    {
        PendingSrv pending;
        pending.srvIndex = srvIndex;
        pending.fenceValue = fenceValue;
        m_srvs.push_back(pending);
    }

    void DeferredReleaseQueue::Process(uint64_t completedFenceValue)
    {
        // 1. 리소스: 끝난 것은 지우고, 남은 것만 새 목록에 모은다
        std::vector<PendingResource> remainingResources;
        for (size_t i = 0; i < m_resources.size(); ++i)
        {
            if (m_resources[i].fenceValue > completedFenceValue)
            {
                remainingResources.push_back(m_resources[i]);
            }
            // 끝난 항목은 새 목록에 넣지 않는다. 아래에서 목록을 바꿔 끼울 때 ComPtr가 해제된다
        }
        m_resources = remainingResources;

        // 2. SRV 슬롯: 끝난 것은 할당기에 돌려준다
        std::vector<PendingSrv> remainingSrvs;
        for (size_t i = 0; i < m_srvs.size(); ++i)
        {
            if (m_srvs[i].fenceValue > completedFenceValue)
            {
                remainingSrvs.push_back(m_srvs[i]);
            }
            else
            {
                m_srvAllocator.Free(m_srvs[i].srvIndex);
            }
        }
        m_srvs = remainingSrvs;
    }

    void DeferredReleaseQueue::ReleaseAll()
    {
        for (size_t i = 0; i < m_srvs.size(); ++i)
        {
            m_srvAllocator.Free(m_srvs[i].srvIndex);
        }
        m_srvs.clear();
        m_resources.clear();
    }
}
