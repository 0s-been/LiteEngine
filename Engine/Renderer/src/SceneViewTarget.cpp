#include "SceneViewTarget.h"

#include "DX12Device.h"
#include "DeferredReleaseQueue.h"
#include "DescriptorAllocator.h"

#include "Core/Log.h"

#include <d3dx12.h>

namespace le::renderer
{
    // [주의] 텍스처를 만들 때 준 값과 Clear 할 때 쓰는 값이 다르면 Debug Layer 경고가 나온다. 한 곳에서만 정한다
    // M11부터 씬 텍스처에는 선형 값이 들어간다. 예전 배경색 sRGB (0.18, 0.20, 0.24)를 2.2 제곱한 값이다
    //   (감마 보정을 끄면 이 값이 그대로 보여서 배경이 거의 검게 보인다. 하늘을 끄면 보이는 색이라 그대로 둔다)
    const float kSceneClearColor[4] = { 0.023f, 0.029f, 0.043f, 1.0f };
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
        , m_displayRtvIndex(0)
        , m_displaySrvIndex(0)
        , m_hasDisplaySrv(false)
        , m_msaaRtvIndex(0)
        , m_msaaDsvIndex(0)
        , m_msaaActive(false)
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
        if (!m_rtvAllocator.Allocate(m_msaaRtvIndex))
        {
            return false;
        }
        if (!m_dsvAllocator.Allocate(m_msaaDsvIndex))
        {
            return false;
        }
        if (!m_rtvAllocator.Allocate(m_displayRtvIndex))
        {
            return false;
        }
        return true;
    }

    void SceneViewTarget::Shutdown()
    {
        m_color.Release();
        m_depth.Release();
        m_msaaColor.Release();
        m_msaaDepth.Release();
        m_displayColor.Release();
        if (m_hasSrv)
        {
            m_srvAllocator.Free(m_srvIndex);
            m_hasSrv = false;
        }
        if (m_hasDisplaySrv)
        {
            m_srvAllocator.Free(m_displaySrvIndex);
            m_hasDisplaySrv = false;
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
        // 마지막에 만드는 표시용 텍스처까지 있어야 준비된 것이다
        return m_color.IsValid() && m_displayColor.IsValid();
    }

    void SceneViewTarget::BeginRender(ID3D12GraphicsCommandList* commandList, bool msaa)
    {
        m_msaaActive = msaa;

        // 1. 그릴 텍스처를 렌더 타깃 상태로. MSAA면 4x 텍스처에 그리고 1x 컬러는 resolve 때만 쓴다
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_rtvAllocator.GetCpuHandle(m_rtvIndex);
        D3D12_CPU_DESCRIPTOR_HANDLE dsv = m_dsvAllocator.GetCpuHandle(m_dsvIndex);
        if (msaa)
        {
            m_msaaColor.Transition(commandList, D3D12_RESOURCE_STATE_RENDER_TARGET);
            rtv = m_rtvAllocator.GetCpuHandle(m_msaaRtvIndex);
            dsv = m_dsvAllocator.GetCpuHandle(m_msaaDsvIndex);
        }
        else
        {
            m_color.Transition(commandList, D3D12_RESOURCE_STATE_RENDER_TARGET);
        }

        // 2. 지우기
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
        // 1. MSAA: 픽셀마다 샘플 4개의 평균을 1x 컬러에 쓴다 (resolve). 가장자리가 부드러워지는 곳이 여기다
        if (m_msaaActive)
        {
            m_msaaColor.Transition(commandList, D3D12_RESOURCE_STATE_RESOLVE_SOURCE);
            m_color.Transition(commandList, D3D12_RESOURCE_STATE_RESOLVE_DEST);
            commandList->ResolveSubresource(m_color.Get(), 0, m_msaaColor.Get(), 0, kSceneColorFormat);
        }

        // 2. 톤 매핑 패스가 읽을 수 있게 셰이더 리소스 상태로
        m_color.Transition(commandList, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        m_msaaActive = false;
    }

    void SceneViewTarget::BeginDisplay(ID3D12GraphicsCommandList* commandList)
    {
        // 1. 표시용 컬러를 렌더 타깃으로. 풀스크린 삼각형이 모든 픽셀을 덮어서 지우기는 하지 않는다
        m_displayColor.Transition(commandList, D3D12_RESOURCE_STATE_RENDER_TARGET);
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_rtvAllocator.GetCpuHandle(m_displayRtvIndex);
        commandList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);

        // 2. 뷰포트와 시저 (씬과 같은 크기)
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

    void SceneViewTarget::EndDisplay(ID3D12GraphicsCommandList* commandList)
    {
        m_displayColor.Transition(commandList, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }

    D3D12_GPU_DESCRIPTOR_HANDLE SceneViewTarget::GetColorSrv() const
    {
        return m_srvAllocator.GetGpuHandle(m_srvIndex);
    }

    uint64_t SceneViewTarget::GetTextureId() const
    {
        if (!m_hasDisplaySrv)
        {
            return 0;
        }
        // ImGui DX12 백엔드는 텍스처 ID를 SRV의 GPU 핸들 값으로 쓴다
        return m_srvAllocator.GetGpuHandle(m_displaySrvIndex).ptr;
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

        // 1. HDR 컬러 텍스처. 처음 상태는 셰이더가 읽는 PIXEL_SHADER_RESOURCE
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

        // 2. 깊이 텍스처. TYPELESS로 만들고 DSV에서 D32_FLOAT로 본다 (M9부터 셰이더는 프리패스 깊이를 읽어서 SRV는 없다)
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

        // 3. MSAA 4x 컬러 / 깊이. MSAA를 꺼도 만들어 둔다 (끄고 켤 때 다시 만들지 않으려고. 메모리는 조금 더 쓴다)
        //    4x 텍스처는 셰이더에서 직접 읽지 않아서 깊이도 TYPELESS가 아닌 D32_FLOAT로 만든다
        CD3DX12_RESOURCE_DESC msaaColorDesc = CD3DX12_RESOURCE_DESC::Tex2D(
            kSceneColorFormat, width, height, 1, 1, kSceneMsaaSampleCount, 0, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
        ComPtr<ID3D12Resource> msaaColor;
        hr = device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &msaaColorDesc,
                                             D3D12_RESOURCE_STATE_RESOLVE_SOURCE, &colorClear,
                                             IID_PPV_ARGS(&msaaColor));
        if (FAILED(hr))
        {
            core::Log::Error("씬 뷰 MSAA 컬러 텍스처 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        msaaColor->SetName(L"SceneViewMsaaColor");
        m_msaaColor.Attach(msaaColor.Get(), D3D12_RESOURCE_STATE_RESOLVE_SOURCE);

        CD3DX12_RESOURCE_DESC msaaDepthDesc = CD3DX12_RESOURCE_DESC::Tex2D(
            kSceneDepthFormat, width, height, 1, 1, kSceneMsaaSampleCount, 0, D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);
        ComPtr<ID3D12Resource> msaaDepth;
        hr = device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &msaaDepthDesc,
                                             D3D12_RESOURCE_STATE_DEPTH_WRITE, &depthClear,
                                             IID_PPV_ARGS(&msaaDepth));
        if (FAILED(hr))
        {
            core::Log::Error("씬 뷰 MSAA 깊이 텍스처 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        msaaDepth->SetName(L"SceneViewMsaaDepth");
        m_msaaDepth.Attach(msaaDepth.Get(), D3D12_RESOURCE_STATE_DEPTH_WRITE);

        // 4. 뷰(디스크립터) 만들기
        device->CreateRenderTargetView(m_color.Get(), nullptr, m_rtvAllocator.GetCpuHandle(m_rtvIndex));
        // TYPELESS 리소스라서 뷰를 만들 때 포맷을 직접 알려 줘야 한다
        D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
        dsvDesc.Format = kSceneDepthFormat;
        dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
        device->CreateDepthStencilView(m_depth.Get(), &dsvDesc, m_dsvAllocator.GetCpuHandle(m_dsvIndex));

        // MSAA 뷰는 차원이 TEXTURE2DMS다
        device->CreateRenderTargetView(m_msaaColor.Get(), nullptr, m_rtvAllocator.GetCpuHandle(m_msaaRtvIndex));
        D3D12_DEPTH_STENCIL_VIEW_DESC msaaDsvDesc = {};
        msaaDsvDesc.Format = kSceneDepthFormat;
        msaaDsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2DMS;
        device->CreateDepthStencilView(m_msaaDepth.Get(), &msaaDsvDesc, m_dsvAllocator.GetCpuHandle(m_msaaDsvIndex));

        if (!m_srvAllocator.Allocate(m_srvIndex))
        {
            return false;
        }
        m_hasSrv = true;
        device->CreateShaderResourceView(m_color.Get(), nullptr, m_srvAllocator.GetCpuHandle(m_srvIndex));

        // 5. 표시용 컬러 (톤 매핑 결과, 8비트). 지우지 않아서 clear 값은 주지 않는다
        CD3DX12_RESOURCE_DESC displayDesc = CD3DX12_RESOURCE_DESC::Tex2D(
            kSceneDisplayFormat, width, height, 1, 1, 1, 0, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET);
        ComPtr<ID3D12Resource> displayColor;
        hr = device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &displayDesc,
                                             D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr,
                                             IID_PPV_ARGS(&displayColor));
        if (FAILED(hr))
        {
            core::Log::Error("씬 뷰 표시용 텍스처 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        displayColor->SetName(L"SceneViewDisplayColor");
        m_displayColor.Attach(displayColor.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        device->CreateRenderTargetView(m_displayColor.Get(), nullptr, m_rtvAllocator.GetCpuHandle(m_displayRtvIndex));
        if (!m_srvAllocator.Allocate(m_displaySrvIndex))
        {
            return false;
        }
        m_hasDisplaySrv = true;
        device->CreateShaderResourceView(m_displayColor.Get(), nullptr,
                                         m_srvAllocator.GetCpuHandle(m_displaySrvIndex));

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
        if (m_msaaColor.IsValid())
        {
            m_deferredRelease.ReleaseResource(m_msaaColor.Get(), fenceValue);
            m_msaaColor.Release();
        }
        if (m_msaaDepth.IsValid())
        {
            m_deferredRelease.ReleaseResource(m_msaaDepth.Get(), fenceValue);
            m_msaaDepth.Release();
        }
        if (m_hasSrv)
        {
            m_deferredRelease.ReleaseSrv(m_srvIndex, fenceValue);
            m_hasSrv = false;
        }
        if (m_displayColor.IsValid())
        {
            m_deferredRelease.ReleaseResource(m_displayColor.Get(), fenceValue);
            m_displayColor.Release();
        }
        if (m_hasDisplaySrv)
        {
            m_deferredRelease.ReleaseSrv(m_displaySrvIndex, fenceValue);
            m_hasDisplaySrv = false;
        }
    }
}
