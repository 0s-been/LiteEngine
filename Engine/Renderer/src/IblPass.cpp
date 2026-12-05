#include "IblPass.h"

#include "DX12Device.h"
#include "DescriptorAllocator.h"
#include "ShaderCompiler.h"

#include "Core/Log.h"

#include <d3dx12.h>

namespace le::renderer
{
    const wchar_t* kIblShaderFileName = L"Ibl.hlsl";

    // 루트 시그니처 파라미터 번호. Ibl.hlsl의 register와 맞춘다
    const UINT kIblRootParamConstants = 0; // b0: outputSize, roughness, skyFaceSize, 빈칸 (루트 상수 4개)
    const UINT kIblRootParamSky = 1;       // t0: 하늘 큐브맵 (디스크립터 테이블)
    const UINT kIblRootParamOutput = 2;    // u0: 결과 텍스처의 밉 하나 (디스크립터 테이블)
    const UINT kIblConstantCount = 4;

    // 결과 텍스처 크기
    // - Irradiance는 아주 흐린 값이라 작아도 된다
    // - Prefiltered는 밉 0(가장 매끈한 반사)이 128. 밉 4(가장 거친 반사)가 8 x 8
    // - BRDF LUT는 가로 = N·V, 세로 = roughness
    const uint32_t kIrradianceSize = 32;
    const uint32_t kPrefilteredSize = 128;
    const uint32_t kPrefilteredMipCount = 5;
    const uint32_t kBrdfLutSize = 256;
    const uint32_t kCubeFaceCount = 6;
    const DXGI_FORMAT kIblCubeFormat = DXGI_FORMAT_R16G16B16A16_FLOAT; // 선형 빛 값이라 1보다 클 수 있어서 float
    const DXGI_FORMAT kBrdfLutFormat = DXGI_FORMAT_R16G16_FLOAT;        // 값 두 개 (scale, bias)
    // 컴퓨트 셰이더의 numthreads와 같아야 한다
    const uint32_t kIblThreadGroupSize = 8;

    IblPass::IblPass(DX12Device& device, DescriptorAllocator& srvAllocator)
        : m_device(device)
        , m_srvAllocator(srvAllocator)
        , m_irradianceSrv(0)
        , m_prefilteredSrv(0)
        , m_brdfLutSrv(0)
        , m_irradianceUav(0)
        , m_prefilteredUav()
        , m_brdfLutUav(0)
        , m_allocated()
        , m_allocatedCount(0)
        , m_computed(false)
    {
        static_assert(kPrefilteredMipCount <= sizeof(m_prefilteredUav) / sizeof(m_prefilteredUav[0]),
                      "m_prefilteredUav 배열이 밉 개수보다 작다");
    }

