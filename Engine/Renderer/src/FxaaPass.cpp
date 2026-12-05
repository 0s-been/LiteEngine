#include "FxaaPass.h"

#include "DX12Device.h"
#include "ShaderCompiler.h"

#include "Core/Log.h"

#include <d3dx12.h>

namespace le::renderer
{
    const wchar_t* kFxaaShaderFileName = L"Fxaa.hlsl";

    // 루트 시그니처 파라미터 번호. Fxaa.hlsl의 register와 맞춘다
    const UINT kFxaaRootParamConstants = 0; // b0: 1 / 너비, 1 / 높이 (루트 상수 2개)
    const UINT kFxaaRootParamTexture = 1;   // t0: 톤 매핑 결과 (디스크립터 테이블)
    const UINT kFxaaConstantCount = 2;

    FxaaPass::FxaaPass(DX12Device& device, DescriptorAllocator& rtvAllocator, DescriptorAllocator& srvAllocator,
                       DeferredReleaseQueue& deferredRelease)
        : m_device(device)
        , m_input(device, rtvAllocator, srvAllocator, deferredRelease)
    {
    }

    bool FxaaPass::Init(const std::wstring& shaderDirectory)
    {
        // 1. 입력 텍스처: 톤 매핑 결과와 같은 8비트 포맷 (톤 매핑 PSO를 그대로 쓸 수 있게)
        const float clearColor[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        if (!m_input.Init(RenderTextureKind::Color, kSceneDisplayFormat, clearColor, L"FxaaInput"))
        {
            return false;
        }

        // 2. 루트 시그니처, PSO
        if (!CreateRootSignature())
        {
            return false;
        }
        if (!CreatePipelineState(shaderDirectory))
        {
            return false;
        }

        core::Log::Info("FXAA 패스 생성 완료");
        return true;
    }

    void FxaaPass::Shutdown()
    {
        m_input.Shutdown();
        m_pipelineState.Reset();
        m_rootSignature.Reset();
    }

    bool FxaaPass::Resize(uint32_t width, uint32_t height)
    {
        return m_input.Resize(width, height);
    }

    bool FxaaPass::IsReady() const
    {
        return m_input.IsReady();
    }

    void FxaaPass::BeginInput(ID3D12GraphicsCommandList* commandList)
    {
        // 1. 렌더 타깃 상태로 (지우기도 한다. 풀스크린 삼각형이 다 덮어서 꼭 필요하지는 않다)
        m_input.BeginWrite(commandList);
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_input.GetTargetView();
        commandList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);

        // 2. 뷰포트와 시저
        D3D12_VIEWPORT viewport = {};
        viewport.Width = static_cast<float>(m_input.GetWidth());
        viewport.Height = static_cast<float>(m_input.GetHeight());
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        commandList->RSSetViewports(1, &viewport);

        D3D12_RECT scissor = {};
        scissor.right = static_cast<LONG>(m_input.GetWidth());
        scissor.bottom = static_cast<LONG>(m_input.GetHeight());
        commandList->RSSetScissorRects(1, &scissor);
    }

    void FxaaPass::EndInput(ID3D12GraphicsCommandList* commandList)
    {
        m_input.EndWrite(commandList);
    }

    void FxaaPass::Draw(ID3D12GraphicsCommandList* commandList)
    {
        // 셰이더는 0 ~ 1 텍스처 좌표로 옆 픽셀을 읽어서 픽셀 하나 크기를 넘긴다
        float constants[kFxaaConstantCount];
        constants[0] = 1.0f / static_cast<float>(m_input.GetWidth());
        constants[1] = 1.0f / static_cast<float>(m_input.GetHeight());

        commandList->SetGraphicsRootSignature(m_rootSignature.Get());
        commandList->SetPipelineState(m_pipelineState.Get());
        commandList->SetGraphicsRoot32BitConstants(kFxaaRootParamConstants, kFxaaConstantCount, constants, 0);
        commandList->SetGraphicsRootDescriptorTable(kFxaaRootParamTexture, m_input.GetSrv());
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        commandList->DrawInstanced(3, 1, 0, 0);
    }

    bool FxaaPass::CreatePipelineState(const std::wstring& shaderDirectory)
    {
        std::wstring shaderPath = shaderDirectory + kFxaaShaderFileName;
        ComPtr<ID3DBlob> vertexShader;
        ComPtr<ID3DBlob> pixelShader;
        if (!CompileShaderFromFile(shaderPath, "VSFullscreen", "vs_5_1", vertexShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "PSFxaa", "ps_5_1", pixelShader))
        {
            return false;
        }

        // 정점 입력 없음, 깊이 없음, 컬링 없음. 출력은 표시용 텍스처 (1x)
        CD3DX12_RASTERIZER_DESC rasterizer(D3D12_DEFAULT);
        rasterizer.CullMode = D3D12_CULL_MODE_NONE;
        CD3DX12_DEPTH_STENCIL_DESC depthStencil(D3D12_DEFAULT);
        depthStencil.DepthEnable = FALSE;
        depthStencil.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;

        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
        desc.pRootSignature = m_rootSignature.Get();
        desc.VS = CD3DX12_SHADER_BYTECODE(vertexShader.Get());
        desc.PS = CD3DX12_SHADER_BYTECODE(pixelShader.Get());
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
            core::Log::Error("FXAA PSO 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        m_pipelineState->SetName(L"FxaaPSO");
        return true;
    }

    bool FxaaPass::CreateRootSignature()
    {
        CD3DX12_DESCRIPTOR_RANGE textureRange;
        textureRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        CD3DX12_ROOT_PARAMETER parameters[2];
        parameters[kFxaaRootParamConstants].InitAsConstants(kFxaaConstantCount, 0, 0, D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kFxaaRootParamTexture].InitAsDescriptorTable(1, &textureRange, D3D12_SHADER_VISIBILITY_PIXEL);

        // s0: 선형 보간 + CLAMP. FXAA는 픽셀 사이(반 픽셀 위치)를 읽어서 두 픽셀을 섞는다
        CD3DX12_STATIC_SAMPLER_DESC linearSampler(0, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
                                                  D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
        linearSampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        CD3DX12_ROOT_SIGNATURE_DESC desc;
        desc.Init(2, parameters, 1, &linearSampler, D3D12_ROOT_SIGNATURE_FLAG_NONE);

        ComPtr<ID3DBlob> serialized;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &errors);
        if (FAILED(hr))
        {
            if (errors != nullptr)
            {
                core::Log::Error("FXAA 루트 시그니처 직렬화 실패: %s", static_cast<const char*>(errors->GetBufferPointer()));
            }
            return false;
        }

        LE_HR(m_device.GetDevice()->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(),
                                                       IID_PPV_ARGS(&m_rootSignature)));
        m_rootSignature->SetName(L"FxaaRootSignature");
        return true;
    }
}
