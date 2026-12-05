#pragma once

#include "DX12Common.h"
#include "GpuResource.h"
#include "RenderTexture.h"

#include "Core/Math.h"

#include <string>

namespace le::renderer
{
    class DX12Device;
    class DescriptorAllocator;
    class DeferredReleaseQueue;
    class FrameConstants;

    // SSAO(화면 공간 앰비언트 오클루전) 패스: 프리패스의 노멀 + 깊이로 "주변이 얼마나 막혀 있는지"(AO)를 구한다.
    // 1. SSAO: 픽셀마다 노멀 쪽 반구 안의 점 16개를 깊이와 비교해서 가려진 비율을 AO 텍스처에 쓴다
    // 2. 블러: 4x4 노이즈 때문에 생긴 얼룩을 4x4 평균으로 지운다
    // 메인 패스는 블러된 AO를 ambient에 곱한다 (GetResultSrv).
    // [설계] 자기 루트 시그니처 / PSO를 가진 풀스크린 패스라 DebugViewPass와 같은 모양이다.
    //        AO 텍스처 두 장은 씬 뷰 크기를 따라가서 RenderTexture로 들고 있다.
    class SsaoPass
    {
    public:
        SsaoPass(DX12Device& device, DescriptorAllocator& rtvAllocator, DescriptorAllocator& srvAllocator,
                 DeferredReleaseQueue& deferredRelease);

        SsaoPass(const SsaoPass&) = delete;
        SsaoPass& operator=(const SsaoPass&) = delete;

        // shaderDirectory: Ssao.hlsl이 있는 폴더 (끝에 \ 포함)
        bool Init(const std::wstring& shaderDirectory);
        void Shutdown();

        bool Resize(uint32_t width, uint32_t height);
        bool IsReady() const;

        // projection: 카메라 투영 행렬 (프리패스와 같은 것). radius: 반구 크기(월드 단위), intensity: AO를 얼마나 진하게
        // [주의] 프리패스 노멀 / 깊이가 PIXEL_SHADER_RESOURCE 상태여야 한다. 끝나면 렌더 타깃이 AO 텍스처로 바뀌어 있다
        //        첫 호출에서 노이즈 텍스처를 올리는 복사 명령도 같이 기록한다
        void Draw(ID3D12GraphicsCommandList* commandList, FrameConstants& frameConstants,
                  D3D12_GPU_DESCRIPTOR_HANDLE depthSrv, D3D12_GPU_DESCRIPTOR_HANDLE normalSrv,
                  const core::Mat4& projection, float nearPlane, float farPlane, float radius, float intensity);

        // 블러까지 끝난 AO (1 = 안 가려짐, 0 = 완전히 가려짐)
        D3D12_GPU_DESCRIPTOR_HANDLE GetResultSrv() const;

    private:
        bool CreateRootSignature();
        bool CreatePipelineStates(const std::wstring& shaderDirectory);
        bool CreateNoiseTexture(ID3D12GraphicsCommandList* commandList);
        void BuildKernel();
        // 타깃 하나를 렌더 타깃 / 뷰포트로 지정하고 풀스크린 삼각형을 그린다
        void DrawFullscreen(ID3D12GraphicsCommandList* commandList, RenderTexture& target);

        DX12Device& m_device;
        DescriptorAllocator& m_srvAllocator;
        DeferredReleaseQueue& m_deferredRelease;
        ComPtr<ID3D12RootSignature> m_rootSignature;
        ComPtr<ID3D12PipelineState> m_ssaoPipelineState;
        ComPtr<ID3D12PipelineState> m_blurPipelineState;

        RenderTexture m_ao;        // SSAO 결과 (노이즈 얼룩이 있다)
        RenderTexture m_blurredAo; // 블러한 결과. 메인 패스와 디버그 화면이 읽는다

        GpuResource m_noise;       // 4x4 랜덤 회전 벡터
        uint32_t m_noiseSrvIndex;
        bool m_hasNoiseSrv;
        bool m_noiseFailed;

        core::Vec3 m_kernel[16];   // 반구 안의 샘플 점 (탄젠트 공간, z가 노멀 방향)
    };
}
