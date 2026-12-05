#include "DepthViewPass.h"

#include "DX12Device.h"
#include "ShaderCompiler.h"

#include "Core/Log.h"

#include <d3dx12.h>

namespace le::renderer
{
    const wchar_t* kDepthViewShaderFileName = L"DepthView.hlsl";

    // 루트 시그니처 파라미터 번호. DepthView.hlsl의 register와 맞춘다
    const UINT kDepthRootParamConstants = 0; // b0: near, far, maxDistance, mode, targetWidth, targetHeight (루트 상수 6개)
    const UINT kDepthRootParamTexture = 1;   // t0: 깊이 텍스처 (디스크립터 테이블)
    const UINT kDepthConstantCount = 6;
    // DepthView.hlsl의 mode 값
    const float kModeSceneDepth = 0.0f;
    const float kModeShadowMap = 1.0f;

    DepthViewPass::DepthViewPass(DX12Device& device)
        : m_device(device)
    {
    }

    bool DepthViewPass::Init(const std::wstring& shaderDirectory)
    {
        // 1. 루트 시그니처
        if (!CreateRootSignature())
        {
            return false;
        }

        // 2. 셰이더
        std::wstring shaderPath = shaderDirectory + kDepthViewShaderFileName;
        ComPtr<ID3DBlob> vertexShader;
        ComPtr<ID3DBlob> pixelShader;
        if (!CompileShaderFromFile(shaderPath, "VSFullscreen", "vs_5_1", vertexShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "PSDepthView", "ps_5_1", pixelShader))
        {
            return false;
        }

        // 3. PSO: 정점 입력 없음, 깊이 검사 / 쓰기 없음, 컬링 없음 (삼각형 하나라 감기 순서를 신경 쓰지 않으려고)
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
        desc.RTVFormats[0] = kSceneColorFormat;
        desc.DSVFormat = DXGI_FORMAT_UNKNOWN; // 깊이 버퍼를 묶지 않는다
        desc.SampleDesc.Count = 1;

        HRESULT hr = m_device.GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&m_pipelineState));
        if (FAILED(hr))
        {
            core::Log::Error("깊이 보기 PSO 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        m_pipelineState->SetName(L"DepthViewPSO");

        core::Log::Info("깊이 보기 패스 생성 완료");
        return true;
    }

    void DepthViewPass::Shutdown()
    {
        m_pipelineState.Reset();
        m_rootSignature.Reset();
    }

    void DepthViewPass::Draw(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE depthSrv,
                             float nearPlane, float farPlane, float maxDistance)
    {
        float constants[kDepthConstantCount] = { nearPlane, farPlane, maxDistance, kModeSceneDepth, 0.0f, 0.0f };
        DrawWithConstants(commandList, depthSrv, constants);
    }

    void DepthViewPass::DrawShadowMap(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE shadowMapSrv,
                                      uint32_t targetWidth, uint32_t targetHeight)
    {
        float constants[kDepthConstantCount] = { 0.0f, 0.0f, 0.0f, kModeShadowMap,
                                                 static_cast<float>(targetWidth), static_cast<float>(targetHeight) };
        DrawWithConstants(commandList, shadowMapSrv, constants);
    }

    void DepthViewPass::DrawWithConstants(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE textureSrv,
                                          const float* constants)
    {
        commandList->SetGraphicsRootSignature(m_rootSignature.Get());
        commandList->SetPipelineState(m_pipelineState.Get());
        commandList->SetGraphicsRoot32BitConstants(kDepthRootParamConstants, kDepthConstantCount, constants, 0);
        commandList->SetGraphicsRootDescriptorTable(kDepthRootParamTexture, textureSrv);
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        // 정점 버퍼 없이 정점 3개 (셰이더가 SV_VertexID로 위치를 만든다)
        commandList->DrawInstanced(3, 1, 0, 0);
    }

    bool DepthViewPass::CreateRootSignature()
    {
        // b0은 값이 4개뿐이라 상수 버퍼 대신 루트 상수로 바로 넣는다
        // t0은 텍스처라서 루트 SRV로 넘길 수 없고(버퍼만 가능) 디스크립터 테이블을 쓴다
        CD3DX12_DESCRIPTOR_RANGE textureRange;
        textureRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        CD3DX12_ROOT_PARAMETER parameters[2];
        parameters[kDepthRootParamConstants].InitAsConstants(kDepthConstantCount, 0, 0, D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kDepthRootParamTexture].InitAsDescriptorTable(1, &textureRange, D3D12_SHADER_VISIBILITY_PIXEL);

        CD3DX12_ROOT_SIGNATURE_DESC desc;
        desc.Init(2, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE);

        ComPtr<ID3DBlob> serialized;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &errors);
        if (FAILED(hr))
        {
            if (errors != nullptr)
            {
                core::Log::Error("깊이 보기 루트 시그니처 직렬화 실패: %s",
                                 static_cast<const char*>(errors->GetBufferPointer()));
            }
            return false;
        }

        LE_HR(m_device.GetDevice()->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(),
                                                       IID_PPV_ARGS(&m_rootSignature)));
        m_rootSignature->SetName(L"DepthViewRootSignature");
        return true;
    }
}
