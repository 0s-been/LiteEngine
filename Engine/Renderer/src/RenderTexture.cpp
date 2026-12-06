#include "RenderTexture.h"

#include "DX12Device.h"
#include "DeferredReleaseQueue.h"
#include "DescriptorAllocator.h"

#include "Core/Log.h"

#include <d3dx12.h>

namespace le::renderer
{
    RenderTexture::RenderTexture(DX12Device& device, DescriptorAllocator& targetAllocator,
                                 DescriptorAllocator& srvAllocator, DeferredReleaseQueue& deferredRelease)
        : m_device(device)
        , m_targetAllocator(targetAllocator)
        , m_srvAllocator(srvAllocator)
        , m_deferredRelease(deferredRelease)
        , m_kind(RenderTextureKind::Color)
        , m_format(DXGI_FORMAT_UNKNOWN)
        , m_clearValue{ 0.0f, 0.0f, 0.0f, 0.0f }
        , m_debugName(L"RenderTexture")
        , m_targetIndex(0)
        , m_hasTarget(false)
        , m_srvIndex(0)
        , m_hasSrv(false)
        , m_width(0)
        , m_height(0)
    {
    }

    bool RenderTexture::Init(RenderTextureKind kind, DXGI_FORMAT format, const float clearValue[4],
                             const wchar_t* debugName)
    {
        m_kind = kind;
        m_format = format;
        for (int i = 0; i < 4; ++i)
        {
            m_clearValue[i] = clearValue[i];
        }
        m_debugName = debugName;

        // RTV / DSV 슬롯은 처음에 하나 받아서 계속 쓴다. 리사이즈 때는 같은 슬롯에 뷰만 다시 만든다
        // (RTV / DSV는 기록할 때 CPU에서 읽히고 GPU가 나중에 읽지 않아서 바로 덮어써도 된다)
        if (!m_targetAllocator.Allocate(m_targetIndex))
        {
            core::Log::Error("RenderTexture 타깃 슬롯이 없습니다");
            return false;
        }
        m_hasTarget = true;
        return true;
    }

    void RenderTexture::Shutdown()
    {
        if (m_hasSrv)
        {
            m_srvAllocator.Free(m_srvIndex);
            m_hasSrv = false;
        }
        if (m_hasTarget)
        {
            m_targetAllocator.Free(m_targetIndex);
            m_hasTarget = false;
        }
        m_texture.Release();
        m_width = 0;
        m_height = 0;
    }

    bool RenderTexture::Resize(uint32_t width, uint32_t height)
    {
        if (width == 0 || height == 0)
        {
            return false;
        }
        if (width == m_width && height == m_height)
        {
            return true;
        }

        ReleaseTextureLater();
        return CreateTexture(width, height);
    }

    bool RenderTexture::IsReady() const
    {
        return m_texture.IsValid();
    }

    void RenderTexture::BeginWrite(ID3D12GraphicsCommandList* commandList)
    {
        D3D12_CPU_DESCRIPTOR_HANDLE view = GetTargetView();
        if (m_kind == RenderTextureKind::Depth)
        {
            m_texture.Transition(commandList, D3D12_RESOURCE_STATE_DEPTH_WRITE);
            commandList->ClearDepthStencilView(view, D3D12_CLEAR_FLAG_DEPTH, m_clearValue[0], 0, 0, nullptr);
        }
        else
        {
            m_texture.Transition(commandList, D3D12_RESOURCE_STATE_RENDER_TARGET);
            commandList->ClearRenderTargetView(view, m_clearValue, 0, nullptr);
        }
    }