    bool IblPass::Init(const std::wstring& shaderDirectory)
    {
        // 1. 루트 시그니처와 컴퓨트 PSO 3개
        if (!CreateRootSignature())
        {
            return false;
        }
        std::wstring shaderPath = shaderDirectory + kIblShaderFileName;
        ComPtr<ID3DBlob> irradianceShader;
        ComPtr<ID3DBlob> prefilterShader;
        ComPtr<ID3DBlob> brdfLutShader;
        if (!CompileShaderFromFile(shaderPath, "CSIrradiance", "cs_5_1", irradianceShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "CSPrefilter", "cs_5_1", prefilterShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "CSBrdfLut", "cs_5_1", brdfLutShader))
        {
            return false;
        }
        if (!CreatePipelineState(irradianceShader.Get(), L"IblIrradiancePSO", m_irradiancePso))
        {
            return false;
        }
        if (!CreatePipelineState(prefilterShader.Get(), L"IblPrefilterPSO", m_prefilterPso))
        {
            return false;
        }
        if (!CreatePipelineState(brdfLutShader.Get(), L"IblBrdfLutPSO", m_brdfLutPso))
        {
            return false;
        }

        // 2. 결과 텍스처 3장
        if (!CreateTexture(L"IblIrradiance", kIblCubeFormat, kIrradianceSize, kCubeFaceCount, 1, m_irradiance))
        {
            return false;
        }
        if (!CreateTexture(L"IblPrefiltered", kIblCubeFormat, kPrefilteredSize, kCubeFaceCount, kPrefilteredMipCount,
                           m_prefiltered))
        {
            return false;
        }
        if (!CreateTexture(L"IblBrdfLut", kBrdfLutFormat, kBrdfLutSize, 1, 1, m_brdfLut))
        {
            return false;
        }

        // 3. UAV (계산할 때 쓰기용). Prefiltered는 밉마다 하나씩
        if (!CreateUav(m_irradiance, kIblCubeFormat, kCubeFaceCount, 0, m_irradianceUav))
        {
            return false;
        }
        for (uint32_t mip = 0; mip < kPrefilteredMipCount; ++mip)
        {
            if (!CreateUav(m_prefiltered, kIblCubeFormat, kCubeFaceCount, mip, m_prefilteredUav[mip]))
            {
                return false;
            }
        }
        if (!CreateUav(m_brdfLut, kBrdfLutFormat, 1, 0, m_brdfLutUav))
        {
            return false;
        }

        // 4. SRV (메인 패스가 읽기용). 큐브맵 두 장은 큐브로, LUT는 2D로 본다
        ID3D12Device* device = m_device.GetDevice();
        if (!AllocateSlot(m_irradianceSrv) || !AllocateSlot(m_prefilteredSrv) || !AllocateSlot(m_brdfLutSrv))
        {
            return false;
        }
        D3D12_SHADER_RESOURCE_VIEW_DESC cubeDesc = {};
        cubeDesc.Format = kIblCubeFormat;
        cubeDesc.ViewDimension = D3D12_SRV_DIMENSION_TEXTURECUBE;
        cubeDesc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        cubeDesc.TextureCube.MipLevels = 1;
        device->CreateShaderResourceView(m_irradiance.Get(), &cubeDesc, m_srvAllocator.GetCpuHandle(m_irradianceSrv));
        cubeDesc.TextureCube.MipLevels = kPrefilteredMipCount;
        device->CreateShaderResourceView(m_prefiltered.Get(), &cubeDesc,
                                         m_srvAllocator.GetCpuHandle(m_prefilteredSrv));
        device->CreateShaderResourceView(m_brdfLut.Get(), nullptr, m_srvAllocator.GetCpuHandle(m_brdfLutSrv));

        core::Log::Info("IBL 패스 생성 완료 (irradiance %u, prefiltered %u x 밉 %u, BRDF LUT %u)", kIrradianceSize,
                        kPrefilteredSize, kPrefilteredMipCount, kBrdfLutSize);
        return true;
    }

    void IblPass::Shutdown()
    {
        for (uint32_t i = 0; i < m_allocatedCount; ++i)
        {
            m_srvAllocator.Free(m_allocated[i]);
        }
        m_allocatedCount = 0;
        m_irradiance.Release();
        m_prefiltered.Release();
        m_brdfLut.Release();
        m_irradiancePso.Reset();
        m_prefilterPso.Reset();
        m_brdfLutPso.Reset();
        m_rootSignature.Reset();
        m_computed = false;
    }

