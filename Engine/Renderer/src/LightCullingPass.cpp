#include "LightCullingPass.h"

#include "DX12Device.h"
#include "DeferredReleaseQueue.h"
#include "ShaderCompiler.h"

#include "Core/Log.h"

#include <d3dx12.h>

namespace le::renderer
{
    namespace
    {
        const wchar_t* kLightCullingShaderFileName = L"LightCulling.hlsl";

        // 루트 파라미터 번호 (LightCulling.hlsl의 레지스터와 맞춘다)
        const UINT kLightCullRootParamConstants = 0; // b0: 행렬, 화면 크기, 빛 수
        const UINT kLightCullRootParamDepth = 1;     // t0: 프리패스 깊이 (디스크립터 테이블)
        const UINT kLightCullRootParamLights = 2;    // t1: 빛 목록 (루트 SRV)
        const UINT kLightCullRootParamResult = 3;    // u0: 타일마다 빛 목록 (루트 UAV)
        const UINT kLightCullRootParamCount = 4;

        // 결과 버퍼 상태: 메인 패스(픽셀 셰이더)와 디퍼드가 아닌 다른 셰이더도 읽을 수 있게 둘 다
        const D3D12_RESOURCE_STATES kTileLightsReadState =
            D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE | D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;

        // 셰이더의 LightCullConstants와 같은 배치 (4바이트 24개)
        struct LightCullConstants
        {
            core::Mat4 view;
            float projectionScaleX;
            float projectionScaleY;
            float nearPlane;
            float farPlane;
            uint32_t screenWidth;
            uint32_t screenHeight;
            uint32_t tileCountX;
            uint32_t lightCount;
        };
        static_assert(sizeof(LightCullConstants) == 24 * 4, "LightCulling.hlsl의 LightCullConstants와 크기가 달라졌습니다");
    }

    LightCullingPass::LightCullingPass(DX12Device& device, DeferredReleaseQueue& deferredRelease)
        : m_device(device)
        , m_deferredRelease(deferredRelease)
        , m_tileCapacity(0)
        , m_ready(false)
    {
    }

