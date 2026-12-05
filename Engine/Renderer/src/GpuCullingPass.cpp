#include "GpuCullingPass.h"

#include "DX12Device.h"
#include "DeferredReleaseQueue.h"
#include "FrameConstants.h"
#include "ShaderCompiler.h"

#include "Core/Log.h"

#include <d3dx12.h>

namespace le::renderer
{
    namespace
    {
        const wchar_t* kCullingShaderFileName = L"GpuCulling.hlsl";

        // 루트 파라미터 번호 (GpuCulling.hlsl의 레지스터와 맞춘다)
        const UINT kCullRootParamConstants = 0; // b0: 절두체 평면 6개 + 개수
        const UINT kCullRootParamInstances = 1; // t0: 모든 인스턴스 (업로드 버퍼)
        const UINT kCullRootParamItems = 2;     // t1: 인스턴스마다 로컬 상자, 묶음 번호
        const UINT kCullRootParamTemplates = 3; // t2: 묶음마다 그리기 인자 초기값
        const UINT kCullRootParamCulled = 4;    // u0: 보인 인스턴스 배열 (결과)
        const UINT kCullRootParamArgs = 5;      // u1: 묶음마다 그리기 인자 (결과)
        const UINT kCullRootParamCount = 6;

        const UINT kCullThreadGroupSize = 64;   // 셰이더의 numthreads와 같아야 한다

        // 셰이더의 CullConstants와 같은 배치 (float 28개)
        struct CullConstants
        {
            float planes[6][4];     // xyz = 법선, w = 거리
            uint32_t instanceCount;
            uint32_t batchCount;
            uint32_t padding[2];
        };

        // 셰이더의 CullItem과 같은 배치 (32바이트)
        struct CullItem
        {
            float boundsMin[3];
            uint32_t batchIndex;
            float boundsMax[3];
            uint32_t outputStart;   // 이 묶음이 결과 배열에서 시작하는 번호
        };

        static_assert(sizeof(CullConstants) == 28 * 4, "GpuCulling.hlsl의 CullConstants와 크기가 달라졌습니다");
        static_assert(sizeof(CullItem) == 32, "GpuCulling.hlsl의 CullItem과 크기가 달라졌습니다");
        static_assert(sizeof(D3D12_DRAW_INDEXED_ARGUMENTS) == 20, "GpuCulling.hlsl의 DrawArgs와 크기가 달라졌습니다");
    }

    GpuCullingPass::GpuCullingPass(DX12Device& device, DeferredReleaseQueue& deferredRelease)
        : m_device(device)
        , m_deferredRelease(deferredRelease)
        , m_instanceCapacity(0)
        , m_batchCapacity(0)
        , m_ready(false)
    {
        for (uint32_t i = 0; i < kFrameCount; ++i)
        {
            m_readbackBatchCount[i] = 0;
        }
    }

    bool GpuCullingPass::Init(const std::wstring& shaderDirectory)
    {
        // 1. 루트 시그니처
        if (!CreateRootSignature())
        {
            return false;
        }

        // 2. 컴퓨트 셰이더 두 개 (인자 초기화, 컬링)
        std::wstring shaderPath = shaderDirectory + kCullingShaderFileName;
        ComPtr<ID3DBlob> resetShader;
        ComPtr<ID3DBlob> cullShader;
        if (!CompileShaderFromFile(shaderPath, "CSResetArgs", "cs_5_1", resetShader))
        {
            return false;
        }
        if (!CompileShaderFromFile(shaderPath, "CSCull", "cs_5_1", cullShader))
        {
            return false;
        }
        if (!CreatePipelineState(resetShader.Get(), L"GpuCullResetPSO", m_resetPso))
        {
            return false;
        }
        if (!CreatePipelineState(cullShader.Get(), L"GpuCullPSO", m_cullPso))
        {
            return false;
        }

        // 3. ExecuteIndirect가 버퍼를 어떻게 읽을지 (DrawIndexedInstanced 인자 하나)
        if (!CreateCommandSignature())
        {
            return false;
        }

        m_ready = true;
        core::Log::Info("GPU 컬링 패스 생성 완료");
        return true;
    }

