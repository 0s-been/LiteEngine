#include "ScenePipeline.h"

#include "DX12Device.h"
#include "ShaderCompiler.h"

#include "Core/Geometry.h"
#include "Core/Log.h"

#include <d3dx12.h>

namespace le::renderer
{
    const wchar_t* kMeshShaderFileName = L"Mesh.hlsl";
    // 하이라이트 선을 면보다 앞으로 당기는 양. 직접 보면서 선이 끊기지 않는 값으로 정했다
    const INT kHighlightDepthBias = -1000;
    const FLOAT kHighlightSlopeDepthBias = -1.0f;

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
        ComPtr<ID3DBlob> normalPixelShader;
        ComPtr<ID3DBlob> tintedGlassPixelShader;
        ComPtr<ID3DBlob> gBufferPixelShader;
        ComPtr<ID3DBlob> fullscreenVertexShader;
        ComPtr<ID3DBlob> deferredLightingPixelShader;
        if (!CompileShaderFromFile(shaderPath, "VSMain", "vs_5_1", vertexShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "VSInstanced", "vs_5_1", instancedVertexShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "PSMain", "ps_5_1", litPixelShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "PSUnlit", "ps_5_1", unlitPixelShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "PSNormal", "ps_5_1", normalPixelShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "PSTintedGlass", "ps_5_1", tintedGlassPixelShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "PSGBuffer", "ps_5_1", gBufferPixelShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "VSFullscreen", "vs_5_1", fullscreenVertexShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "PSDeferredLighting", "ps_5_1", deferredLightingPixelShader))
        {
            return false;
        }

        // 3. 씬 뷰에 그리는 PSO 세 종류 x 샘플 수 두 가지
        UINT sampleCounts[kPipelineSampleVariants] = { 1, kSceneMsaaSampleCount };
        for (int i = 0; i < kPipelineSampleVariants; ++i)
        {
            if (!CreatePipelineState(vertexShader.Get(), litPixelShader.Get(), ScenePipelineKind::Lit, sampleCounts[i],
                                     L"MeshLitPSO", m_litPipelineState[i]))
            {
                return false;
            }
            if (!CreatePipelineState(instancedVertexShader.Get(), litPixelShader.Get(), ScenePipelineKind::LitInstanced,
                                     sampleCounts[i], L"MeshLitInstancedPSO", m_litInstancedPipelineState[i]))
            {
                return false;
            }
            if (!CreatePipelineState(vertexShader.Get(), unlitPixelShader.Get(), ScenePipelineKind::Highlight,
                                     sampleCounts[i], L"MeshHighlightPSO", m_highlightPipelineState[i]))
            {
                return false;
            }
            if (!CreatePipelineState(vertexShader.Get(), litPixelShader.Get(), ScenePipelineKind::Transparent,
                                     sampleCounts[i], L"MeshTransparentPSO", m_transparentPipelineState[i]))
            {
                return false;
            }
            if (!CreatePipelineState(vertexShader.Get(), litPixelShader.Get(), ScenePipelineKind::TransparentBackFace,
                                     sampleCounts[i], L"MeshTransparentBackFacePSO",
                                     m_transparentBackFacePipelineState[i]))
            {
                return false;
            }
            if (!CreatePipelineState(vertexShader.Get(), tintedGlassPixelShader.Get(), ScenePipelineKind::TintedGlass,
                                     sampleCounts[i], L"MeshTintedGlassPSO", m_tintedGlassPipelineState[i]))
            {
                return false;
            }
            if (!CreatePipelineState(vertexShader.Get(), tintedGlassPixelShader.Get(),
                                     ScenePipelineKind::TintedGlassBackFace, sampleCounts[i],
                                     L"MeshTintedGlassBackFacePSO", m_tintedGlassBackFacePipelineState[i]))
            {
                return false;
            }
            if (!CreatePipelineState(vertexShader.Get(), unlitPixelShader.Get(), ScenePipelineKind::LightIcon,
                                     sampleCounts[i], L"MeshLightIconPSO", m_lightIconPipelineState[i]))
            {
                return false;
            }
        }

