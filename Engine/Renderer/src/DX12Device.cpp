#include "DX12Device.h"

#include "Core/Log.h"

#include <dxgidebug.h>

#include <vector>

namespace le::renderer
{
    DX12Device::DX12Device()
        : m_fenceEvent(nullptr)
        , m_lastSignaledValue(0)
    {
    }

    DX12Device::~DX12Device()
    {
        Shutdown();
    }

    bool DX12Device::Init()
    {
        HRESULT hr = S_OK;

        // 1. Debug Layer (Debug 빌드만)
        // [주의] 디바이스를 만들기 전에 켜야 한다. 나중에 켜면 디바이스가 제거된다.
        UINT factoryFlags = 0;
#ifdef _DEBUG
        ComPtr<ID3D12Debug> debugController;
        if (SUCCEEDED(D3D12GetDebugInterface(IID_PPV_ARGS(&debugController))))
        {
            debugController->EnableDebugLayer();
            factoryFlags = DXGI_CREATE_FACTORY_DEBUG;
            core::Log::Info("D3D12 Debug Layer 켜짐");
        }
        else
        {
            core::Log::Warn("D3D12 Debug Layer를 켤 수 없습니다 (그래픽 도구 설치 확인)");
        }
#endif

        // 2. DXGI 팩토리와 디바이스
        hr = CreateDXGIFactory2(factoryFlags, IID_PPV_ARGS(&m_factory));
        if (FAILED(hr))
        {
            core::Log::Error("DXGI 팩토리 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }

        // 어댑터는 기본값(nullptr)을 쓴다. 노트북이라 내장 그래픽이 잡히면 여기를 바꿔야 할 수 있다.
        hr = D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&m_device));
        if (FAILED(hr))
        {
            core::Log::Error("D3D12 디바이스 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        m_device->SetName(L"Device");

        // 3. InfoQueue: 에러가 나면 그 자리에서 멈추고, 메시지는 매 프레임 로그로 옮긴다
#ifdef _DEBUG
        if (SUCCEEDED(m_device.As(&m_infoQueue)))
        {
            m_infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, TRUE);
            m_infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, TRUE);
        }
#endif

        // 4. 커맨드 큐
        D3D12_COMMAND_QUEUE_DESC queueDesc = {};
        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        LE_HR(m_device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_queue)));
        m_queue->SetName(L"DirectQueue");

        // 5. 펜스
        LE_HR(m_device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_fence)));
        m_fence->SetName(L"FrameFence");
        m_fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (m_fenceEvent == nullptr)
        {
            core::Log::Error("펜스 이벤트 생성 실패");
            return false;
        }

        return true;
    }

    void DX12Device::Shutdown()
    {
        FlushDebugMessages();

        if (m_fenceEvent != nullptr)
        {
            CloseHandle(m_fenceEvent);
            m_fenceEvent = nullptr;
        }

        m_fence.Reset();
        m_queue.Reset();
        m_infoQueue.Reset();
        m_device.Reset();
        m_factory.Reset();
    }

    ID3D12Device* DX12Device::GetDevice() const
    {
        return m_device.Get();
    }

    IDXGIFactory4* DX12Device::GetFactory() const
    {
        return m_factory.Get();
    }

    ID3D12CommandQueue* DX12Device::GetQueue() const
    {
        return m_queue.Get();
    }

    uint64_t DX12Device::Signal()
    {
        m_lastSignaledValue++;
        LE_HR(m_queue->Signal(m_fence.Get(), m_lastSignaledValue));
        return m_lastSignaledValue;
    }

    void DX12Device::WaitForFenceValue(uint64_t value)
    {
        if (m_fence->GetCompletedValue() >= value)
        {
            return;
        }

        LE_HR(m_fence->SetEventOnCompletion(value, m_fenceEvent));
        WaitForSingleObject(m_fenceEvent, INFINITE);
    }

    void DX12Device::WaitIdle()
    {
        if (m_queue == nullptr || m_fence == nullptr)
        {
            return;
        }

        uint64_t value = Signal();
        WaitForFenceValue(value);
    }

    uint64_t DX12Device::GetCompletedFenceValue() const
    {
        return m_fence->GetCompletedValue();
    }

    uint64_t DX12Device::GetLastSignaledValue() const
    {
        return m_lastSignaledValue;
    }

    void DX12Device::FlushDebugMessages()
    {
        if (m_infoQueue == nullptr)
        {
            return;
        }

        UINT64 count = m_infoQueue->GetNumStoredMessages();
        for (UINT64 i = 0; i < count; ++i)
        {
            // 1. 먼저 크기를 물어보고, 그만큼 버퍼를 만들어서 다시 받는다
            SIZE_T messageSize = 0;
            m_infoQueue->GetMessage(i, nullptr, &messageSize);
            std::vector<char> buffer(messageSize);
            D3D12_MESSAGE* message = reinterpret_cast<D3D12_MESSAGE*>(buffer.data());
            if (FAILED(m_infoQueue->GetMessage(i, message, &messageSize)))
            {
                continue;
            }

            // 2. 심각도에 맞는 레벨로 남긴다
            switch (message->Severity)
            {
            case D3D12_MESSAGE_SEVERITY_CORRUPTION:
            case D3D12_MESSAGE_SEVERITY_ERROR:
                core::Log::Error("[D3D12] %s", message->pDescription);
                break;
            case D3D12_MESSAGE_SEVERITY_WARNING:
                core::Log::Warn("[D3D12] %s", message->pDescription);
                break;
            default:
                core::Log::Info("[D3D12] %s", message->pDescription);
                break;
            }
        }
        m_infoQueue->ClearStoredMessages();
    }

    void DX12Device::LogDeviceRemoved(HRESULT presentResult)
    {
        HRESULT reason = m_device->GetDeviceRemovedReason();
        core::Log::Error("디바이스 제거됨: Present hr = 0x%08X, 이유 = 0x%08X",
                         static_cast<unsigned int>(presentResult), static_cast<unsigned int>(reason));
        FlushDebugMessages();
    }

    void DX12Device::ReportLiveObjects()
    {
#ifdef _DEBUG
        ComPtr<IDXGIDebug1> dxgiDebug;
        if (SUCCEEDED(DXGIGetDebugInterface1(0, IID_PPV_ARGS(&dxgiDebug))))
        {
            dxgiDebug->ReportLiveObjects(DXGI_DEBUG_ALL,
                static_cast<DXGI_DEBUG_RLO_FLAGS>(DXGI_DEBUG_RLO_SUMMARY | DXGI_DEBUG_RLO_IGNORE_INTERNAL));
        }
#endif
    }
}
