#pragma once

#include "DX12Common.h"

namespace le::renderer
{
    // ID3D12Resource와 그 리소스의 "현재 상태"를 같이 들고 있는다.
    // [설계] 상태 전환을 이 클래스의 Transition() 하나로만 하게 해서, 배리어를 빼먹거나 두 번 넣는 실수를 줄인다.
    //        (DX12에서 가장 자주 나는 Debug Layer 에러가 상태 불일치다)
    class GpuResource
    {
    public:
        GpuResource();

        // 이미 만든 리소스를 감싼다. 스왑체인 백버퍼처럼 우리가 직접 만들지 않은 리소스도 이걸로 넣는다.
        void Attach(ID3D12Resource* resource, D3D12_RESOURCE_STATES currentState);

        // 참조를 바로 놓는다. GPU가 쓰고 있을 수 있으면 먼저 DeferredReleaseQueue에 넣어야 한다.
        void Release();

        // 현재 상태와 다르면 배리어를 기록하고 상태를 바꾼다. 같으면 아무것도 하지 않는다.
        void Transition(ID3D12GraphicsCommandList* commandList, D3D12_RESOURCE_STATES newState);

        ID3D12Resource* Get() const;
        D3D12_RESOURCE_STATES GetState() const;
        bool IsValid() const;

    private:
        ComPtr<ID3D12Resource> m_resource;
        D3D12_RESOURCE_STATES m_state;
    };
}
