#pragma once

#include "DX12Common.h"
#include "GpuResource.h"
#include "ShaderConstants.h"

namespace le::renderer
{
    class DX12Device;
    class DescriptorAllocator;

    // 섀도우맵: 빛 시점에서 본 깊이 텍스처 배열(CSM 구간마다 한 장)과 그 DSV / SRV.
    // 1. Begin: 배열 전체를 깊이 쓰기 상태로 바꾼다
    // 2. BeginCascade(i): i번 장을 지우고 그 DSV만 묶는다 (컬러 없음).
    //    그다음 ScenePipeline의 ShadowDepth PSO로 오브젝트를 그린다 (SceneDrawing의 DrawObjectList)
    // 3. End: 메인 패스의 픽셀 셰이더가 읽을 수 있는 상태로 바꾼다
    // [설계] M13에서 텍스처 한 장 → 배열로 바꿨다. 장마다 텍스처를 따로 만들면 셰이더가 SRV를 장 수만큼 받아야 하는데,
    //        배열이면 SRV 하나(Texture2DArray)로 받고 "몇 번째 장"만 골라 읽으면 된다.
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
        void BeginCascade(ID3D12GraphicsCommandList* commandList, uint32_t cascadeIndex);
        void End(ID3D12GraphicsCommandList* commandList);

        // 배열 전체 (Texture2DArray)
        D3D12_GPU_DESCRIPTOR_HANDLE GetSrv() const;
        uint32_t GetSize() const;

    private:
        DX12Device& m_device;
        DescriptorAllocator& m_dsvAllocator;
        DescriptorAllocator& m_srvAllocator;
        GpuResource m_depth;
        uint32_t m_dsvIndex[kMaxShadowCascades]; // 장마다 DSV 하나
        bool m_hasDsv[kMaxShadowCascades];
        uint32_t m_srvIndex;
        bool m_hasSrv;
    };
}
