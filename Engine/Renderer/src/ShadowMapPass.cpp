#include "ShadowMapPass.h"

#include "DX12Device.h"
#include "DescriptorAllocator.h"

#include "Core/Log.h"

#include <d3dx12.h>

namespace le::renderer
{
    // 섀도우맵 크기(픽셀). 크면 그림자 경계가 덜 계단지지만 메모리와 그리는 시간이 는다
    const uint32_t kShadowMapSize = 2048;
    const float kShadowClearDepth = 1.0f;

    ShadowMapPass::ShadowMapPass(DX12Device& device, DescriptorAllocator& dsvAllocator, DescriptorAllocator& srvAllocator)
        : m_device(device)
        , m_dsvAllocator(dsvAllocator)
        , m_srvAllocator(srvAllocator)
        , m_dsvIndex(0)
        , m_srvIndex(0)
        , m_hasDsv(false)
        , m_hasSrv(false)
    {
    }

    bool ShadowMapPass::Init()
    {
        ID3D12Device* device = m_device.GetDevice();

        // 1. 깊이 텍스처. 씬 깊이와 같이 TYPELESS로 만들고 DSV / SRV에서 포맷을 정한다
        //    처음 상태는 PIXEL_SHADER_RESOURCE (그림자를 끈 첫 프레임에도 메인 패스가 읽을 수 있게)
        CD3DX12_RESOURCE_DESC depthDesc = CD3DX12_RESOURCE_DESC::Tex2D(
            kSceneDepthResourceFormat, kShadowMapSize, kShadowMapSize, 1, 1, 1, 0,
            D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL);
        D3D12_CLEAR_VALUE depthClear = {};
        depthClear.Format = kSceneDepthFormat;
        depthClear.DepthStencil.Depth = kShadowClearDepth;

        CD3DX12_HEAP_PROPERTIES defaultHeap(D3D12_HEAP_TYPE_DEFAULT);
        ComPtr<ID3D12Resource> depth;
        HRESULT hr = device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &depthDesc,
                                                     D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, &depthClear,
                                                     IID_PPV_ARGS(&depth));
        if (FAILED(hr))
        {
            core::Log::Error("섀도우맵 텍스처 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        depth->SetName(L"ShadowMap");
        m_depth.Attach(depth.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        // 2. DSV
        if (!m_dsvAllocator.Allocate(m_dsvIndex))
        {
            core::Log::Error("섀도우맵 DSV 슬롯이 없습니다");
            return false;
        }
        m_hasDsv = true;
        D3D12_DEPTH_STENCIL_VIEW_DESC dsvDesc = {};
        dsvDesc.Format = kSceneDepthFormat;
        dsvDesc.ViewDimension = D3D12_DSV_DIMENSION_TEXTURE2D;
        device->CreateDepthStencilView(m_depth.Get(), &dsvDesc, m_dsvAllocator.GetCpuHandle(m_dsvIndex));

        // 3. SRV (메인 패스의 그림자 비교, 디버그 화면)
        if (!m_srvAllocator.Allocate(m_srvIndex))
        {
            core::Log::Error("섀도우맵 SRV 슬롯이 없습니다");
            return false;
        }
        m_hasSrv = true;
        D3D12_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
        srvDesc.Format = kSceneDepthSrvFormat;
        srvDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srvDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srvDesc.Texture2D.MipLevels = 1;
        device->CreateShaderResourceView(m_depth.Get(), &srvDesc, m_srvAllocator.GetCpuHandle(m_srvIndex));

        core::Log::Info("섀도우맵 생성 완료: %u x %u", kShadowMapSize, kShadowMapSize);
        return true;
    }

    void ShadowMapPass::Shutdown()
    {
        if (m_hasSrv)
        {
            m_srvAllocator.Free(m_srvIndex);
            m_hasSrv = false;
        }
        if (m_hasDsv)
        {
            m_dsvAllocator.Free(m_dsvIndex);
            m_hasDsv = false;
        }
        m_depth.Release();
    }

    void ShadowMapPass::Begin(ID3D12GraphicsCommandList* commandList)
    {
        // 1. 깊이 쓰기 상태로 바꾸고 지운다 (1 = 가장 멂 = 그림자 없음)
        m_depth.Transition(commandList, D3D12_RESOURCE_STATE_DEPTH_WRITE);
        D3D12_CPU_DESCRIPTOR_HANDLE dsv = m_dsvAllocator.GetCpuHandle(m_dsvIndex);
        commandList->ClearDepthStencilView(dsv, D3D12_CLEAR_FLAG_DEPTH, kShadowClearDepth, 0, 0, nullptr);

        // 2. 컬러 없이 DSV만 묶는다. 뷰포트는 섀도우맵 전체
        commandList->OMSetRenderTargets(0, nullptr, FALSE, &dsv);

        D3D12_VIEWPORT viewport = {};
        viewport.Width = static_cast<float>(kShadowMapSize);
        viewport.Height = static_cast<float>(kShadowMapSize);
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        commandList->RSSetViewports(1, &viewport);

        D3D12_RECT scissor = {};
        scissor.right = static_cast<LONG>(kShadowMapSize);
        scissor.bottom = static_cast<LONG>(kShadowMapSize);
        commandList->RSSetScissorRects(1, &scissor);
    }

    void ShadowMapPass::End(ID3D12GraphicsCommandList* commandList)
    {
        m_depth.Transition(commandList, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }

    D3D12_GPU_DESCRIPTOR_HANDLE ShadowMapPass::GetSrv() const
    {
        return m_srvAllocator.GetGpuHandle(m_srvIndex);
    }

    uint32_t ShadowMapPass::GetSize() const
    {
        return kShadowMapSize;
    }
}
