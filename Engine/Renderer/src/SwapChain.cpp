#include "SwapChain.h"

#include "DX12Device.h"
#include "DescriptorAllocator.h"

#include "Core/Log.h"

namespace le::renderer
{
    SwapChain::SwapChain(DX12Device& device, DescriptorAllocator& rtvAllocator)
        : m_device(device)
        , m_rtvAllocator(rtvAllocator)
        , m_rtvIndices{ 0, 0 }
        , m_width(0)
        , m_height(0)
    {
    }

    bool SwapChain::Init(HWND hwnd, uint32_t width, uint32_t height)
    {
        // 1. 스왑체인 생성
        DXGI_SWAP_CHAIN_DESC1 desc = {};
        desc.Width = width;
        desc.Height = height;
        desc.Format = kBackBufferFormat;
        desc.SampleDesc.Count = 1;
        desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount = kFrameCount;
        desc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

        ComPtr<IDXGISwapChain1> swapChain1;
        HRESULT hr = m_device.GetFactory()->CreateSwapChainForHwnd(m_device.GetQueue(), hwnd, &desc,
                                                                   nullptr, nullptr, &swapChain1);
        if (FAILED(hr))
        {
            core::Log::Error("스왑체인 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        // 현재 백버퍼 번호(GetCurrentBackBufferIndex)를 쓰려면 IDXGISwapChain3가 필요하다
        LE_HR(swapChain1.As(&m_swapChain));
        // Alt+Enter 전체 화면 전환은 쓰지 않는다
        m_device.GetFactory()->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);

        m_width = width;
        m_height = height;

        // 2. 백버퍼 RTV 번호는 한 번 받아 두고 리사이즈할 때 다시 쓴다
        for (uint32_t i = 0; i < kFrameCount; ++i)
        {
            if (!m_rtvAllocator.Allocate(m_rtvIndices[i]))
            {
                return false;
            }
        }

        return CreateBackBufferViews();
    }

    void SwapChain::Shutdown()
    {
        for (uint32_t i = 0; i < kFrameCount; ++i)
        {
            m_backBuffers[i].Release();
        }
        m_swapChain.Reset();
    }

    bool SwapChain::Resize(uint32_t width, uint32_t height)
    {
        // 1. 백버퍼 참조를 모두 놓아야 ResizeBuffers를 할 수 있다
        for (uint32_t i = 0; i < kFrameCount; ++i)
        {
            m_backBuffers[i].Release();
        }

        // 2. 크기 변경 후 RTV 다시 만들기
        LE_HR(m_swapChain->ResizeBuffers(kFrameCount, width, height, kBackBufferFormat, 0));
        m_width = width;
        m_height = height;
        return CreateBackBufferViews();
    }

    HRESULT SwapChain::Present()
    {
        // 수직 동기화 켬
        return m_swapChain->Present(1, 0);
    }

    uint32_t SwapChain::GetCurrentBackBufferIndex() const
    {
        return m_swapChain->GetCurrentBackBufferIndex();
    }

    GpuResource& SwapChain::GetBackBuffer(uint32_t index)
    {
        return m_backBuffers[index];
    }

    D3D12_CPU_DESCRIPTOR_HANDLE SwapChain::GetRtv(uint32_t index) const
    {
        return m_rtvAllocator.GetCpuHandle(m_rtvIndices[index]);
    }

    uint32_t SwapChain::GetWidth() const
    {
        return m_width;
    }

    uint32_t SwapChain::GetHeight() const
    {
        return m_height;
    }

    bool SwapChain::CreateBackBufferViews()
    {
        for (uint32_t i = 0; i < kFrameCount; ++i)
        {
            ComPtr<ID3D12Resource> buffer;
            HRESULT hr = m_swapChain->GetBuffer(i, IID_PPV_ARGS(&buffer));
            if (FAILED(hr))
            {
                core::Log::Error("백버퍼 %u 가져오기 실패 (hr = 0x%08X)", i, static_cast<unsigned int>(hr));
                return false;
            }

            if (i == 0)
            {
                buffer->SetName(L"BackBuffer0");
            }
            else
            {
                buffer->SetName(L"BackBuffer1");
            }

            // 스왑체인에서 막 받은 백버퍼는 PRESENT 상태다
            m_backBuffers[i].Attach(buffer.Get(), D3D12_RESOURCE_STATE_PRESENT);
            m_device.GetDevice()->CreateRenderTargetView(buffer.Get(), nullptr, GetRtv(i));
        }
        return true;
    }
}