    void GpuCullingPass::Shutdown()
    {
        m_culledInstances.Release();
        m_drawArgs.Release();
        for (uint32_t i = 0; i < kFrameCount; ++i)
        {
            m_readback[i].Release();
            m_readbackBatchCount[i] = 0;
        }
        m_instanceCapacity = 0;
        m_batchCapacity = 0;
        m_commandSignature.Reset();
        m_cullPso.Reset();
        m_resetPso.Reset();
        m_rootSignature.Reset();
        m_ready = false;
    }

    bool GpuCullingPass::IsReady() const
    {
        return m_ready;
    }

    bool GpuCullingPass::ReadVisibleCount(uint32_t frameIndex, uint32_t& outVisibleCount)
    {
        outVisibleCount = 0;
        uint32_t batchCount = m_readbackBatchCount[frameIndex];
        if (batchCount == 0 || !m_readback[frameIndex].IsValid())
        {
            return false;
        }

        // 1. 읽을 범위만 알려 주고 Map 한다
        D3D12_RANGE readRange;
        readRange.Begin = 0;
        readRange.End = sizeof(D3D12_DRAW_INDEXED_ARGUMENTS) * batchCount;
        void* mapped = nullptr;
        HRESULT hr = m_readback[frameIndex].Get()->Map(0, &readRange, &mapped);
        if (FAILED(hr))
        {
            return false;
        }

        // 2. 묶음마다 인스턴스 수를 더한다
        const D3D12_DRAW_INDEXED_ARGUMENTS* args = static_cast<const D3D12_DRAW_INDEXED_ARGUMENTS*>(mapped);
        for (uint32_t b = 0; b < batchCount; ++b)
        {
            outVisibleCount = outVisibleCount + args[b].InstanceCount;
        }

        // 3. CPU는 아무것도 쓰지 않았다 (쓴 범위 = 빈 범위)
        D3D12_RANGE writtenRange;
        writtenRange.Begin = 0;
        writtenRange.End = 0;
        m_readback[frameIndex].Get()->Unmap(0, &writtenRange);
        return true;
    }

