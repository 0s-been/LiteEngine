#include "ScenePipeline.h"

#include "DX12Device.h"

#include "Core/Log.h"

#include <d3dcompiler.h>
#include <d3dx12.h>

namespace le::renderer
{
    const wchar_t* kMeshShaderFileName = L"Mesh.hlsl";
    const DXGI_FORMAT kSceneColorTargetFormat = DXGI_FORMAT_R8G8B8A8_UNORM; // SceneViewTarget과 같아야 한다
    const DXGI_FORMAT kSceneDepthTargetFormat = DXGI_FORMAT_D32_FLOAT;      // SceneViewTarget과 같아야 한다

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

        // 2. 셰이더 컴파일 (SM 5.1)
        std::wstring shaderPath = shaderDirectory + kMeshShaderFileName;
        ComPtr<ID3DBlob> vertexShader;
        ComPtr<ID3DBlob> pixelShader;
        if (!CompileShader(shaderPath, "VSMain", "vs_5_1", vertexShader))
        {
            return false;
        }
        if (!CompileShader(shaderPath, "PSMain", "ps_5_1", pixelShader))
        {
            return false;
        }

        // 3. 입력 레이아웃: core::Vertex { Vec3 position; Vec3 normal; } 와 같은 배치
        D3D12_INPUT_ELEMENT_DESC inputLayout[2] =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        };

        // 4. PSO
        //    래스터라이저 기본값: 뒷면 컬링, FrontCounterClockwise = FALSE (시계 방향이 앞면). 프로젝트 규칙과 같다
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
        desc.pRootSignature = m_rootSignature.Get();
        desc.VS = CD3DX12_SHADER_BYTECODE(vertexShader.Get());
        desc.PS = CD3DX12_SHADER_BYTECODE(pixelShader.Get());
        desc.InputLayout.pInputElementDescs = inputLayout;
        desc.InputLayout.NumElements = 2;
        desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
        desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
        desc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
        desc.SampleMask = UINT_MAX;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = kSceneColorTargetFormat;
        desc.DSVFormat = kSceneDepthTargetFormat;
        desc.SampleDesc.Count = 1;

        HRESULT hr = m_device.GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&m_pipelineState));
        if (FAILED(hr))
        {
            core::Log::Error("PSO 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        m_pipelineState->SetName(L"MeshPSO");

        core::Log::Info("메시 파이프라인 생성 완료");
        return true;
    }

    void ScenePipeline::Shutdown()
    {
        m_pipelineState.Reset();
        m_rootSignature.Reset();
    }

    void ScenePipeline::Bind(ID3D12GraphicsCommandList* commandList)
    {
        commandList->SetGraphicsRootSignature(m_rootSignature.Get());
        commandList->SetPipelineState(m_pipelineState.Get());
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    }

    bool ScenePipeline::CreateRootSignature()
    {
        // b0, b1 둘 다 루트 CBV (디스크립터 테이블 없이 GPU 주소를 바로 넘긴다)
        CD3DX12_ROOT_PARAMETER parameters[2];
        parameters[kRootParamFrameConstants].InitAsConstantBufferView(0);
        parameters[kRootParamObjectConstants].InitAsConstantBufferView(1);

        CD3DX12_ROOT_SIGNATURE_DESC desc;
        desc.Init(2, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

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
