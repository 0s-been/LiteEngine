#pragma once

#include "DX12Common.h"

namespace le::renderer
{
    // 디바이스, 커맨드 큐, 펜스를 만들고 GPU와의 동기화(Signal / Wait)를 맡는다.
    // Debug 빌드에서는 Debug Layer를 켜고, InfoQueue 메시지를 Log로 옮긴다.
    class DX12Device
    {
    public:
        DX12Device();
        ~DX12Device();

        DX12Device(const DX12Device&) = delete;
        DX12Device& operator=(const DX12Device&) = delete;

        bool Init();
        void Shutdown();

        ID3D12Device* GetDevice() const;
        IDXGIFactory4* GetFactory() const;
        ID3D12CommandQueue* GetQueue() const;

        // 큐에 새 펜스 값을 Signal 하고 그 값을 돌려준다
        uint64_t Signal();
        // GPU가 value까지 끝낼 때까지 기다린다
        void WaitForFenceValue(uint64_t value);
        // 지금까지 제출한 일을 모두 끝낼 때까지 기다린다
        void WaitIdle();

        uint64_t GetCompletedFenceValue() const;
        uint64_t GetLastSignaledValue() const;

        // Debug Layer 메시지를 Log로 옮긴다 (Console 패널에서도 보인다)
        void FlushDebugMessages();
        // Present가 DEVICE_REMOVED 등으로 실패했을 때 이유를 로그로 남긴다
        void LogDeviceRemoved(HRESULT presentResult);

        // 디바이스까지 전부 해제한 뒤에 호출해서 남은 DX12 객체(누수)를 VS 출력 창에 보고한다
        static void ReportLiveObjects();

    private:
        ComPtr<IDXGIFactory4> m_factory;
        ComPtr<ID3D12Device> m_device;
        ComPtr<ID3D12InfoQueue> m_infoQueue; // Debug 빌드에서만 있다
        ComPtr<ID3D12CommandQueue> m_queue;
        ComPtr<ID3D12Fence> m_fence;
        HANDLE m_fenceEvent;
        uint64_t m_lastSignaledValue;
    };
}
