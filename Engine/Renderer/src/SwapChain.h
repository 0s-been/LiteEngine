#pragma once

#include "DX12Common.h"
#include "GpuResource.h"

namespace le::renderer
{
    class DX12Device;
    class DescriptorAllocator;

    // 스왑체인과 백버퍼 2개, 백버퍼 RTV를 관리한다. 창 크기가 바뀌면 버퍼를 다시 만든다.
    class SwapChain
    {
    public:
        SwapChain(DX12Device& device, DescriptorAllocator& rtvAllocator);

        SwapChain(const SwapChain&) = delete;
        SwapChain& operator=(const SwapChain&) = delete;

        bool Init(HWND hwnd, uint32_t width, uint32_t height);
        void Shutdown();

        // [주의] 호출하기 전에 GPU가 백버퍼를 다 쓴 상태(WaitIdle)여야 한다
        bool Resize(uint32_t width, uint32_t height);

        HRESULT Present();

        uint32_t GetCurrentBackBufferIndex() const;
        GpuResource& GetBackBuffer(uint32_t index);
        D3D12_CPU_DESCRIPTOR_HANDLE GetRtv(uint32_t index) const;
        uint32_t GetWidth() const;
        uint32_t GetHeight() const;

    private:
        bool CreateBackBufferViews();

        DX12Device& m_device;
        DescriptorAllocator& m_rtvAllocator;
        ComPtr<IDXGISwapChain3> m_swapChain;
        GpuResource m_backBuffers[kFrameCount];
        uint32_t m_rtvIndices[kFrameCount];
        uint32_t m_width;
        uint32_t m_height;
    };
}
