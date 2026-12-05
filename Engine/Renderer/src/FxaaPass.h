#pragma once

#include "DX12Common.h"
#include "RenderTexture.h"

#include <string>

namespace le::renderer
{
    class DX12Device;
    class DescriptorAllocator;
    class DeferredReleaseQueue;

    // FXAA 패스: 톤 매핑이 끝난 화면(0 ~ 1)에서 밝기가 급하게 바뀌는 가장자리를 찾아 옆 픽셀과 섞는다.
    // 1. BeginInput ~ EndInput: 톤 매핑 패스가 이 패스의 입력 텍스처에 그린다
    // 2. Draw: 입력 텍스처를 읽어 FXAA를 적용하고, 지금 묶여 있는 렌더 타깃(표시용 텍스처)에 쓴다
    // [설계] 같은 텍스처를 읽으면서 쓸 수 없어서 입력 텍스처가 하나 더 필요하다. 씬 뷰 크기를 따라가서 RenderTexture로 들고 있다.
    //        자기 루트 시그니처 / PSO를 가진 풀스크린 패스라 ToneMapPass, SsaoPass와 같은 모양이다.
    class FxaaPass
    {
    public:
        FxaaPass(DX12Device& device, DescriptorAllocator& rtvAllocator, DescriptorAllocator& srvAllocator,
                 DeferredReleaseQueue& deferredRelease);

        FxaaPass(const FxaaPass&) = delete;
        FxaaPass& operator=(const FxaaPass&) = delete;

        // shaderDirectory: Fxaa.hlsl이 있는 폴더 (끝에 \ 포함)
        bool Init(const std::wstring& shaderDirectory);
        // [주의] GPU를 기다린(WaitIdle) 뒤에 호출한다
        void Shutdown();

        bool Resize(uint32_t width, uint32_t height);
        bool IsReady() const;

        // 입력 텍스처를 렌더 타깃으로 묶는다 (뷰포트, 시저 포함). 그다음 톤 매핑 패스가 여기에 그린다
        void BeginInput(ID3D12GraphicsCommandList* commandList);
        // 입력 텍스처를 셰이더가 읽는 상태로
        void EndInput(ID3D12GraphicsCommandList* commandList);
        // [주의] 출력 렌더 타깃(표시용 텍스처)이 묶인 상태에서 부른다
        void Draw(ID3D12GraphicsCommandList* commandList);

    private:
        bool CreateRootSignature();
        bool CreatePipelineState(const std::wstring& shaderDirectory);

        DX12Device& m_device;
        RenderTexture m_input;
        ComPtr<ID3D12RootSignature> m_rootSignature;
        ComPtr<ID3D12PipelineState> m_pipelineState;
    };
}
