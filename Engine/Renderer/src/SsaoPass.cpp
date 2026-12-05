#include "SsaoPass.h"

#include "DX12Device.h"
#include "DeferredReleaseQueue.h"
#include "DescriptorAllocator.h"
#include "FrameConstants.h"
#include "ShaderCompiler.h"

#include "Core/Log.h"

#include <d3dx12.h>

#include <cstdint>

namespace le::renderer
{
    const wchar_t* kSsaoShaderFileName = L"Ssao.hlsl";

    // 루트 시그니처 파라미터 번호. Ssao.hlsl의 register와 맞춘다
    const UINT kSsaoRootParamConstants = 0; // b0: SsaoConstantData (상수 버퍼)
    const UINT kSsaoRootParamInput0 = 1;    // t0: SSAO는 깊이, 블러는 AO
    const UINT kSsaoRootParamInput1 = 2;    // t1: 노멀 (SSAO만)
    const UINT kSsaoRootParamNoise = 3;     // t2: 노이즈 (SSAO만)

    const uint32_t kSsaoKernelSize = 16;
    const uint32_t kNoiseSize = 4;          // 노이즈 텍스처 한 변. 블러 크기와 같아야 얼룩이 깨끗하게 지워진다
    const DXGI_FORMAT kAoFormat = DXGI_FORMAT_R8_UNORM;

    // Ssao.hlsl의 SsaoConstants와 배치가 같아야 한다 (16바이트 단위)
    struct SsaoConstantData
    {
        core::Mat4 projection;         // 전치해서 넣는다
        float kernel[kSsaoKernelSize][4];
        float nearPlane;
        float farPlane;
        float radius;
        float intensity;
        float targetWidth;
        float targetHeight;
        float padding[2];
    };
    static_assert(sizeof(SsaoConstantData) == 64 + 256 + 32, "Ssao.hlsl의 SsaoConstants 크기와 달라졌습니다");

    // 0 ~ 1 사이의 의사 난수. 실행할 때마다 같은 값이 나와서 화면이 매번 같다 (std::rand는 시드 관리가 번거롭다)
    static float NextRandom(uint32_t& state)
    {
        // 선형 합동 생성기 (Numerical Recipes의 상수)
        state = state * 1664525u + 1013904223u;
        return static_cast<float>(state >> 8) / 16777216.0f;
    }

    static uint8_t ToUnorm8(float value)
    {
        // -1 ~ 1 → 0 ~ 255
        float unorm = value * 0.5f + 0.5f;
        if (unorm < 0.0f)
        {
            unorm = 0.0f;
        }
        if (unorm > 1.0f)
        {
            unorm = 1.0f;
        }
        return static_cast<uint8_t>(unorm * 255.0f + 0.5f);
    }

    SsaoPass::SsaoPass(DX12Device& device, DescriptorAllocator& rtvAllocator, DescriptorAllocator& srvAllocator,
                       DeferredReleaseQueue& deferredRelease)
        : m_device(device)
        , m_srvAllocator(srvAllocator)
        , m_deferredRelease(deferredRelease)
        , m_ao(device, rtvAllocator, srvAllocator, deferredRelease)
        , m_blurredAo(device, rtvAllocator, srvAllocator, deferredRelease)
        , m_noiseSrvIndex(0)
        , m_hasNoiseSrv(false)
        , m_noiseFailed(false)
    {
    }

