#pragma once

#include "DX12Common.h"
#include "GpuResource.h"

namespace le::renderer
{
    class DX12Device;
    class DescriptorAllocator;
    class DeferredReleaseQueue;

    // 씬 뷰용 오프스크린 렌더 타깃: 컬러 텍스처(+ RTV, SRV)와 깊이 텍스처(+ DSV, SRV).
    // 컬러 텍스처는 평소에 PIXEL_SHADER_RESOURCE 상태로 있다가(ImGui가 읽음), 씬을 그릴 때만 RENDER_TARGET이 된다.
    // [주의] 크기를 바꿀 때 이전 텍스처와 SRV 슬롯은 바로 지우지 않는다. 이번 프레임의 ImGui가
    //        아직 이전 SRV로 그리도록 기록되어 있을 수 있어서 DeferredRelease로 넘긴다.
    class SceneViewTarget
    {
    public:
        SceneViewTarget(DX12Device& device, DescriptorAllocator& rtvAllocator, DescriptorAllocator& dsvAllocator,
                        DescriptorAllocator& srvAllocator, DeferredReleaseQueue& deferredRelease);

        SceneViewTarget(const SceneViewTarget&) = delete;
        SceneViewTarget& operator=(const SceneViewTarget&) = delete;

        bool Init();
        // [주의] GPU를 기다린(WaitIdle) 뒤에 호출한다. 바로 해제한다
        void Shutdown();

        bool Resize(uint32_t width, uint32_t height);
        bool IsReady() const;

        // 컬러: SRV → RT 전환, 지우기, 렌더 타깃 / 뷰포트 지정
        void BeginRender(ID3D12GraphicsCommandList* commandList);
        // 컬러: RT → SRV 전환
        void EndRender(ID3D12GraphicsCommandList* commandList);

        // 깊이를 셰이더에서 읽는 동안: 깊이 → PIXEL_SHADER_RESOURCE, 렌더 타깃은 컬러만 (깊이 버퍼를 묶지 않는다)
        void BeginDepthRead(ID3D12GraphicsCommandList* commandList);
        // 깊이 → DEPTH_WRITE로 돌리고 컬러 + 깊이를 다시 렌더 타깃으로
        void EndDepthRead(ID3D12GraphicsCommandList* commandList);
        D3D12_GPU_DESCRIPTOR_HANDLE GetDepthSrv() const;

        uint64_t GetTextureId() const;
        uint32_t GetWidth() const;
        uint32_t GetHeight() const;

    private:
        bool CreateTextures(uint32_t width, uint32_t height);
        void ReleaseTexturesLater();

        DX12Device& m_device;
        DescriptorAllocator& m_rtvAllocator;
        DescriptorAllocator& m_dsvAllocator;
        DescriptorAllocator& m_srvAllocator;
        DeferredReleaseQueue& m_deferredRelease;

        GpuResource m_color;
        GpuResource m_depth;
        uint32_t m_rtvIndex;
        uint32_t m_dsvIndex;
        uint32_t m_srvIndex;
        bool m_hasSrv;
        uint32_t m_depthSrvIndex;   // 깊이를 읽는 SRV. 컬러 SRV처럼 리사이즈마다 새로 받는다
        bool m_hasDepthSrv;
        uint32_t m_width;
        uint32_t m_height;
    };
}
