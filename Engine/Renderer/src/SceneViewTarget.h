#pragma once

#include "DX12Common.h"
#include "GpuResource.h"

namespace le::renderer
{
    class DX12Device;
    class DescriptorAllocator;
    class DeferredReleaseQueue;

    // 씬 뷰용 오프스크린 렌더 타깃: HDR 컬러(+ RTV, SRV), 깊이(+ DSV), 표시용 컬러(+ RTV, SRV).
    //   HDR 컬러: 씬을 그리는 곳. 톤 매핑 패스가 SRV로 읽는다
    //   표시용 컬러: 톤 매핑 결과. ImGui가 Scene 패널에 보여 준다 (M11)
    // 컬러 텍스처들은 평소에 PIXEL_SHADER_RESOURCE 상태로 있다가, 그릴 때만 RENDER_TARGET이 된다.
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

        // 지우기, 렌더 타깃 / 뷰포트 지정. msaa면 4x 컬러 + 깊이에, 아니면 1x 컬러 + 깊이에 그린다
        void BeginRender(ID3D12GraphicsCommandList* commandList, bool msaa);
        // msaa면 4x 컬러를 1x 컬러로 resolve 한다. 끝나면 1x HDR 컬러는 셰이더가 읽는 SRV 상태
        void EndRender(ID3D12GraphicsCommandList* commandList);

        // 표시용 컬러를 렌더 타깃으로 묶는다 (깊이 없음). 톤 매핑 패스가 여기에 그린다
        void BeginDisplay(ID3D12GraphicsCommandList* commandList);
        // 표시용 컬러를 ImGui가 읽는 SRV 상태로
        void EndDisplay(ID3D12GraphicsCommandList* commandList);

        // HDR 컬러의 SRV (톤 매핑 패스가 읽는다)
        D3D12_GPU_DESCRIPTOR_HANDLE GetColorSrv() const;
        // ImGui용 텍스처 ID = 표시용 컬러의 SRV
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

        GpuResource m_color;        // 1x HDR 컬러. 톤 매핑 패스가 읽는다
        GpuResource m_depth;        // 1x 깊이
        GpuResource m_msaaColor;    // 4x 컬러 (MSAA를 켰을 때 여기에 그리고 m_color로 resolve)
        GpuResource m_msaaDepth;    // 4x 깊이
        uint32_t m_msaaRtvIndex;
        uint32_t m_msaaDsvIndex;
        bool m_msaaActive;          // 지금 BeginRender ~ EndRender가 MSAA로 그리는 중인지
        uint32_t m_rtvIndex;
        uint32_t m_dsvIndex;
        uint32_t m_srvIndex;
        bool m_hasSrv;
        GpuResource m_displayColor; // 표시용 컬러 (톤 매핑 결과). ImGui가 Scene 패널에 보여 준다
        uint32_t m_displayRtvIndex;
        uint32_t m_displaySrvIndex;
        bool m_hasDisplaySrv;
        uint32_t m_width;
        uint32_t m_height;
    };
}