    void RenderTexture::EndWrite(ID3D12GraphicsCommandList* commandList)
    {
        // 픽셀 셰이더와 컴퓨트 셰이더 둘 다 읽을 수 있는 상태로 (포워드+ 빛 컬링이 프리패스 깊이를 읽는다, M19)
        m_texture.Transition(commandList,
                             D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
    }

    D3D12_CPU_DESCRIPTOR_HANDLE RenderTexture::GetTargetView() const
    {
        return m_targetAllocator.GetCpuHandle(m_targetIndex);
    }

    D3D12_GPU_DESCRIPTOR_HANDLE RenderTexture::GetSrv() const
    {
        return m_srvAllocator.GetGpuHandle(m_srvIndex);
    }

    uint32_t RenderTexture::GetWidth() const
    {
        return m_width;
    }

    uint32_t RenderTexture::GetHeight() const
    {
        return m_height;
    }

    bool RenderTexture::CreateTexture(uint32_t width, uint32_t height)
    {
        ID3D12Device* device = m_device.GetDevice();

        // 1. 포맷: 깊이는 셰이더에서도 읽어야 해서 TYPELESS로 만들고 뷰마다 포맷을 정한다
        DXGI_FORMAT resourceFormat = m_format;
        DXGI_FORMAT srvFormat = m_format;
        D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        D3D12_CLEAR_VALUE clear = {};
        if (m_kind == RenderTextureKind::Depth)
        {
            resourceFormat = kSceneDepthResourceFormat;
            srvFormat = kSceneDepthSrvFormat;
            flags = D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL;
            clear.Format = kSceneDepthFormat;
            clear.DepthStencil.Depth = m_clearValue[0];
        }
        else
        {
            clear.Format = m_format;
            for (int i = 0; i < 4; ++i)
            {
                clear.Color[i] = m_clearValue[i];
            }
        }

        // 2. 텍스처. 처음 상태는 다른 패스가 읽는 PIXEL_SHADER_RESOURCE
        CD3DX12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Tex2D(resourceFormat, width, height, 1, 1, 1, 0, flags);
        CD3DX12_HEAP_PROPERTIES defaultHeap(D3D12_HEAP_TYPE_DEFAULT);
        ComPtr<ID3D12Resource> texture;
        HRESULT hr = device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &desc,
                                                     D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &clear,
                                                     IID_PPV_ARGS(&texture));
        if (FAILED(hr))
        {
            core::Log::Error("RenderTexture 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        texture->SetName(m_debugName);
        m_texture.Attach(texture.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        // 3. 타깃 뷰 (RTV 또는 DSV)
        if (m_kind == RenderTextureKind::Depth)
        {
            D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
            dsvDesc.Format = kSceneDepthFormat;
            dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
            device->CreateDepthStencilView(m_texture.Get(), &dsvDesc, GetTargetView());
        }
        else
        {
            device->CreateRenderTargetView(m_texture.Get(), nullptr, GetTargetView());
        }

        // 4. SRV. 이전 SRV는 GPU가 아직 읽을 수 있어서 리사이즈마다 새 슬롯을 받는다
        if (!m_srvAllocator.Allocate(m_srvIndex))
        {
            core::Log::Error("RenderTexture SRV 슬롯이 없습니다");
            return false;
        }
        m_hasSrv = true;
        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
        srvDesc.Format = srvFormat;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.Texture2D.MipLevels = 1;
        device->CreateShaderResourceView(m_texture.Get(), &srvDesc, m_srvAllocator.GetCpuHandle(m_srvIndex));

        m_width = width;
        m_height = height;
        return true;
    }

    void RenderTexture::ReleaseTextureLater()
    {
        // 지금 기록 중인 프레임이 끝나는 펜스 값 = 마지막으로 Signal 한 값 + 1
        uint64_t fenceValue = m_device.GetLastSignaledValue() + 1;
        if (m_texture.IsValid())
        {
            m_deferredRelease.ReleaseResource(m_texture.Get(), fenceValue);
            m_texture.Release();
        }
        if (m_hasSrv)
        {
            m_deferredRelease.ReleaseSrv(m_srvIndex, fenceValue);
            m_hasSrv = false;
        }
    }
}