    bool GpuCullingPass::Cull(ID3D12GraphicsCommandList* commandList, FrameConstants& frameConstants,
                              const std::vector<InstanceBatch>& batches, const std::vector<uint32_t>& indexCounts,
                              const std::vector<core::AABB>& localBounds, const core::Frustum& frustum,
                              uint32_t frameIndex)
    {
        m_readbackBatchCount[frameIndex] = 0;
        if (!m_ready || batches.empty())
        {
            return false;
        }

        // 1. CPU 쪽 배열 만들기: 모든 인스턴스를 이어 붙이고, 인스턴스마다 로컬 상자와 묶음 번호를 적는다
        std::vector<ObjectConstantData> instances;
        std::vector<CullItem> items;
        std::vector<D3D12_DRAW_INDEXED_ARGUMENTS> argTemplates;
        m_batchStarts.clear();
        for (size_t b = 0; b < batches.size(); ++b)
        {
            uint32_t batchStart = static_cast<uint32_t>(instances.size());
            m_batchStarts.push_back(batchStart);

            const core::AABB& bounds = localBounds[b];
            for (size_t i = 0; i < batches[b].instances.size(); ++i)
            {
                instances.push_back(batches[b].instances[i]);

                CullItem item;
                item.boundsMin[0] = bounds.min.x;
                item.boundsMin[1] = bounds.min.y;
                item.boundsMin[2] = bounds.min.z;
                item.batchIndex = static_cast<uint32_t>(b);
                item.boundsMax[0] = bounds.max.x;
                item.boundsMax[1] = bounds.max.y;
                item.boundsMax[2] = bounds.max.z;
                item.outputStart = batchStart;
                items.push_back(item);
            }

            // 인스턴스 수는 0에서 시작해서 컴퓨트 셰이더가 늘린다
            D3D12_DRAW_INDEXED_ARGUMENTS args;
            args.IndexCountPerInstance = indexCounts[b];
            args.InstanceCount = 0;
            args.StartIndexLocation = 0;
            args.BaseVertexLocation = 0;
            args.StartInstanceLocation = 0;
            argTemplates.push_back(args);
        }
        uint32_t instanceCount = static_cast<uint32_t>(instances.size());
        uint32_t batchCount = static_cast<uint32_t>(batches.size());
        if (instanceCount == 0)
        {
            return false;
        }

        // 2. 결과 버퍼가 모자라면 키운다
        if (!EnsureCapacity(instanceCount, batchCount))
        {
            return false;
        }

        // 3. 입력은 이번 프레임 업로드 영역에 올린다 (루트 SRV로 바로 읽는다)
        uint64_t instancesAddress = frameConstants.Push(instances.data(),
                                                        static_cast<uint32_t>(sizeof(ObjectConstantData) * instanceCount));
        uint64_t itemsAddress = frameConstants.Push(items.data(), static_cast<uint32_t>(sizeof(CullItem) * instanceCount));
        uint64_t templatesAddress = frameConstants.Push(
            argTemplates.data(), static_cast<uint32_t>(sizeof(D3D12_DRAW_INDEXED_ARGUMENTS) * batchCount));
        if (instancesAddress == 0 || itemsAddress == 0 || templatesAddress == 0)
        {
            core::Log::Warn("GPU 컬링: 이번 프레임 업로드 공간이 모자랍니다");
            return false;
        }

        // 4. 상수: 절두체 평면 6개와 개수
        CullConstants constants = {};
        for (int p = 0; p < 6; ++p)
        {
            constants.planes[p][0] = frustum.planes[p].normal.x;
            constants.planes[p][1] = frustum.planes[p].normal.y;
            constants.planes[p][2] = frustum.planes[p].normal.z;
            constants.planes[p][3] = frustum.planes[p].distance;
        }
        constants.instanceCount = instanceCount;
        constants.batchCount = batchCount;

        // 5. 결과 버퍼를 쓰기(UAV) 상태로 (지난 프레임에는 그리기용으로 읽었다)
        m_culledInstances.Transition(commandList, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        m_drawArgs.Transition(commandList, D3D12_RESOURCE_STATE_UNORDERED_ACCESS);

        commandList->SetComputeRootSignature(m_rootSignature.Get());
        commandList->SetComputeRoot32BitConstants(kCullRootParamConstants, sizeof(CullConstants) / 4, &constants, 0);
        commandList->SetComputeRootShaderResourceView(kCullRootParamInstances, instancesAddress);
        commandList->SetComputeRootShaderResourceView(kCullRootParamItems, itemsAddress);
        commandList->SetComputeRootShaderResourceView(kCullRootParamTemplates, templatesAddress);
        commandList->SetComputeRootUnorderedAccessView(kCullRootParamCulled,
                                                       m_culledInstances.Get()->GetGPUVirtualAddress());
        commandList->SetComputeRootUnorderedAccessView(kCullRootParamArgs, m_drawArgs.Get()->GetGPUVirtualAddress());

        // 6. 그리기 인자 초기화 (묶음마다 스레드 하나)
        commandList->SetPipelineState(m_resetPso.Get());
        commandList->Dispatch((batchCount + kCullThreadGroupSize - 1) / kCullThreadGroupSize, 1, 1);

        // [주의] 초기화가 끝나기 전에 컬링이 인스턴스 수를 늘리면 안 된다. 같은 UAV를 쓰는 디스패치 사이에는 UAV 배리어가 필요하다
        CD3DX12_RESOURCE_BARRIER uavBarrier = CD3DX12_RESOURCE_BARRIER::UAV(m_drawArgs.Get());
        commandList->ResourceBarrier(1, &uavBarrier);

        // 7. 컬링 (인스턴스마다 스레드 하나)
        commandList->SetPipelineState(m_cullPso.Get());
        commandList->Dispatch((instanceCount + kCullThreadGroupSize - 1) / kCullThreadGroupSize, 1, 1);

        // 8. 결과를 읽는 상태로. 그리기 인자는 ExecuteIndirect가 읽고, 통계용으로 복사도 한다
        m_culledInstances.Transition(commandList, D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE);
        m_drawArgs.Transition(commandList, D3D12_RESOURCE_STATE_INDIRECT_ARGUMENT | D3D12_RESOURCE_STATE_COPY_SOURCE);

        // 9. 통계용 복사: 이 프레임 번호가 다시 돌아오면 ReadVisibleCount가 읽는다
        commandList->CopyBufferRegion(m_readback[frameIndex].Get(), 0, m_drawArgs.Get(), 0,
                                      sizeof(D3D12_DRAW_INDEXED_ARGUMENTS) * batchCount);
        m_readbackBatchCount[frameIndex] = batchCount;
        return true;
    }

    void GpuCullingPass::DrawBatch(ID3D12GraphicsCommandList* commandList, uint32_t batchIndex)
    {
        if (batchIndex >= m_batchStarts.size())
        {
            return;
        }

        // 1. t0 = 결과 배열에서 이 묶음이 시작하는 곳. 셰이더는 instances[SV_InstanceID]로 읽는다
        uint64_t instancesAddress = m_culledInstances.Get()->GetGPUVirtualAddress() +
                                    static_cast<uint64_t>(m_batchStarts[batchIndex]) * sizeof(ObjectConstantData);
        commandList->SetGraphicsRootShaderResourceView(kRootParamInstances, instancesAddress);

        // 2. 그리기 인자 하나를 GPU 버퍼에서 읽어서 그린다 (보인 인스턴스가 0개면 아무것도 그리지 않는다)
        uint64_t argsOffset = static_cast<uint64_t>(batchIndex) * sizeof(D3D12_DRAW_INDEXED_ARGUMENTS);
        commandList->ExecuteIndirect(m_commandSignature.Get(), 1, m_drawArgs.Get(), argsOffset, nullptr, 0);
    }

    bool GpuCullingPass::EnsureCapacity(uint32_t instanceCount, uint32_t batchCount)
    {
        // 1. 인스턴스 결과 배열. 자주 다시 만들지 않으려고 두 배씩 키운다
        if (instanceCount > m_instanceCapacity)
        {
            uint32_t newCapacity = 256;
            while (newCapacity < instanceCount)
            {
                newCapacity = newCapacity * 2;
            }
            ReleaseBufferLater(m_culledInstances);
            uint64_t size = static_cast<uint64_t>(newCapacity) * sizeof(ObjectConstantData);
            if (!CreateBuffer(size, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
                              D3D12_RESOURCE_STATE_COMMON, L"GpuCulledInstances", m_culledInstances))
            {
                m_instanceCapacity = 0;
                return false;
            }
            m_instanceCapacity = newCapacity;
        }

        // 2. 그리기 인자 + 통계용 읽기 버퍼
        if (batchCount > m_batchCapacity)
        {
            uint32_t newCapacity = 64;
            while (newCapacity < batchCount)
            {
                newCapacity = newCapacity * 2;
            }
            uint64_t size = static_cast<uint64_t>(newCapacity) * sizeof(D3D12_DRAW_INDEXED_ARGUMENTS);

            ReleaseBufferLater(m_drawArgs);
            if (!CreateBuffer(size, D3D12_HEAP_TYPE_DEFAULT, D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS,
                              D3D12_RESOURCE_STATE_COMMON, L"GpuCullDrawArgs", m_drawArgs))
            {
                m_batchCapacity = 0;
                return false;
            }
            for (uint32_t i = 0; i < kFrameCount; ++i)
            {
                // 읽기 버퍼를 새로 만들면 예전 결과는 버린다
                ReleaseBufferLater(m_readback[i]);
                m_readbackBatchCount[i] = 0;
                // 읽기 힙 버퍼는 항상 COPY_DEST 상태로 만들어야 한다
                if (!CreateBuffer(size, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_FLAG_NONE,
                                  D3D12_RESOURCE_STATE_COPY_DEST, L"GpuCullReadback", m_readback[i]))
                {
                    m_batchCapacity = 0;
                    return false;
                }
            }
            m_batchCapacity = newCapacity;
        }
        return true;
    }

    bool GpuCullingPass::CreateBuffer(uint64_t size, D3D12_HEAP_TYPE heapType, D3D12_RESOURCE_FLAGS flags,
                                      D3D12_RESOURCE_STATES initialState, const wchar_t* name, GpuResource& outBuffer)
    {
        CD3DX12_HEAP_PROPERTIES heap(heapType);
        CD3DX12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(size, flags);
        ComPtr<ID3D12Resource> buffer;
        HRESULT hr = m_device.GetDevice()->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, initialState,
                                                                   nullptr, IID_PPV_ARGS(&buffer));
        if (FAILED(hr))
        {
            core::Log::Error("GPU 컬링 버퍼 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        buffer->SetName(name);
        outBuffer.Attach(buffer.Get(), initialState);
        return true;
    }

    void GpuCullingPass::ReleaseBufferLater(GpuResource& buffer)
    {
        if (!buffer.IsValid())
        {
            return;
        }
        // 지금 기록 중인 프레임이 끝나는 펜스 값 = 마지막으로 Signal 한 값 + 1
        uint64_t fenceValue = m_device.GetLastSignaledValue() + 1;
        m_deferredRelease.ReleaseResource(buffer.Get(), fenceValue);
        buffer.Release();
    }

    bool GpuCullingPass::CreateRootSignature()
    {
        // 상수와 버퍼 주소를 루트에 바로 넣는다 (디스크립터 힙을 쓰지 않는다)
        CD3DX12_ROOT_PARAMETER parameters[kCullRootParamCount];
        parameters[kCullRootParamConstants].InitAsConstants(sizeof(CullConstants) / 4, 0);
        parameters[kCullRootParamInstances].InitAsShaderResourceView(0);
        parameters[kCullRootParamItems].InitAsShaderResourceView(1);
        parameters[kCullRootParamTemplates].InitAsShaderResourceView(2);
        parameters[kCullRootParamCulled].InitAsUnorderedAccessView(0);
        parameters[kCullRootParamArgs].InitAsUnorderedAccessView(1);

        CD3DX12_ROOT_SIGNATURE_DESC desc;
        desc.Init(kCullRootParamCount, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE);

        ComPtr<ID3DBlob> serialized;
        ComPtr<ID3DBlob> errors;
        HRESULT hr = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, &errors);
        if (FAILED(hr))
        {
            if (errors != nullptr)
            {
                core::Log::Error("GPU 컬링 루트 시그니처 직렬화 실패: %s",
                                 static_cast<const char*>(errors->GetBufferPointer()));
            }
            return false;
        }

        LE_HR(m_device.GetDevice()->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(),
                                                       IID_PPV_ARGS(&m_rootSignature)));
        m_rootSignature->SetName(L"GpuCullRootSignature");
        return true;
    }