        // 4. 섀도우 / 프리패스 PSO (항상 1x). 섀도우 PSO는 정점 셰이더를 그대로 쓰고 픽셀 셰이더가 없다
        //    (빛의 view * projection을 프레임 상수의 viewProjection 자리에 넣어서 그린다)
        if (!CreatePipelineState(vertexShader.Get(), nullptr, ScenePipelineKind::ShadowDepth, 1, L"MeshShadowPSO",
                                 m_shadowPipelineState))
        {
            return false;
        }
        if (!CreatePipelineState(instancedVertexShader.Get(), nullptr, ScenePipelineKind::ShadowDepthInstanced, 1,
                                 L"MeshShadowInstancedPSO", m_shadowInstancedPipelineState))
        {
            return false;
        }
        if (!CreatePipelineState(vertexShader.Get(), normalPixelShader.Get(), ScenePipelineKind::NormalDepth, 1,
                                 L"MeshNormalPSO", m_normalPipelineState))
        {
            return false;
        }
        if (!CreatePipelineState(instancedVertexShader.Get(), normalPixelShader.Get(),
                                 ScenePipelineKind::NormalDepthInstanced, 1, L"MeshNormalInstancedPSO",
                                     m_normalInstancedPipelineState))
        {
            return false;
        }

        // 5. 디퍼드 PSO (항상 1x, M18)
        if (!CreatePipelineState(vertexShader.Get(), gBufferPixelShader.Get(), ScenePipelineKind::GBuffer, 1,
                                 L"MeshGBufferPSO", m_gBufferPipelineState))
        {
            return false;
        }
        if (!CreatePipelineState(instancedVertexShader.Get(), gBufferPixelShader.Get(),
                                 ScenePipelineKind::GBufferInstanced, 1, L"MeshGBufferInstancedPSO",
                                 m_gBufferInstancedPipelineState))
        {
            return false;
        }
        if (!CreatePipelineState(fullscreenVertexShader.Get(), deferredLightingPixelShader.Get(),
                                 ScenePipelineKind::DeferredLighting, 1, L"DeferredLightingPSO",
                                 m_deferredLightingPipelineState))
        {
            return false;
        }

