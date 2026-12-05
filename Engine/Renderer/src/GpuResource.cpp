#include "GpuResource.h"

#include "Core/Assert.h"

#include <d3dx12.h>

namespace le::renderer
{
    GpuResource::GpuResource()
        : m_state(D3D12_RESOURCE_STATE_COMMON)
    {
    }

    void GpuResource::Attach(ID3D12Resource* resource, D3D12_RESOURCE_STATES currentState)
    {
        m_resource = resource;
        m_state = currentState;
    }

    void GpuResource::Release()
    {
        m_resource.Reset();
        m_state = D3D12_RESOURCE_STATE_COMMON;
    }

    void GpuResource::Transition(ID3D12GraphicsCommandList* commandList, D3D12_RESOURCE_STATES newState)
    {
        LE_ASSERT(m_resource != nullptr, "비어 있는 리소스를 상태 전환하려고 했습니다");

        if (m_state == newState)
        {
            return;
        }

        CD3DX12_RESOURCE_BARRIER barrier = CD3DX12_RESOURCE_BARRIER::Transition(m_resource.Get(), m_state, newState);
        commandList->ResourceBarrier(1, &barrier);
        m_state = newState;
    }

    ID3D12Resource* GpuResource::Get() const
    {
        return m_resource.Get();
    }

    D3D12_RESOURCE_STATES GpuResource::GetState() const
    {
        return m_state;
    }

    bool GpuResource::IsValid() const
    {
        return m_resource != nullptr;
    }
}
