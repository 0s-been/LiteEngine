#include "DebugViewPass.h"

#include "DX12Device.h"
#include "ShaderCompiler.h"

#include "Core/Log.h"

#include <d3dx12.h>

namespace le::renderer
{
    const wchar_t* kDebugViewShaderFileName = L"DebugView.hlsl";

    // 루트 시그니처 파라미터 번호. DebugView.hlsl의 register와 맞춘다
    const UINT kDebugRootParamConstants = 0; // b0: near, far, maxDistance, mode, targetWidth, targetHeight (루트 상수 6개)
    const UINT kDebugRootParamTexture = 1;   // t0: 깊이 텍스처 (디스크립터 테이블)
    const UINT kDebugConstantCount = 6;
    // DebugView.hlsl의 mode 값
    const float kModeSceneDepth = 0.0f;
    const float kModeShadowMap = 1.0f;
    const float kModeNormal = 2.0f;
    const float kModeAo = 3.0f;

    DebugViewPass::DebugViewPass(DX12Device& device)
        : m_device(device)
        , m_msaa(false)
    {
    }

    bool DebugViewPass::Init(const std::wstring& shaderDirectory)
    {
        // 1. 루트 시그니처
        if (!CreateRootSignature())
        {
            return false;
        }

        // 2. 셰이더
        std::wstring shaderPath = shaderDirectory + kDebugViewShaderFileName;
        ComPtr<ID3DBlob> vertexShader;
        ComPtr<ID3DBlob> pixelShader;
        ComPtr<ID3DBlob> shadowPixelShader;
        if (!CompileShaderFromFile(shaderPath, "VSFullscreen", "vs_5_1", vertexShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "PSDebugView", "ps_5_1", pixelShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "PSShadowMapView", "ps_5_1", shadowPixelShader))
        {
            return false;
        }

        // 3. PSO: 정점 입력 없음, 깊이 검사 / 쓰기 없음, 컬링 없음 (삼각형 하나라 감기 순서를 신경 쓰지 않으려고)
        //    DSV 포맷은 씬 깊이와 같게 둔다. 씬 깊이가 묶인 채로 그려도 되게 (검사는 꺼서 깊이에 영향이 없다)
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
        desc.DSVFormat = kSceneDepthFormat;

        // 씬 뷰가 1x일 때와 4x MSAA일 때 PSO를 하나씩 (샘플 수만 다르다)
        UINT sampleCounts[2] = { 1, kSceneMsaaSampleCount };
        for (int i = 0; i < 2; ++i)
        {
            desc.SampleDesc.Count = sampleCounts[i];
            HRESULT hr = m_device.GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&m_pipelineState[i]));
            if (FAILED(hr))
            {
                core::Log::Error("디버그 화면 PSO 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
                return false;
            }
            m_pipelineState[i]->SetName(L"DebugViewPSO");
        }

