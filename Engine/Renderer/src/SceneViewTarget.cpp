#include "SceneViewTarget.h"

#include "DX12Device.h"
#include "DeferredReleaseQueue.h"
#include "DescriptorAllocator.h"

#include "Core/Log.h"

#include <d3dx12.h>

namespace le::renderer
{
    // [주의] 텍스처를 만들 때 준 값과 Clear 할 때 쓰는 값이 다르면 Debug Layer 경고가 나온다. 한 곳에서만 정한다
    const float kSceneClearColor[4] = { 0.18f, 0.20f, 0.24f, 1.0f };
    const float kSceneClearDepth = 1.0f;

    SceneViewTarget::SceneViewTarget(DX12Device& device, DescriptorAllocator& rtvAllocator,
                                     DescriptorAllocator& dsvAllocator, DescriptorAllocator& srvAllocator,
                                     DeferredReleaseQueue& deferredRelease)
        : m_device(device)
        , m_rtvAllocator(rtvAllocator)
        , m_dsvAllocator(dsvAllocator)
        , m_srvAllocator(srvAllocator)
        , m_deferredRelease(deferredRelease)
        , m_rtvIndex(0)
        , m_dsvIndex(0)
        , m_srvIndex(0)
        , m_hasSrv(false)
        , m_depthSrvIndex(0)
        , m_hasDepthSrv(false)
        , m_width(0)
        , m_height(0)
    {
    }

    bool SceneViewTarget::Init()
    {
        // RTV / DSV 슬롯은 한 번 받아서 계속 쓴다.
        // RTV / DSV는 명령을 "기록할 때" CPU에서 읽히기 때문에, 리사이즈할 때 바로 덮어써도 안전하다.
        // 반대로 SRV는 GPU가 "실행할 때" 읽어서 리사이즈마다 새 슬롯을 받는다.
        if (!m_rtvAllocator.Allocate(m_rtvIndex))
        {
            return false;
        }
        if (!m_dsvAllocator.Allocate(m_dsvIndex))
        {
            return false;
        }
        return true;
    }

    void SceneViewTarget::Shutdown()
    {
        m_color.Release();
        m_depth.Release();
        if (m_hasSrv)
        {
            m_srvAllocator.Free(m_srvIndex);
            m_hasSrv = false;
        }
        if (m_hasDepthSrv)
        {
            m_srvAllocator.Free(m_depthSrvIndex);
            m_hasDepthSrv = false;
        }
        m_width = 0;
        m_height = 0;
    }

    bool SceneViewTarget::Resize(uint32_t width, uint32_t height)
    {
        // 패널이 접혀 있거나 아주 작으면 크기가 0이 될 수 있다. 그때는 이전 텍스처를 그대로 둔다
        if (width == 0 || height == 0)
        {
            return false;
        }
        if (width == m_width && height == m_height)
        {
            return true;
        }

        ReleaseTexturesLater();
        if (!CreateTextures(width, height))
        {
            return false;
        }

        core::Log::Info("씬 뷰 텍스처 다시 생성: %u x %u", width, height);
        return true;
    }

    bool SceneViewTarget::IsReady() const
    {
        return m_color.IsValid();
    }

    void SceneViewTarget::BeginRender(ID3D12GraphicsCommandList* commandList)
    {
        // 1. 컬러 텍스처를 렌더 타깃 상태로
        m_color.Transition(commandList, D3D12_RESOURCE_STATE_RENDER_TARGET);

        // 2. 지우기
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_rtvAllocator.GetCpuHandle(m_rtvIndex);
        D3D12_CPU_DESCRIPTOR_HANDLE dsv = m_dsvAllocator.GetCpuHandle(m_dsvIndex);
        commandList->ClearRenderTargetView(rtv, kSceneClearColor, 0, nullptr);
        commandList->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, kSceneClearDepth, 0, 0, nullptr);

        // 3. 렌더 타깃, 뷰포트, 시저 지정 (텍스처 전체)
        commandList->OMSetRenderTargets(1, &rtv, FALSE, &dsv);

        D3D12_VIEWPORT viewport = {};
        viewport.Width = static_cast<float>(m_width);
        viewport.Height = static_cast<float>(m_height);
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        commandList->RSSetViewports(1, &viewport);

