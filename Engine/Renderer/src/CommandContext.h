#pragma once

#include "DX12Common.h"

namespace le::renderer
{
    class DX12Device;

    // 프레임마다 CommandAllocator 하나씩과, 같이 쓰는 커맨드 리스트 하나를 관리한다.
    // [주의] Allocator는 GPU가 그 프레임의 명령을 다 실행한 뒤에만 Reset 할 수 있다.
    //        그래서 프레임마다 "끝났을 때의 펜스 값"을 기억해 두었다가 Begin에서 기다린다.
    class CommandContext
    {
    public:
        explicit CommandContext(DX12Device& device);

        CommandContext(const CommandContext&) = delete;
        CommandContext& operator=(const CommandContext&) = delete;

        bool Init();
        void Shutdown();

        // frameIndex 프레임이 GPU에서 끝나기를 기다린 뒤 기록을 시작한다
        void Begin(uint32_t frameIndex);
        // 기록을 끝내고 큐에 제출한다
        void Submit();
        // Submit 뒤에 Signal 한 펜스 값을 이번 프레임에 기록해 둔다
        void SetFrameFenceValue(uint64_t fenceValue);

        ID3D12GraphicsCommandList* GetList() const;

    private:
        DX12Device& m_device;
        ComPtr<ID3D12CommandAllocator> m_allocators[kFrameCount];
        ComPtr<ID3D12GraphicsCommandList> m_list;
        uint64_t m_frameFenceValues[kFrameCount];
        uint32_t m_currentFrame;
    };
}
