#pragma once

#include "DX12Common.h"

#include <string>

namespace le::renderer
{
    class DX12Device;

    // 루트 시그니처의 파라미터 번호. Mesh.hlsl의 register와 맞춘다
    const UINT kRootParamFrameConstants = 0;  // b0
    const UINT kRootParamObjectConstants = 1; // b1

    // 씬 메시를 그리는 파이프라인: 셰이더 컴파일, 루트 시그니처, PSO.
    // [설계] 지금은 단색 + 방향광 셰이더 하나뿐이라 PSO도 하나다. TODO(M5): 선택 하이라이트용 와이어프레임 PSO
    class ScenePipeline
    {
    public:
        explicit ScenePipeline(DX12Device& device);

        ScenePipeline(const ScenePipeline&) = delete;
        ScenePipeline& operator=(const ScenePipeline&) = delete;

        // shaderDirectory: Mesh.hlsl이 있는 폴더 (끝에 \ 포함)
        bool Init(const std::wstring& shaderDirectory);
        void Shutdown();

        // 루트 시그니처, PSO, 기본 도형 종류(삼각형 목록)를 커맨드 리스트에 지정한다
        void Bind(ID3D12GraphicsCommandList* commandList);

    private:
        bool CreateRootSignature();
        bool CompileShader(const std::wstring& path, const char* entryPoint, const char* target,
                           ComPtr<ID3DBlob>& outBlob);

        DX12Device& m_device;
        ComPtr<ID3D12RootSignature> m_rootSignature;
        ComPtr<ID3D12PipelineState> m_pipelineState;
    };
}
