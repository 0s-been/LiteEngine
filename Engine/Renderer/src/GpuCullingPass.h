#pragma once

#include "DX12Common.h"
#include "GpuResource.h"
#include "SceneDrawing.h"

#include "Core/Frustum.h"
#include "Core/Geometry.h"

#include <string>
#include <vector>

namespace le::renderer
{
    class DX12Device;
    class DeferredReleaseQueue;
    class FrameConstants;

    // GPU 컬링 패스 (M16): 절두체 컬링을 CPU 대신 컴퓨트 셰이더가 하고, 그 결과로 바로 그린다.
    // 1. Cull: 인스턴싱 묶음 전부를 올리고 컴퓨트 셰이더 두 번을 기록한다
    //    - CSResetArgs: 묶음마다 그리기 인자(인덱스 수, 인스턴스 수 = 0)를 초기값으로
    //    - CSCull: 인스턴스마다 월드 상자를 절두체와 비교하고, 보이면 결과 배열에 복사하고 인스턴스 수를 1 늘린다
    // 2. DrawBatch: ExecuteIndirect로 그린다. 인스턴스 수를 CPU가 아니라 GPU 버퍼에서 읽는다
    // [설계] CPU는 "몇 개가 보였는지" 모른 채로 그리기 명령을 기록한다. 그래서 통계용 보이는 수는
    //        결과를 읽기용 버퍼에 복사해 두고, 같은 프레임 번호가 다시 돌아왔을 때(GPU가 끝낸 뒤) 읽는다.
    class GpuCullingPass
    {
    public:
        GpuCullingPass(DX12Device& device, DeferredReleaseQueue& deferredRelease);

        GpuCullingPass(const GpuCullingPass&) = delete;
        GpuCullingPass& operator=(const GpuCullingPass&) = delete;

        // shaderDirectory: GpuCulling.hlsl이 있는 폴더 (끝에 \ 포함)
        bool Init(const std::wstring& shaderDirectory);
        // [주의] GPU를 기다린(WaitIdle) 뒤에 호출한다
        void Shutdown();
        bool IsReady() const;

        // 같은 frameIndex로 지난번에 기록한 컬링 결과(보인 인스턴스 수)를 읽는다.
        // [주의] CommandContext::Begin으로 그 프레임을 기다린 뒤에 부른다. 아직 결과가 없으면 false
        bool ReadVisibleCount(uint32_t frameIndex, uint32_t& outVisibleCount);

        // batches: 그릴 묶음 전부 (CPU 컬링 전)
        // indexCounts / localBounds: 묶음마다 메시의 인덱스 수, 로컬 상자 (batches와 순서가 같다)
        // 성공하면 true. 그다음 DrawBatch로 묶음마다 그린다
        bool Cull(ID3D12GraphicsCommandList* commandList, FrameConstants& frameConstants,
                  const std::vector<InstanceBatch>& batches, const std::vector<uint32_t>& indexCounts,
                  const std::vector<core::AABB>& localBounds, const core::Frustum& frustum, uint32_t frameIndex);

        // 묶음 하나를 그린다. PSO(인스턴싱 버전), 텍스처, 정점 / 인덱스 버퍼는 부르는 쪽이 미리 지정한다.
        // t0(인스턴스 배열)만 여기서 컬링 결과 쪽으로 바꾼다
        void DrawBatch(ID3D12GraphicsCommandList* commandList, uint32_t batchIndex);

    private:
        bool CreateRootSignature();
        bool CreatePipelineState(ID3DBlob* computeShader, const wchar_t* name, ComPtr<ID3D12PipelineState>& outPso);
        bool CreateCommandSignature();
        // 버퍼가 모자라면 더 크게 다시 만든다 (이전 버퍼는 GPU가 다 쓴 뒤에 해제)
        bool EnsureCapacity(uint32_t instanceCount, uint32_t batchCount);
        bool CreateBuffer(uint64_t size, D3D12_HEAP_TYPE heapType, D3D12_RESOURCE_FLAGS flags,
                          D3D12_RESOURCE_STATES initialState, const wchar_t* name, GpuResource& outBuffer);
        void ReleaseBufferLater(GpuResource& buffer);

        DX12Device& m_device;
        DeferredReleaseQueue& m_deferredRelease;

        ComPtr<ID3D12RootSignature> m_rootSignature;
        ComPtr<ID3D12PipelineState> m_resetPso;
        ComPtr<ID3D12PipelineState> m_cullPso;
        ComPtr<ID3D12CommandSignature> m_commandSignature;

        // GPU만 쓰는 버퍼 (UAV): 보인 인스턴스 배열, 묶음마다 그리기 인자
        GpuResource m_culledInstances;
        GpuResource m_drawArgs;
        uint32_t m_instanceCapacity;
        uint32_t m_batchCapacity;

        // 통계용: 그리기 인자를 프레임마다 복사해 두는 읽기용(readback) 버퍼
        GpuResource m_readback[kFrameCount];
        uint32_t m_readbackBatchCount[kFrameCount]; // 0이면 아직 결과 없음

        // 이번 프레임 묶음마다 결과 배열에서 시작하는 인스턴스 번호
        std::vector<uint32_t> m_batchStarts;
        bool m_ready;
    };
}
