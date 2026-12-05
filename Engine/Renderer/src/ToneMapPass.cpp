#include "ToneMapPass.h"

#include "DX12Device.h"
#include "ShaderCompiler.h"

#include "Core/Log.h"

#include <cmath>
#include <d3dx12.h>

namespace le::renderer
{
    const wchar_t* kToneMapShaderFileName = L"ToneMap.hlsl";

    // 루트 시그니처 파라미터 번호. ToneMap.hlsl의 register와 맞춘다
    const UINT kToneMapRootParamConstants = 0; // b0: exposureScale, toneMapping, passthrough, gammaCorrection (루트 상수 4개)
    const UINT kToneMapRootParamTexture = 1;   // t0: HDR 씬 컬러 (디스크립터 테이블)
    const UINT kToneMapConstantCount = 4;

    ToneMapPass::ToneMapPass(DX12Device& device)
        : m_device(device)
    {
    }

    bool ToneMapPass::Init(const std::wstring& shaderDirectory)
    {
        // 1. 루트 시그니처
        if (!CreateRootSignature())
        {
            return false;
        }

        // 2. 셰이더
        std::wstring shaderPath = shaderDirectory + kToneMapShaderFileName;
        ComPtr<ID3DBlob> vertexShader;
        ComPtr<ID3DBlob> pixelShader;
        if (!CompileShaderFromFile(shaderPath, "VSFullscreen", "vs_5_1", vertexShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "PSToneMap", "ps_5_1", pixelShader))
        {
            return false;
        }

        // 3. PSO: 정점 입력 없음, 깊이 없음, 컬링 없음. 표시용 텍스처는 1x라서 MSAA PSO는 필요 없다
        CD3DX12_RASTERIZER_DESC rasterizer(D3D12_DEFAULT);
        rasterizer.CullMode = D3D12_CULL_MODE_NONE;
        CD3DX12_DEPTH_STENCIL_DESC depthStencil(D3D12_DEFAULT);
        depthStencil.DepthEnable = FALSE;
        depthStencil.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;

        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
        desc.pRootSignature = m_rootSignature.Get();
        desc.VS = CD3DX12_SHADER_BYTECODE(vertexShader.Get());
        desc.PS = CD3DX12_SHADER_BYTECODE(pixelShader.Get());
        desc.InputLayout.pInputElementDescs = nullptr;
        desc.InputLayout.NumElements = 0;
        desc.RasterizerState = rasterizer;
        desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
        desc.DepthStencilState = depthStencil;
        desc.SampleMask = UINT_MAX;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = kSceneDisplayFormat;
        desc.DSVFormat = DXGI_FORMAT_UNKNOWN;
        desc.SampleDesc.Count = 1;

        HRESULT hr = m_device.GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&m_pipelineState));
        if (FAILED(hr))
        {
            core::Log::Error("톤 매핑 PSO 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        m_pipelineState->SetName(L"ToneMapPSO");

        core::Log::Info("톤 매핑 패스 생성 완료");
        return true;
    }

    void ToneMapPass::Shutdown()
    {
        m_pipelineState.Reset();
        m_rootSignature.Reset();
    }

    void ToneMapPass::Draw(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE hdrColorSrv,
                           float exposure, bool toneMapping, bool gammaCorrection, bool passthrough)
    {
        // 1. 노출 EV → 곱할 배율 (EV +1 = 두 배). 셰이더에서 매 픽셀 pow를 하지 않으려고 여기서 한 번 계산한다
        float constants[kToneMapConstantCount];
        constants[0] = std::pow(2.0f, exposure);
        constants[1] = toneMapping ? 1.0f : 0.0f;
        constants[2] = passthrough ? 1.0f : 0.0f;
        constants[3] = gammaCorrection ? 1.0f : 0.0f;

        // 2. 그리기
        commandList->SetGraphicsRootSignature(m_rootSignature.Get());
        commandList->SetPipelineState(m_pipelineState.Get());
        commandList->SetGraphicsRoot32BitConstants(kToneMapRootParamConstants, kToneMapConstantCount, constants, 0);
        commandList->SetGraphicsRootDescriptorTable(kToneMapRootParamTexture, hdrColorSrv);
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        // 정점 버퍼 없이 정점 3개 (셰이더가 SV_VertexID로 화면을 덮는 삼각형을 만든다)
        commandList->DrawInstanced(3, 1, 0, 0);
    }

    bool ToneMapPass::CreateRootSignature()
    {
        CD3DX12_DESCRIPTOR_RANGE textureRange;
        textureRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        // 값이 몇 개뿐이라 상수 버퍼 대신 루트 상수로 바로 넣는다 (DebugViewPass와 같은 방법)
        CD3DX12_ROOT_PARAMETER parameters[2];
        parameters[kToneMapRootParamConstants].InitAsConstants(kToneMapConstantCount, 0, 0,
                                                               D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kToneMapRootParamTexture].InitAsDescriptorTable(1, &textureRange, D3D12_SHADER_VISIBILITY_PIXEL);

        CD3DX12_ROOT_SIGNATURE_DESC desc;
        desc.Init(2, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE);

        ComPtr<ID3DBlob> serialized;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &errors);
        if (FAILED(hr))
        {
            if (errors != nullptr)
            {
                core::Log::Error("톤 매핑 루트 시그니처 직렬화 실패: %s",
                                 static_cast<const char*>(errors->GetBufferPointer()));
            }
            return false;
        }

        LE_HR(m_device.GetDevice()->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(),
                                                       IID_PPV_ARGS(&m_rootSignature)));
        m_rootSignature->SetName(L"ToneMapRootSignature");
        return true;
    }
}