    bool SsaoPass::Init(const std::wstring& shaderDirectory)
    {
        // 1. AO 텍스처 두 장. 1(안 가려짐)로 지운다
        const float aoClear[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        if (!m_ao.Init(RenderTextureKind::Color, kAoFormat, aoClear, L"SsaoRaw"))
        {
            return false;
        }
        if (!m_blurredAo.Init(RenderTextureKind::Color, kAoFormat, aoClear, L"SsaoBlurred"))
        {
            return false;
        }

        // 2. 루트 시그니처, PSO, 샘플 커널
        if (!CreateRootSignature())
        {
            return false;
        }
        if (!CreatePipelineStates(shaderDirectory))
        {
            return false;
        }
        BuildKernel();

        core::Log::Info("SSAO 패스 생성 완료");
        return true;
    }

    void SsaoPass::Shutdown()
    {
        if (m_hasNoiseSrv)
        {
            m_srvAllocator.Free(m_noiseSrvIndex);
            m_hasNoiseSrv = false;
        }
        m_noise.Release();
        m_blurredAo.Shutdown();
        m_ao.Shutdown();
        m_blurPipelineState.Reset();
        m_ssaoPipelineState.Reset();
        m_rootSignature.Reset();
    }

    bool SsaoPass::Resize(uint32_t width, uint32_t height)
    {
        if (!m_ao.Resize(width, height))
        {
            return false;
        }
        return m_blurredAo.Resize(width, height);
    }

    bool SsaoPass::IsReady() const
    {
        return m_ao.IsReady() && m_blurredAo.IsReady();
    }

    void SsaoPass::Draw(ID3D12GraphicsCommandList* commandList, FrameConstants& frameConstants,
                        D3D12_GPU_DESCRIPTOR_HANDLE depthSrv, D3D12_GPU_DESCRIPTOR_HANDLE normalSrv,
                        const core::Mat4& projection, float nearPlane, float farPlane, float radius, float intensity)
    {
        // 1. 노이즈 텍스처가 없으면 만든다 (복사 명령이 이 커맨드 리스트에 같이 들어간다)
        if (!m_noise.IsValid())
        {
            if (m_noiseFailed)
            {
                return;
            }
            if (!CreateNoiseTexture(commandList))
            {
                m_noiseFailed = true;
                return;
            }
        }

        // 2. 상수
        SsaoConstantData data = {};
        data.projection = core::Mat4::Transpose(projection);
        for (uint32_t i = 0; i < kSsaoKernelSize; ++i)
        {
            data.kernel[i][0] = m_kernel[i].x;
            data.kernel[i][1] = m_kernel[i].y;
            data.kernel[i][2] = m_kernel[i].z;
            data.kernel[i][3] = 0.0f;
        }
        data.nearPlane = nearPlane;
        data.farPlane = farPlane;
        data.radius = radius;
        data.intensity = intensity;
        data.targetWidth = static_cast<float>(m_ao.GetWidth());
        data.targetHeight = static_cast<float>(m_ao.GetHeight());
        uint64_t constantAddress = frameConstants.Push(&data, sizeof(data));
        if (constantAddress == 0)
        {
            return;
        }

        commandList->SetGraphicsRootSignature(m_rootSignature.Get());
        commandList->SetGraphicsRootConstantBufferView(kSsaoRootParamConstants, constantAddress);
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        // 3. SSAO: 깊이 + 노멀 + 노이즈 → m_ao
        m_ao.BeginWrite(commandList);
        commandList->SetPipelineState(m_ssaoPipelineState.Get());
        commandList->SetGraphicsRootDescriptorTable(kSsaoRootParamInput0, depthSrv);
        commandList->SetGraphicsRootDescriptorTable(kSsaoRootParamInput1, normalSrv);
        commandList->SetGraphicsRootDescriptorTable(kSsaoRootParamNoise, m_srvAllocator.GetGpuHandle(m_noiseSrvIndex));
        DrawFullscreen(commandList, m_ao);
        m_ao.EndWrite(commandList);

        // 4. 블러: m_ao → m_blurredAo (t0만 바꿔서 같은 루트 시그니처를 쓴다)
        m_blurredAo.BeginWrite(commandList);
        commandList->SetPipelineState(m_blurPipelineState.Get());
        commandList->SetGraphicsRootDescriptorTable(kSsaoRootParamInput0, m_ao.GetSrv());
        DrawFullscreen(commandList, m_blurredAo);
        m_blurredAo.EndWrite(commandList);
    }

    D3D12_GPU_DESCRIPTOR_HANDLE SsaoPass::GetResultSrv() const
    {
        return m_blurredAo.GetSrv();
    }

    void SsaoPass::DrawFullscreen(ID3D12GraphicsCommandList* commandList, RenderTexture& target)
    {
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = target.GetTargetView();
        commandList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);

        D3D12_VIEWPORT viewport = {};
        viewport.Width = static_cast<float>(target.GetWidth());
        viewport.Height = static_cast<float>(target.GetHeight());
        viewport.MinDepth = 0.0f;
        viewport.MaxDepth = 1.0f;
        commandList->RSSetViewports(1, &viewport);

        D3D12_RECT scissor = {};
        scissor.right = static_cast<LONG>(target.GetWidth());
        scissor.bottom = static_cast<LONG>(target.GetHeight());
        commandList->RSSetScissorRects(1, &scissor);

        // 정점 버퍼 없이 정점 3개 (셰이더가 SV_VertexID로 화면을 덮는 삼각형을 만든다)
        commandList->DrawInstanced(3, 1, 0, 0);
    }