    bool GpuCullingPass::CreatePipelineState(ID3DBlob* computeShader, const wchar_t* name,
                                             ComPtr<ID3D12PipelineState>& outPso)
    {
        D3D12_COMPUTE_PIPELINE_STATE_DESC desc = {};
        desc.pRootSignature = m_rootSignature.Get();
        desc.CS = CD3DX12_SHADER_BYTECODE(computeShader);
        HRESULT hr = m_device.GetDevice()->CreateComputePipelineState(&desc, IID_PPV_ARGS(&outPso));
        if (FAILED(hr))
        {
            core::Log::Error("GPU 컬링 PSO 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        outPso->SetName(name);
        return true;
    }

    bool GpuCullingPass::CreateCommandSignature()
    {
        // 인자 하나 = DrawIndexedInstanced 하나. 루트 값은 바꾸지 않아서 루트 시그니처는 넘기지 않는다
        D3D12_INDIRECT_ARGUMENT_DESC argument = {};
        argument.Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED;

        D3D12_COMMAND_SIGNATURE_DESC desc = {};
        desc.ByteStride = sizeof(D3D12_DRAW_INDEXED_ARGUMENTS);
        desc.NumArgumentDescs = 1;
        desc.pArgumentDescs = &argument;

        HRESULT hr = m_device.GetDevice()->CreateCommandSignature(&desc, nullptr, IID_PPV_ARGS(&m_commandSignature));
        if (FAILED(hr))
        {
            core::Log::Error("커맨드 시그니처 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        m_commandSignature->SetName(L"GpuCullCommandSignature");
        return true;
    }
}
