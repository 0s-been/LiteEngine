#pragma once

#include "DX12Common.h"

#include <string>

namespace le::renderer
{
    class DX12Device;

    // 깊이 텍스처를 흑백으로 씬 뷰 컬러에 그리는 패스 (Render Settings > Debug View > Depth / Shadow Map).
    // Depth: 씬 깊이를 선형 거리로 바꿔 화면 전체에. ShadowMap: 직교 투영이라 이미 선형인 깊이를 가운데 정사각형에.
    // [설계] F6 명세대로 패스마다 클래스 하나. 루트 시그니처와 PSO를 스스로 들고 있고, DX12Renderer는 순서대로 부르기만 한다.
    class DepthViewPass
    {
    public:
        explicit DepthViewPass(DX12Device& device);

        DepthViewPass(const DepthViewPass&) = delete;
        DepthViewPass& operator=(const DepthViewPass&) = delete;

        // shaderDirectory: DepthView.hlsl이 있는 폴더 (끝에 \ 포함)
        bool Init(const std::wstring& shaderDirectory);
        void Shutdown();

        // [주의] 깊이 텍스처는 PIXEL_SHADER_RESOURCE 상태, 렌더 타깃은 컬러만 묶인 상태에서 부른다
        //        (SceneViewTarget::BeginDepthRead). 셰이더에서 보이는 디스크립터 힙도 지정되어 있어야 한다
        void Draw(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE depthSrv,
                  float nearPlane, float farPlane, float maxDistance);
        // 섀도우맵 보기. targetWidth / Height: 씬 뷰 크기 (정사각형을 가운데에 맞추는 데 쓴다)
        void DrawShadowMap(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE shadowMapSrv,
                           uint32_t targetWidth, uint32_t targetHeight);

    private:
        bool CreateRootSignature();
        void DrawWithConstants(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE textureSrv,
                               const float* constants);

        DX12Device& m_device;
        ComPtr<ID3D12RootSignature> m_rootSignature;
        ComPtr<ID3D12PipelineState> m_pipelineState;
    };
}
