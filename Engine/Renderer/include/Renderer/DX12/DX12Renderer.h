#pragma once

#include "Renderer/IRenderer.h"

#include <cstdint>
#include <memory>

// [설계] d3d12.h를 include 하지 않고 전방 선언만 한다. 이 헤더를 include 하는 App도 DX12 타입은
//        ImGui 백엔드를 연결할 때만 쓴다.
struct ID3D12Device;
struct ID3D12CommandQueue;
struct ID3D12GraphicsCommandList;
struct ID3D12DescriptorHeap;

namespace le::renderer
{
    struct DX12Objects;

    // IRenderer의 DX12 구현. 디바이스, 스왑체인, 프레임 동기화, 디스크립터 힙을 관리한다.
    // [주의] 이 헤더는 App에서만 include 한다. Editor는 IRenderer만 안다.
    class DX12Renderer : public IRenderer
    {
    public:
        DX12Renderer();
        ~DX12Renderer() override;

        DX12Renderer(const DX12Renderer&) = delete;
        DX12Renderer& operator=(const DX12Renderer&) = delete;

        bool Init(void* windowHandle, uint32_t width, uint32_t height);
        void Shutdown();

        void BeginFrame() override;
        void EndFrame() override;

        // 창 크기가 바뀌면 스왑체인 버퍼를 다시 만든다. 0 x 0(최소화)이면 아무것도 하지 않는다.
        void ResizeSwapChain(uint32_t width, uint32_t height);

        // GPU가 지금까지 받은 일을 모두 끝낼 때까지 기다린다
        void WaitIdle();

        // ---- ImGui DX12 백엔드 연결용 (App의 ImGuiLayer만 쓴다) ----
        ID3D12Device* GetDevice() const;
        ID3D12CommandQueue* GetCommandQueue() const;
        ID3D12GraphicsCommandList* GetCommandList() const;
        ID3D12DescriptorHeap* GetSrvHeap() const;
        uint32_t GetFrameCount() const;

        // 공유 SRV 힙에서 슬롯 하나를 빌린다. 핸들은 D3D12_CPU/GPU_DESCRIPTOR_HANDLE의 ptr 값이다.
        bool AllocateSrv(uint64_t& outCpuHandle, uint64_t& outGpuHandle);
        // GPU가 다 쓴 뒤에 돌려주도록 DeferredRelease에 넣는다
        void FreeSrv(uint64_t cpuHandle);

    private:
        bool CreateBackBufferViews();
        void ReleaseBackBuffers();
        void WaitForFrame(uint32_t frameIndex);
        void FlushDebugMessages();

        std::unique_ptr<DX12Objects> m_dx;
        uint32_t m_width;
        uint32_t m_height;
        uint32_t m_frameIndex;
        uint64_t m_fenceValue;              // 마지막으로 Signal 한 값
        uint64_t m_frameFenceValues[2];     // 프레임마다 끝났을 때의 펜스 값 (kFrameCount = 2)
        bool m_initialized;
    };
}
