#include "NormalDepthPass.h"

namespace le::renderer
{
    NormalDepthPass::NormalDepthPass(DX12Device& device, DescriptorAllocator& rtvAllocator,
                                     DescriptorAllocator& dsvAllocator, DescriptorAllocator& srvAllocator,
                                     DeferredReleaseQueue& deferredRelease)
        : m_normal(device, rtvAllocator, srvAllocator, deferredRelease)
        , m_depth(device, dsvAllocator, srvAllocator, deferredRelease)
    {
    }

    bool NormalDepthPass::Init()
    {
        // 노멀은 (0, 0, 0, 0)으로 지운다. a가 0이면 "아무것도 없음"(하늘)이라는 뜻으로 SSAO가 건너뛴다
        const float normalClear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        const float depthClear[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
        if (!m_normal.Init(RenderTextureKind::Color, kSceneNormalFormat, normalClear, L"PrepassNormal"))
        {
            return false;
        }
        if (!m_depth.Init(RenderTextureKind::Depth, DXGI_FORMAT_UNKNOWN, depthClear, L"PrepassDepth"))
        {
            return false;
        }
        return true;
    }

    void NormalDepthPass::Shutdown()
    {
        m_depth.Shutdown();
        m_normal.Shutdown();
    }

    bool NormalDepthPass::Resize(uint32_t width, uint32_t height)
    {
        if (!m_normal.Resize(width, height))
        {
            return false;
        }
        return m_depth.Resize(width, height);
    }

    bool NormalDepthPass::IsReady() const
    {
        return m_normal.IsReady() && m_depth.IsReady();
    }

    void NormalDepthPass::Begin(ID3D12GraphicsCommandList* commandList)
    {
        // 1. 상태 전환과 지우기
        m_normal.BeginWrite(commandList);
        m_depth.BeginWrite(commandList);

        // 2. 노멀(컬러 1장) + 깊이를 렌더 타깃으로
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_normal.GetTargetView();
        D3D12_CPU_DESCRIPTOR_HANDLE dsv = m_depth.GetTargetView();
        commandList->OMSetRenderTargets(1, &rtv, FALSE, &dsv);

        // 3. 뷰포트 / 시저: 텍스처 전체
        D3D12_VIEWPORT viewport = {};
        viewport.Width = static_cast<float>(m_normal.GetWidth());
        viewport.Height = static_cast<float>(m_normal.GetHeight());
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        commandList->RSSetViewports(1, &viewport);

        D3D12_RECT scissor = {};
        scissor.right = static_cast<LONG>(m_normal.GetWidth());
        scissor.bottom = static_cast<LONG>(m_normal.GetHeight());
        commandList->RSSetScissorRects(1, &scissor);
    }

    void NormalDepthPass::End(ID3D12GraphicsCommandList* commandList)
    {
        m_normal.EndWrite(commandList);
        m_depth.EndWrite(commandList);
    }

    D3D12_GPU_DESCRIPTOR_HANDLE NormalDepthPass::GetNormalSrv() const
    {
        return m_normal.GetSrv();
    }

    D3D12_GPU_DESCRIPTOR_HANDLE NormalDepthPass::GetDepthSrv() const
    {
        return m_depth.GetSrv();
    }
}