    void SsaoPass::BuildKernel()
    {
        // 노멀 쪽 반구(z >= 0) 안의 점 16개. 가운데 가까운 점이 더 많도록 뒤로 갈수록 거리를 늘린다
        // (가까운 곳의 가림이 더 중요해서. 모든 점이 반구 끝에 있으면 큰 물체만 AO가 생긴다)
        uint32_t state = 12345u;
        for (uint32_t i = 0; i < kSsaoKernelSize; ++i)
        {
            core::Vec3 sample(NextRandom(state) * 2.0f - 1.0f, NextRandom(state) * 2.0f - 1.0f, NextRandom(state));
            sample = core::Normalize(sample);
            sample = sample * NextRandom(state);

            float scale = static_cast<float>(i) / static_cast<float>(kSsaoKernelSize);
            scale = 0.1f + 0.9f * scale * scale;
            m_kernel[i] = sample * scale;
        }
    }

    bool SsaoPass::CreateNoiseTexture(ID3D12GraphicsCommandList* commandList)
    {
        ID3D12Device* device = m_device.GetDevice();

        // 1. 4x4 랜덤 방향 (xy만, z = 0). 픽셀마다 샘플 반구를 돌려서 16개 샘플로도 줄무늬가 덜 보이게 한다
        uint32_t state = 777u;
        uint8_t pixels[kNoiseSize * kNoiseSize * 4];
        for (uint32_t i = 0; i < kNoiseSize * kNoiseSize; ++i)
        {
            pixels[i * 4 + 0] = ToUnorm8(NextRandom(state) * 2.0f - 1.0f);
            pixels[i * 4 + 1] = ToUnorm8(NextRandom(state) * 2.0f - 1.0f);
            pixels[i * 4 + 2] = ToUnorm8(0.0f);
            pixels[i * 4 + 3] = 255;
        }

        // 2. GPU 텍스처 + 업로드 버퍼 (스카이박스 큐브맵과 같은 방법)
        CD3DX12_RESOURCE_DESC textureDesc = CD3DX12_RESOURCE_DESC::Tex2D(DXGI_FORMAT_R8G8B8A8_UNORM, kNoiseSize,
                                                                         kNoiseSize, 1, 1);
        CD3DX12_HEAP_PROPERTIES defaultHeap(D3D12_HEAP_TYPE_DEFAULT);
        ComPtr<ID3D12Resource> texture;
        HRESULT hr = device->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &textureDesc,
                                                     D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&texture));
        if (FAILED(hr))
        {
            core::Log::Error("SSAO 노이즈 텍스처 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        texture->SetName(L"SsaoNoise");

        uint64_t uploadSize = GetRequiredIntermediateSize(texture.Get(), 0, 1);
        CD3DX12_HEAP_PROPERTIES uploadHeap(D3D12_HEAP_TYPE_UPLOAD);
        CD3DX12_RESOURCE_DESC uploadDesc = CD3DX12_RESOURCE_DESC::Buffer(uploadSize);
        ComPtr<ID3D12Resource> uploadBuffer;
        hr = device->CreateCommittedResource(&uploadHeap, D3D12_HEAP_FLAG_NONE, &uploadDesc,
                                             D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(&uploadBuffer));
        if (FAILED(hr))
        {
            core::Log::Error("SSAO 노이즈 업로드 버퍼 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        uploadBuffer->SetName(L"SsaoNoiseUploadBuffer");

        D3D12_SUBRESOURCE_DATA subresource = {};
        subresource.pData = pixels;
        subresource.RowPitch = static_cast<LONG_PTR>(kNoiseSize) * 4;
        subresource.SlicePitch = static_cast<LONG_PTR>(kNoiseSize) * kNoiseSize * 4;
        UpdateSubresources(commandList, texture.Get(), uploadBuffer.Get(), 0, 0, 1, &subresource);

        m_noise.Attach(texture.Get(), D3D12_RESOURCE_STATE_COPY_DEST);
        m_noise.Transition(commandList, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        // 3. 업로드 버퍼는 복사가 GPU에서 끝난 뒤에 지운다
        uint64_t fenceValue = m_device.GetLastSignaledValue() + 1;
        m_deferredRelease.ReleaseResource(uploadBuffer.Get(), fenceValue);

        // 4. SRV
        if (!m_srvAllocator.Allocate(m_noiseSrvIndex))
        {
            core::Log::Error("SSAO 노이즈 SRV 슬롯이 없습니다");
            return false;
        }
        m_hasNoiseSrv = true;
        device->CreateShaderResourceView(m_noise.Get(), nullptr, m_srvAllocator.GetCpuHandle(m_noiseSrvIndex));
        return true;
    }

    bool SsaoPass::CreateRootSignature()
    {
        // 텍스처는 모두 픽셀 좌표로 Load 해서 샘플러가 필요 없다
        // 입력 SRV들이 힙에서 붙어 있지 않아서 테이블을 하나씩 따로 둔다
        CD3DX12_DESCRIPTOR_RANGE ranges[3];
        ranges[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);
        ranges[1].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1);
        ranges[2].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 2);

        CD3DX12_ROOT_PARAMETER parameters[4];
        parameters[kSsaoRootParamConstants].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kSsaoRootParamInput0].InitAsDescriptorTable(1, &ranges[0], D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kSsaoRootParamInput1].InitAsDescriptorTable(1, &ranges[1], D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kSsaoRootParamNoise].InitAsDescriptorTable(1, &ranges[2], D3D12_SHADER_VISIBILITY_PIXEL);

        CD3DX12_ROOT_SIGNATURE_DESC desc;
        desc.Init(4, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE);

        ComPtr<ID3DBlob> serialized;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &errors);
        if (FAILED(hr))
        {
            if (errors != nullptr)
            {
                core::Log::Error("SSAO 루트 시그니처 직렬화 실패: %s", static_cast<const char*>(errors->GetBufferPointer()));
            }
            return false;
        }

        LE_HR(m_device.GetDevice()->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(),
                                                       IID_PPV_ARGS(&m_rootSignature)));
        m_rootSignature->SetName(L"SsaoRootSignature");
        return true;
    }

    bool SsaoPass::CreatePipelineStates(const std::wstring& shaderDirectory)
    {
        // 1. 셰이더: 정점 셰이더는 풀스크린 삼각형 하나, 픽셀 셰이더는 SSAO / 블러 두 개
        std::wstring shaderPath = shaderDirectory + kSsaoShaderFileName;
        ComPtr<ID3DBlob> vertexShader;
        ComPtr<ID3DBlob> ssaoPixelShader;
        ComPtr<ID3DBlob> blurPixelShader;
        if (!CompileShaderFromFile(shaderPath, "VSFullscreen", "vs_5_1", vertexShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "PSSsao", "ps_5_1", ssaoPixelShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "PSBlur", "ps_5_1", blurPixelShader))
        {
            return false;
        }

        // 2. PSO: 깊이 없음, 컬링 없음, AO 텍스처(R8) 한 장에 쓴다
        CD3DX12_RASTERIZER_DESC rasterizer(D3D12_DEFAULT);
        rasterizer.CullMode = D3D12_CULL_MODE_NONE;
        CD3DX12_DEPTH_STENCIL_DESC depthStencil(D3D12_DEFAULT);
        depthStencil.DepthEnable = FALSE;
        depthStencil.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;

        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
        desc.pRootSignature = m_rootSignature.Get();
        desc.VS = CD3DX12_SHADER_BYTECODE(vertexShader.Get());
        desc.InputLayout.pInputElementDescs = nullptr;
        desc.InputLayout.NumElements = 0;
        desc.RasterizerState = rasterizer;
        desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
        desc.DepthStencilState = depthStencil;
        desc.SampleMask = UINT_MAX;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = kAoFormat;
        desc.DSVFormat = DXGI_FORMAT_UNKNOWN;
        desc.SampleDesc.Count = 1;

        desc.PS = CD3DX12_SHADER_BYTECODE(ssaoPixelShader.Get());
        HRESULT hr = m_device.GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&m_ssaoPipelineState));
        if (FAILED(hr))
        {
            core::Log::Error("SSAO PSO 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        m_ssaoPipelineState->SetName(L"SsaoPSO");

        desc.PS = CD3DX12_SHADER_BYTECODE(blurPixelShader.Get());
        hr = m_device.GetDevice()->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&m_blurPipelineState));
        if (FAILED(hr))
        {
            core::Log::Error("SSAO 블러 PSO 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        m_blurPipelineState->SetName(L"SsaoBlurPSO");
        return true;
    }
}
