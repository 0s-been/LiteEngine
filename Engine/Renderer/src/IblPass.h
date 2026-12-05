#pragma once

#include "DX12Common.h"
#include "GpuResource.h"

#include <string>

namespace le::renderer
{
    class DX12Device;
    class DescriptorAllocator;

    // IBL(Image Based Lighting) 미리 계산 패스: 하늘 큐브맵에서 간접광용 텍스처 세 장을 컴퓨트 셰이더로 한 번 만든다.
    //   Irradiance 큐브맵: 노멀 방향 반구에서 들어오는 빛의 평균 (확산 간접광)
    //   Prefiltered 큐브맵: roughness별로 흐리게 만든 반사 환경. 밉 하나가 roughness 하나 (반사 간접광)
    //   BRDF LUT: (N·V, roughness) → 반사 세기 배율 두 개 (반사 간접광의 Fresnel 보정)
    // [설계] 결과 텍스처는 한 번 만들고 계속 읽어서 수명이 렌더러와 같다. 메인 패스는 SRV 세 개만 알면 된다.
    //        하늘을 그리는 SkyboxPass와는 바뀌는 이유가 달라서 나눴다. SkyboxPass는 큐브맵 SRV만 빌려준다.
    // [주의] 셰이더에서 보이는 디스크립터 힙이 지정된 커맨드 리스트에 기록한다. 하늘 큐브맵은 NON_PIXEL_SHADER_RESOURCE를
    //        포함한 상태여야 한다.
    class IblPass
    {
    public:
        IblPass(DX12Device& device, DescriptorAllocator& srvAllocator);

        IblPass(const IblPass&) = delete;
        IblPass& operator=(const IblPass&) = delete;

        // shaderDirectory: Ibl.hlsl이 있는 폴더 (끝에 \ 포함). 결과 텍스처와 뷰까지 만든다 (계산은 아직 안 한다)
        bool Init(const std::wstring& shaderDirectory);
        // [주의] GPU를 기다린(WaitIdle) 뒤에 호출한다. 바로 해제한다
        void Shutdown();

        // 아직 계산하지 않았으면 세 장을 계산하는 명령을 기록한다. 처음 한 번만 실제로 일한다
        // skyFaceSize: 하늘 큐브맵 한 면 크기 (밉 0)
        void PrecomputeIfNeeded(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE skyCubemapSrv,
                                uint32_t skyFaceSize);
        // 계산이 끝나서(명령이 기록돼서) 메인 패스가 읽어도 되는지
        bool IsReady() const;

        D3D12_GPU_DESCRIPTOR_HANDLE GetIrradianceSrv() const;
        D3D12_GPU_DESCRIPTOR_HANDLE GetPrefilteredSrv() const;
        D3D12_GPU_DESCRIPTOR_HANDLE GetBrdfLutSrv() const;
        // Prefiltered 큐브맵의 밉 개수 (셰이더가 roughness → 밉을 고를 때 쓴다)
        uint32_t GetPrefilteredMipCount() const;

    private:
        bool CreateRootSignature();
        bool CreatePipelineState(ID3DBlob* computeShader, const wchar_t* name, ComPtr<ID3D12PipelineState>& outPso);
        // arraySize 6이면 큐브맵. 처음 상태는 UNORDERED_ACCESS
        bool CreateTexture(const wchar_t* name, DXGI_FORMAT format, uint32_t size, uint32_t arraySize,
                           uint32_t mipCount, GpuResource& outTexture);
        // 힙 슬롯 하나를 받아 m_allocated에 적어 둔다
        bool AllocateSlot(uint32_t& outIndex);
        // 텍스처의 밉 하나를 쓰는 UAV(배열 전체)를 만들고 힙 번호를 돌려준다
        bool CreateUav(GpuResource& texture, DXGI_FORMAT format, uint32_t arraySize, uint32_t mip, uint32_t& outIndex);
        // 32비트 상수 4개를 넣고 결과 크기에 맞춰 Dispatch 한다 (그룹 하나 = 8 x 8 픽셀, z = 면)
        void Dispatch(ID3D12GraphicsCommandList* commandList, ID3D12PipelineState* pso, uint32_t uavIndex,
                      uint32_t outputSize, uint32_t faceCount, const float* constants);

        DX12Device& m_device;
        DescriptorAllocator& m_srvAllocator;
        ComPtr<ID3D12RootSignature> m_rootSignature;
        ComPtr<ID3D12PipelineState> m_irradiancePso;
        ComPtr<ID3D12PipelineState> m_prefilterPso;
        ComPtr<ID3D12PipelineState> m_brdfLutPso;

        GpuResource m_irradiance;
        GpuResource m_prefiltered;
        GpuResource m_brdfLut;
        // 셰이더에서 보이는 힙의 번호: SRV 3개(메인 패스용), UAV(계산용)
        uint32_t m_irradianceSrv;
        uint32_t m_prefilteredSrv;
        uint32_t m_brdfLutSrv;
        uint32_t m_irradianceUav;
        uint32_t m_prefilteredUav[8];
        uint32_t m_brdfLutUav;
        // 받은 힙 슬롯 목록. Shutdown에서 이만큼 돌려준다 (Init 도중 실패해도 받은 것만 돌려주려고 따로 센다)
        uint32_t m_allocated[16];
        uint32_t m_allocatedCount;
        bool m_computed;
    };
}