        // 섀도우맵 보기 PSO: 픽셀 셰이더만 다르다
        desc.PS = CD3DX12_SHADER_BYTECODE(shadowPixelShader.Get());
        for (int i = 0; i < 2; ++i)
        {
            desc.SampleDesc.Count = sampleCounts[i];
            HRESULT hr = m_device.GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&m_shadowPipelineState[i]));
            if (FAILED(hr))
            {
                core::Log::Error("섀도우맵 보기 PSO 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
                return false;
            }
            m_shadowPipelineState[i]->SetName(L"DebugViewShadowMapPSO");
        }

        core::Log::Info("디버그 화면 패스 생성 완료");
        return true;
    }

    void DebugViewPass::SetMsaa(bool msaa)
    {
        m_msaa = msaa;
    }

    void DebugViewPass::Shutdown()
    {
        m_pipelineState[0].Reset();
        m_pipelineState[1].Reset();
        m_shadowPipelineState[0].Reset();
        m_shadowPipelineState[1].Reset();
        m_rootSignature.Reset();
    }

    void DebugViewPass::DrawSceneDepth(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE depthSrv,
                                       float nearPlane, float farPlane, float maxDistance)
    {
        float constants[kDebugConstantCount] = { nearPlane, farPlane, maxDistance, kModeSceneDepth, 0.0f, 0.0f };
        DrawWithConstants(commandList, depthSrv, constants, false);
    }

    void DebugViewPass::DrawShadowMap(ID3D12GraphicsCommandList* commandList,
                                      D3D12_GPU_DESCRIPTOR_HANDLE shadowMapArraySrv, uint32_t cascadeCount,
                                      uint32_t targetWidth, uint32_t targetHeight)
    {
        // 첫 칸(nearPlane 자리)에 장 수를 넣는다
        float constants[kDebugConstantCount] = { static_cast<float>(cascadeCount), 0.0f, 0.0f, kModeShadowMap,
                                                 static_cast<float>(targetWidth), static_cast<float>(targetHeight) };
        DrawWithConstants(commandList, shadowMapArraySrv, constants, true);
    }

    void DebugViewPass::DrawNormal(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE normalSrv)
    {
        float constants[kDebugConstantCount] = { 0.0f, 0.0f, 0.0f, kModeNormal, 0.0f, 0.0f };
        DrawWithConstants(commandList, normalSrv, constants, false);
    }

    void DebugViewPass::DrawAo(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE aoSrv)
    {
        float constants[kDebugConstantCount] = { 0.0f, 0.0f, 0.0f, kModeAo, 0.0f, 0.0f };
        DrawWithConstants(commandList, aoSrv, constants, false);
    }

    void DebugViewPass::DrawWithConstants(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE textureSrv,
                                          const float* constants, bool shadowMap)
    {
        commandList->SetGraphicsRootSignature(m_rootSignature.Get());
        int psoIndex = 0;
        if (m_msaa)
        {
            psoIndex = 1;
        }
        if (shadowMap)
        {
            commandList->SetPipelineState(m_shadowPipelineState[psoIndex].Get());
        }
        else
        {
            commandList->SetPipelineState(m_pipelineState[psoIndex].Get());
        }
        commandList->SetGraphicsRoot32BitConstants(kDebugRootParamConstants, kDebugConstantCount, constants, 0);
        commandList->SetGraphicsRootDescriptorTable(kDebugRootParamTexture, textureSrv);
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        // 정점 버퍼 없이 정점 3개 (셰이더가 SV_VertexID로 위치를 만든다)
        commandList->DrawInstanced(3, 1, 0, 0);
    }

    bool DebugViewPass::CreateRootSignature()
    {
        // b0은 값이 4개뿐이라 상수 버퍼 대신 루트 상수로 바로 넣는다
        // t0은 텍스처라서 루트 SRV로 넘길 수 없고(버퍼만 가능) 디스크립터 테이블을 쓴다
        CD3DX12_DESCRIPTOR_RANGE textureRange;
        textureRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        CD3DX12_ROOT_PARAMETER parameters[2];
        parameters[kDebugRootParamConstants].InitAsConstants(kDebugConstantCount, 0, 0, D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kDebugRootParamTexture].InitAsDescriptorTable(1, &textureRange, D3D12_SHADER_VISIBILITY_PIXEL);

        CD3DX12_ROOT_SIGNATURE_DESC desc;
        desc.Init(2, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE);

        ComPtr<ID3DBlob> serialized;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &errors);
        if (FAILED(hr))
        {
            if (errors != nullptr)
            {
                core::Log::Error("디버그 화면 루트 시그니처 직렬화 실패: %s",
                                 static_cast<const char*>(errors->GetBufferPointer()));
            }
            return false;
        }

        LE_HR(m_device.GetDevice()->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(),
                                                       IID_PPV_ARGS(&m_rootSignature)));
        m_rootSignature->SetName(L"DebugViewRootSignature");
        return true;
    }
}
