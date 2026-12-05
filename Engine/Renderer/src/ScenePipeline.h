#pragma once

#include "DX12Common.h"

#include <string>

namespace le::renderer
{
    class DX12Device;

    // 루트 시그니처의 파라미터 번호. Mesh.hlsl의 register와 맞춘다
    const UINT kRootParamFrameConstants = 0;  // b0
    const UINT kRootParamObjectConstants = 1; // b1
    const UINT kRootParamInstances = 2;       // t0 (인스턴싱용 StructuredBuffer, 루트 SRV)

    // 어떤 방식으로 그릴지
    enum class ScenePipelineKind
    {
        Lit,            // 면을 채우고 방향광으로 셰이딩
        LitInstanced,   // Lit과 같지만 행렬 / 색을 인스턴스 배열(t0)에서 읽는다
        Highlight   // 선택 하이라이트: 와이어프레임, 조명 없이 단색, 면보다 살짝 앞에 그려진다
    };

    // 씬 메시를 그리는 파이프라인: 셰이더 컴파일, 루트 시그니처, PSO.
    // [설계] 루트 시그니처와 셰이더 파일은 하나를 같이 쓰고, PSO만 그리는 방식별로 하나씩 둔다.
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
        // [주의] 루트 시그니처를 다시 지정하면 루트 CBV 바인딩이 지워진다. Bind 다음에 상수를 다시 넣어야 한다
        void Bind(ID3D12GraphicsCommandList* commandList, ScenePipelineKind kind);

    private:
        bool CreateRootSignature();
        bool CreatePipelineState(ID3DBlob* vertexShader, ID3DBlob* pixelShader, bool wireframe,
                                 const wchar_t* name, ComPtr<ID3D12PipelineState>& outPipelineState);
        bool CompileShader(const std::wstring& path, const char* entryPoint, const char* target,
                           ComPtr<ID3DBlob>& outBlob);

        DX12Device& m_device;
        ComPtr<ID3D12RootSignature> m_rootSignature;
        ComPtr<ID3D12PipelineState> m_litPipelineState;
        ComPtr<ID3D12PipelineState> m_litInstancedPipelineState;
        ComPtr<ID3D12PipelineState> m_highlightPipelineState;
    };
}