    void IblPass::PrecomputeIfNeeded(ID3D12GraphicsCommandList* commandList,
                                     D3D12_GPU_DESCRIPTOR_HANDLE skyCubemapSrv, uint32_t skyFaceSize)
    {
        if (m_computed)
        {
            return;
        }

        // 1. 공통: 컴퓨트 루트 시그니처와 하늘 큐브맵 (그래픽스와 컴퓨트는 루트 시그니처를 따로 지정한다)
        commandList->SetComputeRootSignature(m_rootSignature.Get());
        commandList->SetComputeRootDescriptorTable(kIblRootParamSky, skyCubemapSrv);
        float skySize = static_cast<float>(skyFaceSize);

        // 2. BRDF LUT (하늘과 상관없이 식만으로 계산한다)
        float lutConstants[kIblConstantCount] = { static_cast<float>(kBrdfLutSize), 0.0f, skySize, 0.0f };
        Dispatch(commandList, m_brdfLutPso.Get(), m_brdfLutUav, kBrdfLutSize, 1, lutConstants);

        // 3. Irradiance 큐브맵
        float irradianceConstants[kIblConstantCount] = { static_cast<float>(kIrradianceSize), 0.0f, skySize, 0.0f };
        Dispatch(commandList, m_irradiancePso.Get(), m_irradianceUav, kIrradianceSize, kCubeFaceCount,
                 irradianceConstants);

        // 4. Prefiltered 큐브맵: 밉마다 roughness를 0, 0.25, 0.5, 0.75, 1로 올리며 계산한다
        uint32_t mipSize = kPrefilteredSize;
        for (uint32_t mip = 0; mip < kPrefilteredMipCount; ++mip)
        {
            float roughness = static_cast<float>(mip) / static_cast<float>(kPrefilteredMipCount - 1);
            float prefilterConstants[kIblConstantCount] = { static_cast<float>(mipSize), roughness, skySize, 0.0f };
            Dispatch(commandList, m_prefilterPso.Get(), m_prefilteredUav[mip], mipSize, kCubeFaceCount,
                     prefilterConstants);
            mipSize = mipSize / 2;
        }

        // 5. 다 썼으면 픽셀 셰이더가 읽는 상태로. 이 배리어가 "계산이 끝난 뒤에 읽기"를 GPU에 보장한다
        m_irradiance.Transition(commandList, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        m_prefiltered.Transition(commandList, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        m_brdfLut.Transition(commandList, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);

        m_computed = true;
        core::Log::Info("IBL 미리 계산 명령 기록 (하늘 면 %u)", skyFaceSize);
    }

    bool IblPass::IsReady() const
    {
        return m_computed;
    }

    D3D12_GPU_DESCRIPTOR_HANDLE IblPass::GetIrradianceSrv() const
    {
        return m_srvAllocator.GetGpuHandle(m_irradianceSrv);
    }

    D3D12_GPU_DESCRIPTOR_HANDLE IblPass::GetPrefilteredSrv() const
    {
        return m_srvAllocator.GetGpuHandle(m_prefilteredSrv);
    }

    D3D12_GPU_DESCRIPTOR_HANDLE IblPass::GetBrdfLutSrv() const
    {
        return m_srvAllocator.GetGpuHandle(m_brdfLutSrv);
    }

    uint32_t IblPass::GetPrefilteredMipCount() const
    {
        return kPrefilteredMipCount;
    }

    void IblPass::Dispatch(ID3D12GraphicsCommandList* commandList, ID3D12PipelineState* pso, uint32_t uavIndex,
                           uint32_t outputSize, uint32_t faceCount, const float* constants)
    {
        commandList->SetPipelineState(pso);
        commandList->SetComputeRoot32BitConstants(kIblRootParamConstants, kIblConstantCount, constants, 0);
        commandList->SetComputeRootDescriptorTable(kIblRootParamOutput, m_srvAllocator.GetGpuHandle(uavIndex));

        // 그룹 하나가 8 x 8 픽셀을 맡는다. 크기가 8로 나누어떨어지지 않으면 하나 더 (셰이더가 밖은 건너뛴다)
        // z는 큐브맵 면 번호 (LUT는 1)
        uint32_t groupCount = (outputSize + kIblThreadGroupSize - 1) / kIblThreadGroupSize;
        commandList->Dispatch(groupCount, groupCount, faceCount);
    }

    bool IblPass::AllocateSlot(uint32_t& outIndex)
    {
        if (m_allocatedCount >= sizeof(m_allocated) / sizeof(m_allocated[0]))
        {
            core::Log::Error("IBL 패스의 디스크립터 슬롯 목록이 가득 찼습니다");
            return false;
        }
        if (!m_srvAllocator.Allocate(outIndex))
        {
            core::Log::Error("IBL 패스의 디스크립터 슬롯을 받지 못했습니다");
            return false;
        }
        m_allocated[m_allocatedCount] = outIndex;
        m_allocatedCount = m_allocatedCount + 1;
        return true;
    }

    bool IblPass::CreateTexture(const wchar_t* name, DXGI_FORMAT format, uint32_t size, uint32_t arraySize,
                                uint32_t mipCount, GpuResource& outTexture)
    {
        // 컴퓨트 셰이더가 쓰려면 ALLOW_UNORDERED_ACCESS가 있어야 한다. 처음 상태는 바로 쓸 수 있게 UNORDERED_ACCESS
        CD3DX12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Tex2D(format, size, size, static_cast<UINT16>(arraySize),
                                                                  static_cast<UINT16>(mipCount), 1, 0,
                                                                  D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS);
        CD3DX12_HEAP_PROPERTIES defaultHeap(D3D12_HEAP_TYPE_DEFAULT);
        ComPtr<ID3D12Resource> texture;
        HRESULT hr = m_device.GetDevice()->CreateCommittedResource(&defaultHeap, D3D12_HEAP_FLAG_NONE, &desc,
                                                                   D3D12_RESOURCE_STATE_UNORDERED_ACCESS, nullptr,
                                                                   IID_PPV_ARGS(&texture));
        if (FAILED(hr))
        {
            core::Log::Error("IBL 텍스처 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        texture->SetName(name);
        outTexture.Attach(texture.Get(), D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        return true;
    }

    bool IblPass::CreateUav(GpuResource& texture, DXGI_FORMAT format, uint32_t arraySize, uint32_t mip,
                            uint32_t& outIndex)
    {
        if (!AllocateSlot(outIndex))
        {
            return false;
        }
        // 셰이더는 RWTexture2DArray 하나로 큐브맵(배열 6)과 LUT(배열 1)를 모두 쓴다
        D3D12_UNORDERED_ACCESS_VIEW_DESC desc = {};
        desc.Format = format;
        desc.ViewDimension = D3D12_UAV_DIMENSION_TEXTURE2DARRAY;
        desc.Texture2DArray.MipSlice = mip;
        desc.Texture2DArray.FirstArraySlice = 0;
        desc.Texture2DArray.ArraySize = arraySize;
        m_device.GetDevice()->CreateUnorderedAccessView(texture.Get(), nullptr, &desc,
                                                       m_srvAllocator.GetCpuHandle(outIndex));
        return true;
    }

    bool IblPass::CreatePipelineState(ID3DBlob* computeShader, const wchar_t* name,
                                      ComPtr<ID3D12PipelineState>& outPso)
    {
        D3D12_COMPUTE_PIPELINE_STATE_DESC desc = {};
        desc.pRootSignature = m_rootSignature.Get();
        desc.CS = CD3DX12_SHADER_BYTECODE(computeShader);
        HRESULT hr = m_device.GetDevice()->CreateComputePipelineState(&desc, IID_PPV_ARGS(&outPso));
        if (FAILED(hr))
        {
            core::Log::Error("IBL 컴퓨트 PSO 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        outPso->SetName(name);
        return true;
    }

    bool IblPass::CreateRootSignature()
    {
        CD3DX12_DESCRIPTOR_RANGE skyRange;
        skyRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, 0);
        CD3DX12_DESCRIPTOR_RANGE outputRange;
        outputRange.Init(D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0);

        // 컴퓨트 셰이더는 단계가 하나라서 보이는 곳(visibility)은 ALL로 둔다
        CD3DX12_ROOT_PARAMETER parameters[3];
        parameters[kIblRootParamConstants].InitAsConstants(kIblConstantCount, 0);
        parameters[kIblRootParamSky].InitAsDescriptorTable(1, &skyRange);
        parameters[kIblRootParamOutput].InitAsDescriptorTable(1, &outputRange);

        // s0: 하늘을 부드럽게 읽는 선형 샘플러 (밉 사이도 보간한다)
        CD3DX12_STATIC_SAMPLER_DESC linearSampler(0, D3D12_FILTER_MIN_MAG_MIP_LINEAR, D3D12_TEXTURE_ADDRESS_MODE_CLAMP,
                                                  D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);

        CD3DX12_ROOT_SIGNATURE_DESC desc;
        desc.Init(3, parameters, 1, &linearSampler, D3D12_ROOT_SIGNATURE_FLAG_NONE);

        ComPtr<ID3DBlob> serialized;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &errors);
        if (FAILED(hr))
        {
            if (errors != nullptr)
            {
                core::Log::Error("IBL 루트 시그니처 직렬화 실패: %s", static_cast<const char*>(errors->GetBufferPointer()));
            }
            return false;
        }

        LE_HR(m_device.GetDevice()->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(),
                                                       IID_PPV_ARGS(&m_rootSignature)));
        m_rootSignature->SetName(L"IblRootSignature");
        return true;
    }
}