    bool LightCullingPass::Init(const std::wstring& shaderDirectory)
    {
        // 1. 루트 시그니처
        if (!CreateRootSignature())
        {
            return false;
        }

        // 2. 컴퓨트 셰이더와 PSO
        std::wstring shaderPath = shaderDirectory + kLightCullingShaderFileName;
        ComPtr<ID3DBlob> cullShader;
        if (!CompileShaderFromFile(shaderPath, "CSCullLights", "cs_5_1", cullShader))
        {
            return false;
        }
        D3D12_COMPUTE_PIPELINE_STATE_DESC desc = {};
        desc.pRootSignature = m_rootSignature.Get();
        desc.CS = CD3DX12_SHADER_BYTECODE(cullShader.Get());
        HRESULT hr = m_device.GetDevice()->CreateComputePipelineState(&desc, IID_PPV_ARGS(&m_cullPso));
        if (FAILED(hr))
        {
            core::Log::Error("빛 컬링 PSO 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        m_cullPso->SetName(L"LightCullPSO");

        // 3. 결과 버퍼를 작게 하나 미리 만든다. 메인 패스는 포워드+를 안 써도 t13에 주소를 항상 넣는다
        //    (셰이더 안에서 분기로 안 읽어도, 루트 파라미터는 비워 두지 않는 것이 안전하다)
        if (!EnsureCapacity(1))
        {
            return false;
        }

        m_ready = true;
        core::Log::Info("빛 컬링 패스 생성 완료");
        return true;
    }

    void LightCullingPass::Shutdown()
    {
        m_tileLights.Release();
        m_tileCapacity = 0;
        m_cullPso.Reset();
        m_rootSignature.Reset();
        m_ready = false;
    }

    bool LightCullingPass::IsReady() const
    {
        return m_ready;
    }

    uint32_t LightCullingPass::GetTileCountX(uint32_t screenWidth)
    {
        // 나누어떨어지지 않으면 끝에 덜 찬 타일이 하나 더 있다
        return (screenWidth + kLightTileSize - 1) / kLightTileSize;
    }

    bool LightCullingPass::Cull(ID3D12GraphicsCommandList* commandList, D3D12_GPU_DESCRIPTOR_HANDLE depthSrv,
                                uint64_t lightsAddress, uint32_t lightCount, const core::Mat4& view,
                                const core::Mat4& projection, float nearPlane, float farPlane, uint32_t screenWidth,
                                uint32_t screenHeight)
    {
        if (!m_ready || screenWidth == 0 || screenHeight == 0)
        {
            return false;
        }

        // 1. 타일 수만큼 결과 버퍼
        uint32_t tileCountX = GetTileCountX(screenWidth);
        uint32_t tileCountY = (screenHeight + kLightTileSize - 1) / kLightTileSize;
        if (!EnsureCapacity(tileCountX * tileCountY))
        {
            return false;
        }

        // 2. 상수: 행렬은 셰이더의 mul(벡터, 행렬) 순서에 맞게 전치해서 넘긴다
        LightCullConstants constants = {};
        constants.view = core::Mat4::Transpose(view);
        constants.projectionScaleX = projection.m[0][0];
        constants.projectionScaleY = projection.m[1][1];
        constants.nearPlane = nearPlane;
        constants.farPlane = farPlane;
        constants.screenWidth = screenWidth;
        constants.screenHeight = screenHeight;
        constants.tileCountX = tileCountX;
        constants.lightCount = lightCount;

        // 3. 결과 버퍼에 쓸 수 있게 하고 디스패치 (그룹 하나 = 타일 하나)
        m_tileLights.Transition(commandList, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        commandList->SetComputeRootSignature(m_rootSignature.Get());
        commandList->SetPipelineState(m_cullPso.Get());
        commandList->SetComputeRoot32BitConstants(kLightCullRootParamConstants, sizeof(constants) / 4, &constants, 0);
        commandList->SetComputeRootDescriptorTable(kLightCullRootParamDepth, depthSrv);
        commandList->SetComputeRootShaderResourceView(kLightCullRootParamLights, lightsAddress);
        commandList->SetComputeRootUnorderedAccessView(kLightCullRootParamResult,
                                                       m_tileLights.Get()->GetGPUVirtualAddress());
        commandList->Dispatch(tileCountX, tileCountY, 1);

        // 4. 메인 패스가 읽을 수 있게 (상태 전환 배리어가 "컴퓨트가 다 쓴 뒤에 읽기"도 보장한다)
        m_tileLights.Transition(commandList, kTileLightsReadState);
        return true;
    }

    uint64_t LightCullingPass::GetTileLightsAddress() const
    {
        if (!m_tileLights.IsValid())
        {
            return 0;
        }
        return m_tileLights.Get()->GetGPUVirtualAddress();
    }

    bool LightCullingPass::CreateRootSignature()
    {
        // 깊이 텍스처만 디스크립터 테이블이고, 나머지는 루트에 바로 넣는다
        CD3DX12_DESCRIPTOR_RANGE depthRange;
        depthRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);

        CD3DX12_ROOT_PARAMETER parameters[kLightCullRootParamCount];
        parameters[kLightCullRootParamConstants].InitAsConstants(sizeof(LightCullConstants) / 4, 0);
        parameters[kLightCullRootParamDepth].InitAsDescriptorTable(1, &depthRange);
        parameters[kLightCullRootParamLights].InitAsShaderResourceView(1);
        parameters[kLightCullRootParamResult].InitAsUnorderedAccessView(0);

        CD3DX12_ROOT_SIGNATURE_DESC desc;
        desc.Init(kLightCullRootParamCount, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE);

        ComPtr<ID3DBlob> serialized;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &errors);
        if (FAILED(hr))
        {
            if (errors != nullptr)
            {
                core::Log::Error("빛 컬링 루트 시그니처 직렬화 실패: %s",
                                 static_cast<const char*>(errors->GetBufferPointer()));
            }
            return false;
        }

        LE_HR(m_device.GetDevice()->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(),
                                                       IID_PPV_ARGS(&m_rootSignature)));
        m_rootSignature->SetName(L"LightCullRootSignature");
        return true;
    }

    bool LightCullingPass::EnsureCapacity(uint32_t tileCount)
    {
        if (tileCount <= m_tileCapacity && m_tileLights.IsValid())
        {
            return true;
        }

        // 1. 이전 버퍼는 이번 프레임까지 GPU가 쓸 수 있어서 바로 지우지 않는다
        if (m_tileLights.IsValid())
        {
            uint64_t fenceValue = m_device.GetLastSignaledValue() + 1;
            m_deferredRelease.ReleaseResource(m_tileLights.Get(), fenceValue);
            m_tileLights.Release();
        }

        // 2. 새 버퍼 (UAV 가능). 처음에는 "읽기" 상태로 둔다 (포워드+를 안 쓰는 프레임에도 메인 패스가 주소를 넘긴다)
        uint64_t size = static_cast<uint64_t>(tileCount) * kLightTileStride * sizeof(uint32_t);
        CD3DX12_HEAP_PROPERTIES heap(D3D12_HEAP_TYPE_DEFAULT);
        CD3DX12_RESOURCE_DESC desc =
            CD3DX12_RESOURCE_DESC::Buffer(size, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
        ComPtr<ID3D12Resource> buffer;
        HRESULT hr = m_device.GetDevice()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                                   kTileLightsReadState, nullptr,
                                                                   IID_PPV_ARGS(&buffer));
        if (FAILED(hr))
        {
            core::Log::Error("타일 빛 목록 버퍼 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        buffer->SetName(L"TileLights");
        m_tileLights.Attach(buffer.Get(), kTileLightsReadState);
        m_tileCapacity = tileCount;
        return true;
    }
}
