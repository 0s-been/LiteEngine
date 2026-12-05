#pragma once

#include "DX12Common.h"
#include "GpuResource.h"

namespace le::renderer
{
    class DX12Device;
    class DescriptorAllocator;

    // 섀도우맵: 빛 시점에서 본 깊이 텍스처 하나와 그 DSV / SRV.
    // 1. Begin: 깊이 쓰기 상태로 바꾸고 지운 뒤 DSV만 묶는다 (컬러 없음)
    // 2. 그 사이에 ScenePipeline의 ShadowDepth PSO로 오브젝트를 그린다 (SceneDrawing의 DrawObjectList)
    // 3. End: 메인 패스의 픽셀 셰이더가 읽을 수 있는 상태로 바꾼다
    // [설계] 깊이만 그리는 PSO는 메시 입력 레이아웃과 상수 버퍼(b0, b1, t0)가 메인 패스와 같아서 ScenePipeline에 두었다.
    //        이 클래스는 "그림자를 담을 텍스처"만 책임진다. 크기는 고정(2048)이라 리사이즈가 없다.
    class ShadowMapPass
    {
    public:
        ShadowMapPass(DX12Device& device, DescriptorAllocator& dsvAllocator, DescriptorAllocator& srvAllocator);

        ShadowMapPass(const ShadowMapPass&) = delete;
        ShadowMapPass& operator=(const ShadowMapPass&) = delete;

        bool Init();
        // 렌더러가 GPU를 기다린 뒤에 부른다
        void Shutdown();

        void Begin(ID3D12GraphicsCommandList* commandList);
        void End(ID3D12GraphicsCommandList* commandList);

        D3D12_GPU_DESCRIPTOR_HANDLE GetSrv() const;
        uint32_t GetSize() const;

    private:
        DX12Device& m_device;
        DescriptorAllocator& m_dsvAllocator;
        DescriptorAllocator& m_srvAllocator;
        GpuResource m_depth;
        uint32_t m_dsvIndex;
        uint32_t m_srvIndex;
        bool m_hasDsv;
        bool m_hasSrv;
    };
}