        D3D12_RECT scissor = {};
        scissor.right = static_cast<LONG>(m_width);
        scissor.bottom = static_cast<LONG>(m_height);
        commandList->RSSetScissorRects(1, &scissor);
    }

    void SceneViewTarget::EndRender(ID3D12GraphicsCommandList* commandList)
    {
        // ImGui가 읽을 수 있게 다시 셰이더 리소스 상태로
        m_color.Transition(commandList, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }

    void SceneViewTarget::BeginDepthRead(ID3D12GraphicsCommandList* commandList)
    {
        m_depth.Transition(commandList, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        // 깊이를 읽으면서 같은 깊이 버퍼를 렌더 타깃으로 묶어 두면 안 된다
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_rtvAllocator.GetCpuHandle(m_rtvIndex);
        commandList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    }

    void SceneViewTarget::EndDepthRead(ID3D12GraphicsCommandList* commandList)
    {
        m_depth.Transition(commandList, D3D12_RESOURCE_STATE_DEPTH_WRITE);

        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_rtvAllocator.GetCpuHandle(m_rtvIndex);
        D3D12_CPU_DESCRIPTOR_HANDLE dsv = m_dsvAllocator.GetCpuHandle(m_dsvIndex);
        commandList->OMSetRenderTargets(1, &rtv, FALSE, &dsv);
    }

    D3D12_GPU_DESCRIPTOR_HANDLE SceneViewTarget::GetDepthSrv() const
    {
        return m_srvAllocator.GetGpuHandle(m_depthSrvIndex);
    }

    uint64_t SceneViewTarget::GetTextureId() const
    {
        if (!m_hasSrv)
        {
            return 0;
        }
        // ImGui DX12 백엔드는 텍스처 ID를 SRV의 GPU 핸들 값으로 쓴다
        return m_srvAllocator.GetGpuHandle(m_srvIndex).ptr;
    }

    uint32_t SceneViewTarget::GetWidth() const
    {
        return m_width;
    }

    uint32_t SceneViewTarget::GetHeight() const
    {
        return m_height;
    }

    bool SceneViewTarget::CreateTextures(uint32_t width, uint32_t height)
    {
        ID3D12Device* device = m_device.GetDevice();
        CD3DX12_HEAP_PROPERTIES defaultHeap(D3D12_HEAP_TYPE_DEFAULT);

        // 1. 컬러 텍스처. 처음 상태는 ImGui가 읽는 PIXEL_SHADER_RESOURCE
        CD3DX12_RESOURCE_DESC colorDesc = CD3DX12_RESOURCE_DESC::Tex2D(
            kSceneColorFormat, width, height, 1, 1, 1, 0, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
        D3D12_CLEAR_VALUE colorClear = {};
        colorClear.Format = kSceneColorFormat;
        colorClear.Color[0] = kSceneClearColor[0];
        colorClear.Color[1] = kSceneClearColor[1];
        colorClear.Color[2] = kSceneClearColor[2];
        colorClear.Color[3] = kSceneClearColor[3];

        ComPtr<ID3D12Resource> color;
        HRESULT hr = device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &colorDesc,
                                                     D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &colorClear,
                                                     IID_PPV_ARGS(&color));
        if (FAILED(hr))
        {
            core::Log::Error("씬 뷰 컬러 텍스처 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        color->SetName(L"SceneViewColor");
        m_color.Attach(color.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        // 2. 깊이 텍스처. 깊이맵 보기에서 셰이더가 읽어야 해서 TYPELESS로 만든다 (DSV는 D32_FLOAT, SRV는 R32_FLOAT)
        CD3DX12_RESOURCE_DESC depthDesc = CD3DX12_RESOURCE_DESC::Tex2D(
            kSceneDepthResourceFormat, width, height, 1, 1, 1, 0, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);
        D3D12_CLEAR_VALUE depthClear = {};
        depthClear.Format = kSceneDepthFormat;
        depthClear.DepthStencil.Depth = kSceneClearDepth;

        ComPtr<ID3D12Resource> depth;
        hr = device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &depthDesc,
                                             D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthClear,
                                             IID_PPV_ARGS(&depth));
        if (FAILED(hr))
        {
            core::Log::Error("씬 뷰 깊이 텍스처 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        depth->SetName(L"SceneViewDepth");
        m_depth.Attach(depth.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE);

        // 3. 뷰(디스크립터) 만들기
        device->CreateRenderTargetView(m_color.Get(), nullptr, m_rtvAllocator.GetCpuHandle(m_rtvIndex));
        // TYPELESS 리소스라서 뷰를 만들 때 포맷을 직접 알려 줘야 한다
        D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
        dsvDesc.Format = kSceneDepthFormat;
        dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
        device->CreateDepthStencilView(m_depth.Get(), &dsvDesc, m_dsvAllocator.GetCpuHandle(m_dsvIndex));

        if (!m_srvAllocator.Allocate(m_srvIndex))
        {
            return false;
        }
        m_hasSrv = true;
        device->CreateShaderResourceView(m_color.Get(), nullptr, m_srvAllocator.GetCpuHandle(m_srvIndex));

        if (!m_srvAllocator.Allocate(m_depthSrvIndex))
        {
            return false;
        }
        m_hasDepthSrv = true;
        D3D12_SHADER_RESOURCE_VIEW_DESC depthSrvDesc = {};
        depthSrvDesc.Format = kSceneDepthSrvFormat;
        depthSrvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        depthSrvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        depthSrvDesc.Texture2D.MipLevels = 1;
        device->CreateShaderResourceView(m_depth.Get(), &depthSrvDesc, m_srvAllocator.GetCpuHandle(m_depthSrvIndex));

        m_width = width;
        m_height = height;
        return true;
    }

    void SceneViewTarget::ReleaseTexturesLater()
    {
        // 지금 기록 중인 프레임이 끝나는 펜스 값 = 마지막으로 Signal 한 값 + 1
        uint64_t fenceValue = m_device.GetLastSignaledValue() + 1;

        if (m_color.IsValid())
        {
            m_deferredRelease.ReleaseResource(m_color.Get(), fenceValue);
            m_color.Release();
        }
        if (m_depth.IsValid())
        {
            m_deferredRelease.ReleaseResource(m_depth.Get(), fenceValue);
            m_depth.Release();
        }
        if (m_hasSrv)
        {
            m_deferredRelease.ReleaseSrv(m_srvIndex, fenceValue);
            m_hasSrv = false;
        }
        if (m_hasDepthSrv)
        {
            m_deferredRelease.ReleaseSrv(m_depthSrvIndex, fenceValue);
            m_hasDepthSrv = false;
        }
    }
}
