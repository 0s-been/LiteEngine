#pragma once

#include "DX12Common.h"

#include <string>

namespace le::renderer
{
    class DX12Device;

    // 디버그 화면 패스: 텍스처 하나를 읽어서 씬 뷰 컬러를 흑백(또는 노멀 색) 화면으로 덮어쓴다.
    // Render Settings > Debug View의 Depth / Shadow Map / Normal / SSAO가 모두 이 패스를 쓴다. 바뀌는 건 읽는 텍스처와 mode뿐이다.
    // [설계] M7에서 깊이만 보여 주는 DepthViewPass로 만들었다가, M9에서 보여 줄 화면이 넷이 되어 이름을 바꿨다.
    // [주의] 씬 뷰의 컬러 + 깊이가 묶인 상태에서 부른다 (PSO의 DSV 포맷을 씬 깊이와 맞추고 깊이 검사만 끈다).
    //        읽는 텍스처는 PIXEL_SHADER_RESOURCE 상태여야 하고, 셰이더에서 보이는 디스크립터 힙이 지정되어 있어야 한다.
    class DebugViewPass
    {
    public:
        explicit DebugViewPass(DX12Device& device);

        DebugViewPass(const DebugViewPass&) = delete;
        DebugViewPass& operator=(const DebugViewPass&) = delete;

        // shaderDirectory: DebugView.hlsl이 있는 폴더 (끝에 \ 포함)
        bool Init(const std::wstring& shaderDirectory);
        void Shutdown();

        // 씬 뷰를 4x MSAA로 그리는 중이면 true. 아래 Draw 함수들이 샘플 수가 맞는 PSO를 쓴다
        void SetMsaa(bool msaa);

        // 씬 깊이(원근)를 카메라 거리로 바꿔 흑백으로. maxDistance부터 흰색
        void DrawSceneDepth(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE depthSrv,
                            float nearPlane, float farPlane, float maxDistance);
        // 섀도우맵 배열(직교 깊이)의 앞 cascadeCount장을 씬 뷰 가운데에 정사각형으로 나란히. targetWidth / Height: 씬 뷰 크기
        void DrawShadowMap(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE shadowMapArraySrv,
                           uint32_t cascadeCount, uint32_t targetWidth, uint32_t targetHeight);
        // 뷰 공간 노멀을 색으로 (x → 빨강, y → 초록, z → 파랑. -1 ~ 1을 0 ~ 1로)
        void DrawNormal(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE normalSrv);
        // SSAO 결과를 흑백으로 (1채널 값을 그대로)
        void DrawAo(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE aoSrv);

    private:
        bool CreateRootSignature();
        // shadowMap: true면 섀도우맵용 PSO(PSShadowMapView), false면 나머지(PSDebugView)
        void DrawWithConstants(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE textureSrv,
                               const float* constants, bool shadowMap);

        DX12Device& m_device;
        ComPtr<ID3D12RootSignature> m_rootSignature;
        ComPtr<ID3D12PipelineState> m_pipelineState[2];       // [0] 1x, [1] 4x MSAA
        ComPtr<ID3D12PipelineState> m_shadowPipelineState[2]; // 섀도우맵 배열 보기. [0] 1x, [1] 4x MSAA
        bool m_msaa;
    };
}
