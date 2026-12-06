#pragma once

#include "DX12Common.h"
#include "RenderTexture.h"

namespace le::renderer
{
    class DX12Device;
    class DescriptorAllocator;
    class DeferredReleaseQueue;

    // 디퍼드 렌더링의 G-Buffer (M18): 불투명 오브젝트의 "표면 정보"만 텍스처 여러 장에 나눠 그린다.
    //   알베도(rgb) + metallic(a)            : kGBufferAlbedoFormat (sRGB 포맷이라 8비트에서도 어두운 색이 뭉개지지 않는다)
    //   노멀(xyz, 노멀맵 적용) + roughness(w) : kGBufferNormalFormat
    //   노멀맵 전 노멀(xyz)                   : kGBufferNormalFormat (그림자 normal offset에 쓴다)
    //   깊이                                  : 조명 패스가 깊이 → 월드 위치로 되돌린다
    // 조명 패스(ScenePipelineKind::DeferredLighting)는 이 텍스처들을 읽어서 화면 전체를 한 번에 계산한다.
    // [설계] NormalDepthPass처럼 텍스처와 Begin / End만 맡는다. 그리는 PSO는 메시 입력과 상수가 같아서 ScenePipeline에 둔다.
    // [설계] 월드 위치를 텍스처에 따로 저장하지 않고 깊이에서 되돌린다. 텍스처 한 장(픽셀당 16바이트)을 아끼는 대신
    //        조명 패스에서 행렬 곱이 하나 늘어난다.
    class GBufferPass
    {
    public:
        GBufferPass(DX12Device& device, DescriptorAllocator& rtvAllocator, DescriptorAllocator& dsvAllocator,
                    DescriptorAllocator& srvAllocator, DeferredReleaseQueue& deferredRelease);

        GBufferPass(const GBufferPass&) = delete;
        GBufferPass& operator=(const GBufferPass&) = delete;

        bool Init();
        void Shutdown();
        // 씬 뷰 크기가 바뀔 때 같이 부른다
        bool Resize(uint32_t width, uint32_t height);
        bool IsReady() const;

        // 네 텍스처를 쓰기 상태로 바꾸고 지운 뒤, 컬러 3장 + 깊이를 렌더 타깃으로 지정한다
        void Begin(ID3D12GraphicsCommandList* commandList);
        // 네 텍스처를 셰이더가 읽을 수 있는 상태로
        void End(ID3D12GraphicsCommandList* commandList);

        D3D12_GPU_DESCRIPTOR_HANDLE GetAlbedoSrv() const;
        D3D12_GPU_DESCRIPTOR_HANDLE GetNormalSrv() const;
        D3D12_GPU_DESCRIPTOR_HANDLE GetGeometryNormalSrv() const;
        D3D12_GPU_DESCRIPTOR_HANDLE GetDepthSrv() const;

    private:
        RenderTexture m_albedo;
        RenderTexture m_normal;
        RenderTexture m_geometryNormal;
        RenderTexture m_depth;
    };
}
