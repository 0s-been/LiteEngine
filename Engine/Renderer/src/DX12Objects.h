#pragma once

#include "DX12Common.h"
#include "DeferredReleaseQueue.h"
#include "DescriptorAllocator.h"

#include <memory>

namespace le::renderer
{
    // DX12Renderer가 쓰는 DX12 객체를 모아 둔 구조체.
    // [설계] DX12Renderer.h(공개 헤더)에 d3d12.h를 넣지 않으려고, DX12 타입 멤버를 전부 여기로 옮겼다.
    //        DX12Renderer는 이 구조체를 unique_ptr 하나로만 들고 있다. (pimpl 방식)
    struct DX12Objects
    {
        ComPtr<IDXGIFactory4> factory;
        ComPtr<ID3D12Device> device;
        ComPtr<ID3D12InfoQueue> infoQueue; // Debug 빌드에서만 있다
        ComPtr<ID3D12CommandQueue> commandQueue;
        ComPtr<IDXGISwapChain3> swapChain;

        ComPtr<ID3D12CommandAllocator> commandAllocators[kFrameCount];
        ComPtr<ID3D12GraphicsCommandList> commandList;

        ComPtr<ID3D12Resource> backBuffers[kFrameCount];
        uint32_t backBufferRtvIndices[kFrameCount] = {};

        ComPtr<ID3D12Fence> fence;
        HANDLE fenceEvent = nullptr;

        DescriptorAllocator rtvAllocator;
        DescriptorAllocator srvAllocator; // 셰이더에서 보이는 힙. ImGui와 공유한다
        std::unique_ptr<DeferredReleaseQueue> deferredRelease;
    };
}
