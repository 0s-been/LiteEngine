#pragma once

#include "DX12Common.h"
#include "RenderTexture.h"

namespace le::renderer
{
    class DX12Device;
    class DescriptorAllocator;
    class DeferredReleaseQueue;

    // 노멀 + 깊이 프리패스: 메인 패스 전에 화면에 보이는 오브젝트의 뷰 공간 노멀과 깊이를 텍스처 두 장에 그린다.
    // SSAO와 디버그 화면(Depth / Normal)이 읽는다. MSAA를 켜도 이 텍스처는 항상 1x라서 셰이더가 바로 읽을 수 있다.
    // [설계] 그리는 PSO는 메시 입력과 상수 버퍼가 메인 패스와 같아서 ScenePipeline에 둔다 (섀도우맵과 같은 방식).
    //        이 클래스는 텍스처 두 장과 Begin / End(상태 전환, 렌더 타깃 지정)만 맡는다.
    class NormalDepthPass
    {
    public:
        NormalDepthPass(DX12Device& device, DescriptorAllocator& rtvAllocator, DescriptorAllocator& dsvAllocator,
                        DescriptorAllocator& srvAllocator, DeferredReleaseQueue& deferredRelease);

        NormalDepthPass(const NormalDepthPass&) = delete;
        NormalDepthPass& operator=(const NormalDepthPass&) = delete;

        bool Init();
        void Shutdown();

        // 씬 뷰 크기가 바뀔 때 같이 부른다
        bool Resize(uint32_t width, uint32_t height);
        bool IsReady() const;

        // 두 텍스처를 타깃 상태로 바꾸고 지운 뒤, 렌더 타깃 / 뷰포트를 지정한다
        void Begin(ID3D12GraphicsCommandList* commandList);
        // 두 텍스처를 읽을 수 있는 상태로
        void End(ID3D12GraphicsCommandList* commandList);

        D3D12_GPU_DESCRIPTOR_HANDLE GetNormalSrv() const;
        D3D12_GPU_DESCRIPTOR_HANDLE GetDepthSrv() const;

    private:
        RenderTexture m_normal;
        RenderTexture m_depth;
    };
}
