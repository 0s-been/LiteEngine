#include "ScenePipeline.h"

#include "DX12Device.h"

#include "Core/Log.h"

#include <d3dcompiler.h>
#include <d3dx12.h>

namespace le::renderer
{
    const wchar_t* kMeshShaderFileName = L"Mesh.hlsl";
    // 하이라이트 선을 면보다 앞으로 당기는 양. 직접 보면서 선이 끊기지 않는 값으로 정했다
    const INT kHighlightDepthBias = -1000;
    const FLOAT kHighlightSlopeDepthBias = -1.0f;

    // 로그에 쓰려고 wstring 경로를 UTF-8 문자열로 바꾼다
    static std::string ToUtf8(const std::wstring& text)
    {
        if (text.empty())
        {
            return std::string();
        }

        int size = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                                       nullptr, 0, nullptr, nullptr);
        std::string result(static_cast<size_t>(size), '\0');
        WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()),
                            &result[0], size, nullptr, nullptr);
        return result;
    }

    ScenePipeline::ScenePipeline(DX12Device& device)
        : m_device(device)
    {
    }

    bool ScenePipeline::Init(const std::wstring& shaderDirectory)
    {
        // 1. 루트 시그니처
        if (!CreateRootSignature())
        {
            return false;
        }

        // 2. 셰이더 컴파일 (SM 5.1). 정점 셰이더 둘(일반, 인스턴싱), 픽셀 셰이더 둘(조명, 단색)
        std::wstring shaderPath = shaderDirectory + kMeshShaderFileName;
        ComPtr<ID3DBlob> vertexShader;
        ComPtr<ID3DBlob> instancedVertexShader;
        ComPtr<ID3DBlob> litPixelShader;
        ComPtr<ID3DBlob> unlitPixelShader;
        if (!CompileShader(shaderPath, "VSMain", "vs_5_1", vertexShader))
        {
            return false;
        }
        if (!CompileShader(shaderPath, "VSInstanced", "vs_5_1", instancedVertexShader))
        {
            return false;
        }
        if (!CompileShader(shaderPath, "PSMain", "ps_5_1", litPixelShader))
        {
            return false;
        }
        if (!CompileShader(shaderPath, "PSUnlit", "ps_5_1", unlitPixelShader))
        {
            return false;
        }

        // 3. PSO 세 개
        if (!CreatePipelineState(vertexShader.Get(), litPixelShader.Get(), false, L"MeshLitPSO", m_litPipelineState))
        {
            return false;
        }
        if (!CreatePipelineState(instancedVertexShader.Get(), litPixelShader.Get(), false, L"MeshLitInstancedPSO",
                                 m_litInstancedPipelineState))
        {
            return false;
        }
        if (!CreatePipelineState(vertexShader.Get(), unlitPixelShader.Get(), true, L"MeshHighlightPSO",
                                 m_highlightPipelineState))
        {
            return false;
        }

        core::Log::Info("메시 파이프라인 생성 완료");
        return true;
    }

    bool ScenePipeline::CreatePipelineState(ID3DBlob* vertexShader, ID3DBlob* pixelShader, bool wireframe,
                                            const wchar_t* name, ComPtr<ID3D12PipelineState>& outPipelineState)
    {
        // 1. 입력 레이아웃: core::Vertex { Vec3 position; Vec3 normal; } 와 같은 배치
        D3D12_INPUT_ELEMENT_DESC inputLayout[2] =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        };

        // 2. 래스터라이저 기본값: 뒷면 컬링, FrontCounterClockwise = FALSE (시계 방향이 앞면). 프로젝트 규칙과 같다
        CD3DX12_RASTERIZER_DESC rasterizer(D3D12_DEFAULT);
        CD3DX12_DEPTH_STENCIL_DESC depthStencil(D3D12_DEFAULT);
        if (wireframe)
        {
            // 하이라이트: 선으로 그리고, 이미 그려진 같은 면보다 살짝 앞으로 당겨서 면에 묻히지 않게 한다
            // (depth bias는 음수면 카메라 쪽으로 당긴다. 깊이는 쓰지 않아서 다른 것을 가리지 않는다)
            rasterizer.FillMode = D3D12_FILL_MODE_WIREFRAME;
            rasterizer.DepthBias = kHighlightDepthBias;
            rasterizer.SlopeScaledDepthBias = kHighlightSlopeDepthBias;
            depthStencil.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
            depthStencil.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        }

        // 3. PSO
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
        desc.pRootSignature = m_rootSignature.Get();
        desc.VS = CD3DX12_SHADER_BYTECODE(vertexShader);
        desc.PS = CD3DX12_SHADER_BYTECODE(pixelShader);
        desc.InputLayout.pInputElementDescs = inputLayout;
        desc.InputLayout.NumElements = 2;
        desc.RasterizerState = rasterizer;
        desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
        desc.DepthStencilState = depthStencil;
        desc.SampleMask = UINT_MAX;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = kSceneColorFormat;
        desc.DSVFormat = kSceneDepthFormat;
        desc.SampleDesc.Count = 1;

        HRESULT hr = m_device.GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&outPipelineState));
        if (FAILED(hr))
        {
            core::Log::Error("PSO 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        outPipelineState->SetName(name);
        return true;
    }

    void ScenePipeline::Shutdown()
    {
        m_highlightPipelineState.Reset();
        m_litInstancedPipelineState.Reset();
        m_litPipelineState.Reset();
        m_rootSignature.Reset();
    }

    void ScenePipeline::Bind(ID3D12GraphicsCommandList* commandList, ScenePipelineKind kind)
    {
        commandList->SetGraphicsRootSignature(m_rootSignature.Get());
        if (kind == ScenePipelineKind::Highlight)
        {
            commandList->SetPipelineState(m_highlightPipelineState.Get());
        }
        else if (kind == ScenePipelineKind::LitInstanced)
        {
            commandList->SetPipelineState(m_litInstancedPipelineState.Get());
        }
        else
        {
            commandList->SetPipelineState(m_litPipelineState.Get());
        }
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }

    bool ScenePipeline::CreateRootSignature()
    {
        // b0, b1은 루트 CBV, t0은 루트 SRV (디스크립터 테이블 없이 GPU 주소를 바로 넘긴다)
        // [설계] StructuredBuffer는 루트 SRV로 넘길 수 있어서, 인스턴스 배열용 디스크립터를 따로 만들지 않았다
        CD3DX12_ROOT_PARAMETER parameters[3];
        parameters[kRootParamFrameConstants].InitAsConstantBufferView(0);
        parameters[kRootParamObjectConstants].InitAsConstantBufferView(1);
        parameters[kRootParamInstances].InitAsShaderResourceView(0);

        CD3DX12_ROOT_SIGNATURE_DESC desc;
        desc.Init(3, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

        ComPtr<ID3DBlob> serialized;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &errors);
        if (FAILED(hr))
        {
            if (errors != nullptr)
            {
                core::Log::Error("루트 시그니처 직렬화 실패: %s", static_cast<const char*>(errors->GetBufferPointer()));
            }
            return false;
        }

        LE_HR(m_device.GetDevice()->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(),
                                                       IID_PPV_ARGS(&m_rootSignature)));
        m_rootSignature->SetName(L"MeshRootSignature");
        return true;
    }

    bool ScenePipeline::CompileShader(const std::wstring& path, const char* entryPoint, const char* target,
                                      ComPtr<ID3DBlob>& outBlob)
    {
        UINT flags = D3DCOMPILE_ENABLE_STRICTNESS;
#ifdef _DEBUG
        // 디버그 빌드에서는 PIX / RenderDoc에서 셰이더 코드를 보기 쉽게 최적화를 끈다
        flags |= D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION;
#endif

        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3DCompileFromFile(path.c_str(), nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
                                        entryPoint, target, flags, 0, &outBlob, &errors);

        // 컴파일 에러 / 경고 메시지는 Console에 그대로 출력한다
        if (errors != nullptr)
        {
            const char* message = static_cast<const char*>(errors->GetBufferPointer());
            if (FAILED(hr))
            {
                core::Log::Error("셰이더 컴파일 실패 (%s, %s):\n%s", entryPoint, target, message);
            }
            else
            {
                core::Log::Warn("셰이더 컴파일 경고 (%s, %s):\n%s", entryPoint, target, message);
            }
        }

        if (FAILED(hr))
        {
            if (errors == nullptr)
            {
                // 에러 메시지가 없으면 대부분 파일을 못 찾은 경우다
                core::Log::Error("셰이더 파일을 열 수 없습니다: %s (hr = 0x%08X)",
                                 ToUtf8(path).c_str(), static_cast<unsigned int>(hr));
            }
            return false;
        }
        return true;
    }
}
