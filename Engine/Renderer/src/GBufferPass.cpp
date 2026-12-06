#include "GBufferPass.h"

namespace le::renderer
{
    GBufferPass::GBufferPass(DX12Device& device, DescriptorAllocator& rtvAllocator, DescriptorAllocator& dsvAllocator,
                             DescriptorAllocator& srvAllocator, DeferredReleaseQueue& deferredRelease)
        : m_albedo(device, rtvAllocator, srvAllocator, deferredRelease)
        , m_normal(device, rtvAllocator, srvAllocator, deferredRelease)
        , m_geometryNormal(device, rtvAllocator, srvAllocator, deferredRelease)
        , m_depth(device, dsvAllocator, srvAllocator, deferredRelease)
    {
    }

    bool GBufferPass::Init()
    {
        // 컬러는 전부 0으로 지운다. 아무것도 안 그려진 곳은 깊이가 1로 남아서 조명 패스가 건너뛴다
        const float colorClear[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        const float depthClear[4] = { 1.0f, 0.0f, 0.0f, 0.0f };
        if (!m_albedo.Init(RenderTextureKind::Color, kGBufferAlbedoFormat, colorClear, L"GBufferAlbedo"))
        {
            return false;
        }
        if (!m_normal.Init(RenderTextureKind::Color, kGBufferNormalFormat, colorClear, L"GBufferNormal"))
        {
            return false;
        }
        if (!m_geometryNormal.Init(RenderTextureKind::Color, kGBufferNormalFormat, colorClear, L"GBufferGeometryNormal"))
        {
            return false;
        }
        if (!m_depth.Init(RenderTextureKind::Depth, DXGI_FORMAT_UNKNOWN, depthClear, L"GBufferDepth"))
        {
            return false;
        }
        return true;
    }

    void GBufferPass::Shutdown()
    {
        m_depth.Shutdown();
        m_geometryNormal.Shutdown();
        m_normal.Shutdown();
        m_albedo.Shutdown();
    }

    bool GBufferPass::Resize(uint32_t width, uint32_t height)
    {
        if (!m_albedo.Resize(width, height))
        {
            return false;
        }
        if (!m_normal.Resize(width, height))
        {
            return false;
        }
        if (!m_geometryNormal.Resize(width, height))
        {
            return false;
        }
        return m_depth.Resize(width, height);
    }

    bool GBufferPass::IsReady() const
    {
        return m_albedo.IsReady() && m_normal.IsReady() && m_geometryNormal.IsReady() && m_depth.IsReady();
    }

    void GBufferPass::Begin(ID3D12GraphicsCommandList* commandList)
    {
        // 1. 상태 전환과 지우기
        m_albedo.BeginWrite(commandList);
        m_normal.BeginWrite(commandList);
        m_geometryNormal.BeginWrite(commandList);
        m_depth.BeginWrite(commandList);

        // 2. 컬러 3장 + 깊이를 렌더 타깃으로 (픽셀 셰이더의 SV_Target0 ~ 2가 이 순서로 써진다)
        D3D12_CPU_DESCRIPTOR_HANDLE rtvs[3] = { m_albedo.GetTargetView(), m_normal.GetTargetView(),
                                                m_geometryNormal.GetTargetView() };
        D3D12_CPU_DESCRIPTOR_HANDLE dsv = m_depth.GetTargetView();
        commandList->OMSetRenderTargets(3, rtvs, FALSE, &dsv);

        // 3. 뷰포트 / 시저: 텍스처 전체
        D3D12_VIEWPORT viewport = {};
        viewport.Width = static_cast<float>(m_albedo.GetWidth());
        viewport.Height = static_cast<float>(m_albedo.GetHeight());
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        commandList->RSSetViewports(1, &viewport);

        D3D12_RECT scissor = {};
        scissor.right = static_cast<LONG>(m_albedo.GetWidth());
        scissor.bottom = static_cast<LONG>(m_albedo.GetHeight());
        commandList->RSSetScissorRects(1, &scissor);
    }

    void GBufferPass::End(ID3D12GraphicsCommandList* commandList)
    {
        m_albedo.EndWrite(commandList);
        m_normal.EndWrite(commandList);
        m_geometryNormal.EndWrite(commandList);
        m_depth.EndWrite(commandList);
    }

    D3D12_GPU_DESCRIPTOR_HANDLE GBufferPass::GetAlbedoSrv() const
    {
        return m_albedo.GetSrv();
    }

    D3D12_GPU_DESCRIPTOR_HANDLE GBufferPass::GetNormalSrv() const
    {
        return m_normal.GetSrv();
    }

    D3D12_GPU_DESCRIPTOR_HANDLE GBufferPass::GetGeometryNormalSrv() const
    {
        return m_geometryNormal.GetSrv();
    }

    D3D12_GPU_DESCRIPTOR_HANDLE GBufferPass::GetDepthSrv() const
    {
        return m_depth.GetSrv();
    }
}
