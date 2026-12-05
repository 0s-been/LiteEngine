#pragma once

#include "DX12Common.h"

#include <string>

namespace le::renderer
{
    class DX12Device;

    // 깊이맵 보기 패스: 씬 깊이 텍스처를 읽어서 선형 깊이 흑백 화면을 씬 뷰 컬러에 그린다 (Render Settings > Debug View > Depth).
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

    private:
        bool CreateRootSignature();

        DX12Device& m_device;
        ComPtr<ID3D12RootSignature> m_rootSignature;
        ComPtr<ID3D12PipelineState> m_pipelineState;
    };
}