        core::Log::Info("메시 파이프라인 생성 완료");
        return true;
    }

    bool ScenePipeline::CreatePipelineState(ID3DBlob* vertexShader, ID3DBlob* pixelShader, ScenePipelineKind kind,
                                            UINT sampleCount, const wchar_t* name,
                                            ComPtr<ID3D12PipelineState>& outPipelineState)
    {
        // 1. 입력 레이아웃: core::Vertex { Vec3 position; Vec3 normal; Vec2 uv; Vec3 tangent; } 와 같은 배치
        //    셰이더가 아직 쓰지 않는 값이 있어도 레이아웃에 있는 것은 괜찮다
        D3D12_INPUT_ELEMENT_DESC inputLayout[4] =
        {
            { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "NORMAL", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 24, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
            { "TANGENT", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 32, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
        };
        static_assert(sizeof(core::Vertex) == 44, "입력 레이아웃의 오프셋을 core::Vertex와 맞춰야 한다");

        // 2. 래스터라이저 기본값: 뒷면 컬링, FrontCounterClockwise = FALSE (시계 방향이 앞면). 프로젝트 규칙과 같다
        CD3DX12_RASTERIZER_DESC rasterizer(D3D12_DEFAULT);
        CD3DX12_DEPTH_STENCIL_DESC depthStencil(D3D12_DEFAULT);
        if (kind == ScenePipelineKind::Highlight)
        {
            // 하이라이트: 선으로 그리고, 이미 그려진 같은 면보다 살짝 앞으로 당겨서 면에 묻히지 않게 한다
            // (depth bias는 음수면 카메라 쪽으로 당긴다. 깊이는 쓰지 않아서 다른 것을 가리지 않는다)
            rasterizer.FillMode = D3D12_FILL_MODE_WIREFRAME;
            rasterizer.DepthBias = kHighlightDepthBias;
            rasterizer.SlopeScaledDepthBias = kHighlightSlopeDepthBias;
            depthStencil.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
            depthStencil.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        }

        CD3DX12_BLEND_DESC blend(D3D12_DEFAULT);
        if (kind == ScenePipelineKind::TransparentBackFace || kind == ScenePipelineKind::TintedGlassBackFace)
        {
            // 안쪽 면: 앞면을 버리고 뒷면만 그린다 (블렌딩, 깊이 설정은 아래 Transparent와 같다)
            rasterizer.CullMode = D3D12_CULL_MODE_FRONT;
        }
        if (kind == ScenePipelineKind::Transparent || kind == ScenePipelineKind::TransparentBackFace)
        {
            // 반투명: 결과 = 내 색 x 알파 + 이미 그려진 색 x (1 - 알파)
            // 깊이는 검사만 한다. 쓰면 뒤에 그릴 반투명 물체가 가려져서 안 보인다
            blend.RenderTarget[0].BlendEnable = TRUE;
            blend.RenderTarget[0].SrcBlend = D3D12_BLEND_SRC_ALPHA;
            blend.RenderTarget[0].DestBlend = D3D12_BLEND_INV_SRC_ALPHA;
            blend.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
            blend.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ONE;
            blend.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_INV_SRC_ALPHA;
            blend.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
            depthStencil.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        }
        if (kind == ScenePipelineKind::TintedGlass || kind == ScenePipelineKind::TintedGlassBackFace)
        {
            // 색 유리: 결과 = 픽셀 셰이더 출력 0 x 1 + 이미 그려진 색 x 픽셀 셰이더 출력 1 (색마다 따로)
            // 출력 1(SV_Target1)은 렌더 타깃이 아니라 블렌드 계수로만 쓰인다 (듀얼 소스 블렌딩).
            // 알파 채널은 쓰지 않아서 그대로 둔다
            blend.RenderTarget[0].BlendEnable = TRUE;
            blend.RenderTarget[0].SrcBlend = D3D12_BLEND_ONE;
            blend.RenderTarget[0].DestBlend = D3D12_BLEND_SRC1_COLOR;
            blend.RenderTarget[0].BlendOp = D3D12_BLEND_OP_ADD;
            blend.RenderTarget[0].SrcBlendAlpha = D3D12_BLEND_ZERO;
            blend.RenderTarget[0].DestBlendAlpha = D3D12_BLEND_ONE;
            blend.RenderTarget[0].BlendOpAlpha = D3D12_BLEND_OP_ADD;
            depthStencil.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
        }

        if (kind == ScenePipelineKind::DeferredLighting)
        {
            // 디퍼드 조명: 화면을 덮는 삼각형 하나. 앞뒤 구분이 필요 없고,
            // 깊이는 검사하지 않고(ALWAYS) G-Buffer의 깊이를 그대로 써 넣는다 (뒤에 그릴 하늘 / 반투명이 이 깊이로 검사한다)
            rasterizer.CullMode = D3D12_CULL_MODE_NONE;
            depthStencil.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        }

        // 3. PSO
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc = {};
        desc.pRootSignature = m_rootSignature.Get();
        desc.VS = CD3DX12_SHADER_BYTECODE(vertexShader);
        desc.InputLayout.pInputElementDescs = inputLayout;
        // [주의] 개수를 숫자로 적어 두면 레이아웃을 늘릴 때 같이 고치는 것을 잊는다 (M10에서 실제로 겪음). 배열 크기로 구한다
        desc.InputLayout.NumElements = static_cast<UINT>(sizeof(inputLayout) / sizeof(inputLayout[0]));
        desc.RasterizerState = rasterizer;
        desc.BlendState = blend;
        desc.DepthStencilState = depthStencil;
        desc.SampleMask = UINT_MAX;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = kSceneColorFormat;
        desc.DSVFormat = kSceneDepthFormat;
        desc.SampleDesc.Count = sampleCount;
        if (pixelShader != nullptr)
        {
            desc.PS = CD3DX12_SHADER_BYTECODE(pixelShader);
        }
        else
        {
            // 섀도우: 컬러 타깃 없이 깊이만 쓴다
            desc.NumRenderTargets = 0;
            desc.RTVFormats[0] = DXGI_FORMAT_UNKNOWN;
        }
        if (kind == ScenePipelineKind::NormalDepth || kind == ScenePipelineKind::NormalDepthInstanced)
        {
            // 프리패스: 컬러 대신 노멀 텍스처에 쓴다
            desc.RTVFormats[0] = kSceneNormalFormat;
        }
        if (kind == ScenePipelineKind::GBuffer || kind == ScenePipelineKind::GBufferInstanced)
        {
            // G-Buffer: 컬러 3장 (GBufferPass::Begin에서 묶는 순서와 같다)
            desc.NumRenderTargets = 3;
            desc.RTVFormats[0] = kGBufferAlbedoFormat;
            desc.RTVFormats[1] = kGBufferNormalFormat;
            desc.RTVFormats[2] = kGBufferNormalFormat;
        }
        if (kind == ScenePipelineKind::DeferredLighting)
        {
            // 정점 버퍼 없이 SV_VertexID로 위치를 만든다 (입력 레이아웃 없음)
            desc.InputLayout.pInputElementDescs = nullptr;
            desc.InputLayout.NumElements = 0;
        }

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
        m_deferredLightingPipelineState.Reset();
        m_gBufferInstancedPipelineState.Reset();
        m_gBufferPipelineState.Reset();
        m_normalInstancedPipelineState.Reset();
        m_normalPipelineState.Reset();
        m_shadowInstancedPipelineState.Reset();
        m_shadowPipelineState.Reset();
        for (int i = 0; i < kPipelineSampleVariants; ++i)
        {
            m_highlightPipelineState[i].Reset();
            m_transparentPipelineState[i].Reset();
            m_transparentBackFacePipelineState[i].Reset();
            m_tintedGlassPipelineState[i].Reset();
            m_tintedGlassBackFacePipelineState[i].Reset();
            m_lightIconPipelineState[i].Reset();
            m_litInstancedPipelineState[i].Reset();
            m_litPipelineState[i].Reset();
        }
        m_rootSignature.Reset();
    }

    void ScenePipeline::Bind(ID3D12GraphicsCommandList* commandList, ScenePipelineKind kind,
                             const ScenePassBindings& bindings)
    {
        // 1. 루트 시그니처와 PSO. 씬 뷰에 그리는 종류는 MSAA 여부로 PSO를 고른다
        int variant = kPipeline1x;
        if (bindings.msaa)
        {
            variant = kPipelineMsaa;
        }
        commandList->SetGraphicsRootSignature(m_rootSignature.Get());
        if (kind == ScenePipelineKind::Highlight)
        {
            commandList->SetPipelineState(m_highlightPipelineState[variant].Get());
        }
        else if (kind == ScenePipelineKind::Transparent)
        {
            commandList->SetPipelineState(m_transparentPipelineState[variant].Get());
        }
        else if (kind == ScenePipelineKind::TransparentBackFace)
        {
            commandList->SetPipelineState(m_transparentBackFacePipelineState[variant].Get());
        }
        else if (kind == ScenePipelineKind::TintedGlass)
        {
            commandList->SetPipelineState(m_tintedGlassPipelineState[variant].Get());
        }
        else if (kind == ScenePipelineKind::TintedGlassBackFace)
        {
            commandList->SetPipelineState(m_tintedGlassBackFacePipelineState[variant].Get());
        }
        else if (kind == ScenePipelineKind::LightIcon)
        {
            commandList->SetPipelineState(m_lightIconPipelineState[variant].Get());
        }
        else if (kind == ScenePipelineKind::GBuffer)
        {
            commandList->SetPipelineState(m_gBufferPipelineState.Get());
        }
        else if (kind == ScenePipelineKind::GBufferInstanced)
        {
            commandList->SetPipelineState(m_gBufferInstancedPipelineState.Get());
        }
        else if (kind == ScenePipelineKind::DeferredLighting)
        {
            commandList->SetPipelineState(m_deferredLightingPipelineState.Get());
        }
        else if (kind == ScenePipelineKind::LitInstanced)
        {
            commandList->SetPipelineState(m_litInstancedPipelineState[variant].Get());
        }
        else if (kind == ScenePipelineKind::ShadowDepth)
        {
            commandList->SetPipelineState(m_shadowPipelineState.Get());
        }
        else if (kind == ScenePipelineKind::ShadowDepthInstanced)
        {
            commandList->SetPipelineState(m_shadowInstancedPipelineState.Get());
        }
        else if (kind == ScenePipelineKind::NormalDepth)
        {
            commandList->SetPipelineState(m_normalPipelineState.Get());
        }
        else if (kind == ScenePipelineKind::NormalDepthInstanced)
        {
            commandList->SetPipelineState(m_normalInstancedPipelineState.Get());
        }
        else
        {
            commandList->SetPipelineState(m_litPipelineState[variant].Get());
        }
        commandList->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

        // 2. 루트 시그니처를 지정하면 바인딩이 지워지므로 프레임 상수와 섀도우맵을 다시 넣는다
        commandList->SetGraphicsRootConstantBufferView(kRootParamFrameConstants, bindings.frameAddress);
        if (bindings.shadowMap.ptr != 0)
        {
            commandList->SetGraphicsRootDescriptorTable(kRootParamShadowMap, bindings.shadowMap);
        }
        if (bindings.aoMap.ptr != 0)
        {
            commandList->SetGraphicsRootDescriptorTable(kRootParamAoMap, bindings.aoMap);
        }
        if (bindings.irradianceMap.ptr != 0)
        {
            commandList->SetGraphicsRootDescriptorTable(kRootParamIrradiance, bindings.irradianceMap);
        }
        if (bindings.prefilteredMap.ptr != 0)
        {
            commandList->SetGraphicsRootDescriptorTable(kRootParamPrefiltered, bindings.prefilteredMap);
        }
        if (bindings.lights != 0)
        {
            commandList->SetGraphicsRootShaderResourceView(kRootParamLights, bindings.lights);
        }
        if (bindings.tileLights != 0)
        {
            commandList->SetGraphicsRootShaderResourceView(kRootParamTileLights, bindings.tileLights);
        }
        if (bindings.gBufferAlbedo.ptr != 0)
        {
            commandList->SetGraphicsRootDescriptorTable(kRootParamGBufferAlbedo, bindings.gBufferAlbedo);
        }
        if (bindings.gBufferNormal.ptr != 0)
        {
            commandList->SetGraphicsRootDescriptorTable(kRootParamGBufferNormal, bindings.gBufferNormal);
        }
        if (bindings.gBufferGeometryNormal.ptr != 0)
        {
            commandList->SetGraphicsRootDescriptorTable(kRootParamGBufferGeometryNormal, bindings.gBufferGeometryNormal);
        }
        if (bindings.gBufferDepth.ptr != 0)
        {
            commandList->SetGraphicsRootDescriptorTable(kRootParamGBufferDepth, bindings.gBufferDepth);
        }
        if (bindings.brdfLut.ptr != 0)
        {
            commandList->SetGraphicsRootDescriptorTable(kRootParamBrdfLut, bindings.brdfLut);
        }
    }

    bool ScenePipeline::CreateRootSignature()
    {
        // b0, b1은 루트 CBV, t0은 루트 SRV (디스크립터 테이블 없이 GPU 주소를 바로 넘긴다)
        // [설계] StructuredBuffer는 루트 SRV로 넘길 수 있어서, 인스턴스 배열용 디스크립터를 따로 만들지 않았다
        // t1(섀도우맵), t2(SSAO)는 텍스처라서 디스크립터 테이블로 넘긴다. 힙에서 붙어 있지 않아서 테이블을 따로 둔다
        CD3DX12_DESCRIPTOR_RANGE shadowMapRange;
        shadowMapRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 1);
        CD3DX12_DESCRIPTOR_RANGE aoMapRange;
        aoMapRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 2);
        CD3DX12_DESCRIPTOR_RANGE normalMapRange;
        normalMapRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 3);
        // IBL 텍스처 세 장도 힙에서 붙어 있다는 보장이 없어서(슬롯을 하나씩 받는다) 테이블을 하나씩 둔다
        CD3DX12_DESCRIPTOR_RANGE irradianceRange;
        irradianceRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 4);
        CD3DX12_DESCRIPTOR_RANGE prefilteredRange;
        prefilteredRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 5);
        CD3DX12_DESCRIPTOR_RANGE brdfLutRange;
        brdfLutRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 6);
        CD3DX12_DESCRIPTOR_RANGE albedoMapRange;
        albedoMapRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 7);
        // G-Buffer 네 장 (t9 ~ t12, M18)
        CD3DX12_DESCRIPTOR_RANGE gBufferAlbedoRange;
        gBufferAlbedoRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 9);
        CD3DX12_DESCRIPTOR_RANGE gBufferNormalRange;
        gBufferNormalRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 10);
        CD3DX12_DESCRIPTOR_RANGE gBufferGeometryNormalRange;
        gBufferGeometryNormalRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 11);
        CD3DX12_DESCRIPTOR_RANGE gBufferDepthRange;
        gBufferDepthRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 12);

        CD3DX12_ROOT_PARAMETER parameters[kRootParamCount];
        parameters[kRootParamFrameConstants].InitAsConstantBufferView(0);
        parameters[kRootParamObjectConstants].InitAsConstantBufferView(1);
        parameters[kRootParamInstances].InitAsShaderResourceView(0);
        parameters[kRootParamShadowMap].InitAsDescriptorTable(1, &shadowMapRange, D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kRootParamAoMap].InitAsDescriptorTable(1, &aoMapRange, D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kRootParamNormalMap].InitAsDescriptorTable(1, &normalMapRange, D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kRootParamIrradiance].InitAsDescriptorTable(1, &irradianceRange, D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kRootParamPrefiltered].InitAsDescriptorTable(1, &prefilteredRange, D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kRootParamBrdfLut].InitAsDescriptorTable(1, &brdfLutRange, D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kRootParamAlbedoMap].InitAsDescriptorTable(1, &albedoMapRange, D3D12_SHADER_VISIBILITY_PIXEL);
        // t8 빛 목록: 인스턴스 배열처럼 StructuredBuffer라서 루트 SRV로 주소만 넘긴다
        parameters[kRootParamLights].InitAsShaderResourceView(8, 0, D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kRootParamGBufferAlbedo].InitAsDescriptorTable(1, &gBufferAlbedoRange, D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kRootParamGBufferNormal].InitAsDescriptorTable(1, &gBufferNormalRange, D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kRootParamGBufferGeometryNormal].InitAsDescriptorTable(1, &gBufferGeometryNormalRange,
                                                                          D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kRootParamGBufferDepth].InitAsDescriptorTable(1, &gBufferDepthRange, D3D12_SHADER_VISIBILITY_PIXEL);
        parameters[kRootParamTileLights].InitAsShaderResourceView(13, 0, D3D12_SHADER_VISIBILITY_PIXEL);

        // s0: 그림자 비교 샘플러. 읽은 깊이와 넘긴 값을 하드웨어가 비교해서 0(그림자) / 1(빛)을 돌려준다
        //     섀도우맵 밖은 테두리 색(흰색 = 깊이 1)이 읽혀서 빛을 받는 것으로 나온다
        CD3DX12_STATIC_SAMPLER_DESC shadowSampler(0, D3D12_FILTER_COMPARISON_MIN_MAG_MIP_POINT,
                                                  D3D12_TEXTURE_ADDRESS_MODE_BORDER, D3D12_TEXTURE_ADDRESS_MODE_BORDER,
                                                  D3D12_TEXTURE_ADDRESS_MODE_BORDER, 0.0f, 1,
                                                  D3D12_COMPARISON_FUNC_LESS_EQUAL,
                                                  D3D12_STATIC_BORDER_COLOR_OPAQUE_WHITE);
        shadowSampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        // s1: 노멀맵 샘플러. 반복(WRAP)하고, 비스듬히 보이는 바닥이 뭉개지지 않게 비등방(anisotropic) 필터를 쓴다
        CD3DX12_STATIC_SAMPLER_DESC textureSampler(1, D3D12_FILTER_ANISOTROPIC, D3D12_TEXTURE_ADDRESS_MODE_WRAP,
                                                   D3D12_TEXTURE_ADDRESS_MODE_WRAP, D3D12_TEXTURE_ADDRESS_MODE_WRAP,
                                                   0.0f, 8);
        textureSampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        // s2: IBL 샘플러. 선형 보간 + CLAMP (BRDF LUT 가장자리에서 반대쪽 값을 섞지 않게)
        CD3DX12_STATIC_SAMPLER_DESC clampSampler(2, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
                                                 D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);
        clampSampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;

        CD3DX12_STATIC_SAMPLER_DESC samplers[3] = { shadowSampler, textureSampler, clampSampler };
        CD3DX12_ROOT_SIGNATURE_DESC desc;
        desc.Init(kRootParamCount, parameters, 3, samplers, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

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
}
