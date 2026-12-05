#include "Renderer/DX12/DX12Renderer.h"

#include "DX12Objects.h"

#include "Core/Assert.h"
#include "Core/Log.h"

#include <d3dx12.h>
#include <dxgidebug.h>

#include <vector>

namespace le::renderer
{
    static_assert(kFrameCount == 2, "DX12Renderer.h의 m_frameFenceValues 크기도 같이 바꿔야 합니다");

    const uint32_t kRtvHeapCapacity = 16;
    const uint32_t kSrvHeapCapacity = 256;
    const float kClearColor[4] = { 0.10f, 0.10f, 0.12f, 1.0f };

    DX12Renderer::DX12Renderer()
        : m_width(0)
        , m_height(0)
        , m_frameIndex(0)
        , m_fenceValue(0)
        , m_frameFenceValues{ 0, 0 }
        , m_initialized(false)
    {
    }

    DX12Renderer::~DX12Renderer()
    {
        Shutdown();
    }

    bool DX12Renderer::Init(void* windowHandle, uint32_t width, uint32_t height)
    {
        m_dx = std::make_unique<DX12Objects>();
        m_width = width;
        m_height = height;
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
        hr = CreateDXGIFactory2(factoryFlags, IID_PPV_ARGS(&m_dx->factory));
        if (FAILED(hr))
        {
            core::Log::Error("DXGI 팩토리 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }

        // 어댑터는 기본값(nullptr)을 쓴다. 노트북이라 내장 그래픽이 잡히면 여기를 바꿔야 할 수 있다.
        hr = D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&m_dx->device));
        if (FAILED(hr))
        {
            core::Log::Error("D3D12 디바이스 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        m_dx->device->SetName(L"Device");

        // 3. InfoQueue: 에러가 나면 그 자리에서 멈추고, 메시지는 매 프레임 로그로 옮긴다
#ifdef _DEBUG
        if (SUCCEEDED(m_dx->device.As(&m_dx->infoQueue)))
        {
            m_dx->infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_CORRUPTION, TRUE);
            m_dx->infoQueue->SetBreakOnSeverity(D3D12_MESSAGE_SEVERITY_ERROR, TRUE);
        }
#endif

        // 4. 커맨드 큐
        D3D12_COMMAND_QUEUE_DESC queueDesc = {};
        queueDesc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
        LE_HR(m_dx->device->CreateCommandQueue(&queueDesc, IID_PPV_ARGS(&m_dx->commandQueue)));
        m_dx->commandQueue->SetName(L"DirectQueue");

        // 5. 스왑체인
        DXGI_SWAP_CHAIN_DESC1 swapChainDesc = {};
        swapChainDesc.Width = width;
        swapChainDesc.Height = height;
        swapChainDesc.Format = kBackBufferFormat;
        swapChainDesc.SampleDesc.Count = 1;
        swapChainDesc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        swapChainDesc.BufferCount = kFrameCount;
        swapChainDesc.SwapEffect = DXGI_SWAP_EFFECT_FLIP_DISCARD;

        HWND hwnd = static_cast<HWND>(windowHandle);
        ComPtr<IDXGISwapChain1> swapChain1;
        hr = m_dx->factory->CreateSwapChainForHwnd(m_dx->commandQueue.Get(), hwnd, &swapChainDesc,
                                                   nullptr, nullptr, &swapChain1);
        if (FAILED(hr))
        {
            core::Log::Error("스왑체인 생성 실패 (hr = 0x%08X)", static_cast<unsigned int>(hr));
            return false;
        }
        // 현재 백버퍼 번호(GetCurrentBackBufferIndex)를 쓰려면 IDXGISwapChain3가 필요하다
        LE_HR(swapChain1.As(&m_dx->swapChain));
        // Alt+Enter 전체 화면 전환은 쓰지 않는다
        m_dx->factory->MakeWindowAssociation(hwnd, DXGI_MWA_NO_ALT_ENTER);

        // 6. 디스크립터 힙 2개
        if (!m_dx->rtvAllocator.Init(m_dx->device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_RTV,
                                     kRtvHeapCapacity, false, L"RtvHeap"))
        {
            return false;
        }
        if (!m_dx->srvAllocator.Init(m_dx->device.Get(), D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,
                                     kSrvHeapCapacity, true, L"SharedSrvHeap"))
        {
            return false;
        }
        m_dx->deferredRelease = std::make_unique<DeferredReleaseQueue>(m_dx->srvAllocator);

        // 7. 백버퍼 RTV. 번호는 한 번 받아 두고 리사이즈할 때 다시 쓴다
        for (uint32_t i = 0; i < kFrameCount; ++i)
        {
            if (!m_dx->rtvAllocator.Allocate(m_dx->backBufferRtvIndices[i]))
            {
                return false;
            }
        }
        if (!CreateBackBufferViews())
        {
            return false;
        }

        // 8. 프레임마다 CommandAllocator, 커맨드 리스트 하나
        for (uint32_t i = 0; i < kFrameCount; ++i)
        {
            LE_HR(m_dx->device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,
                                                       IID_PPV_ARGS(&m_dx->commandAllocators[i])));
            if (i == 0)
            {
                m_dx->commandAllocators[i]->SetName(L"CommandAllocator0");
            }
            else
            {
                m_dx->commandAllocators[i]->SetName(L"CommandAllocator1");
            }
        }
        LE_HR(m_dx->device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT,
                                              m_dx->commandAllocators[0].Get(), nullptr,
                                              IID_PPV_ARGS(&m_dx->commandList)));
        m_dx->commandList->SetName(L"CommandList");
        // 만들자마자 열린 상태라서 닫아 둔다. BeginFrame에서 Reset으로 연다
        LE_HR(m_dx->commandList->Close());

        // 9. 펜스
        LE_HR(m_dx->device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&m_dx->fence)));
        m_dx->fence->SetName(L"FrameFence");
        m_dx->fenceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
        if (m_dx->fenceEvent == nullptr)
        {
            core::Log::Error("펜스 이벤트 생성 실패");
            return false;
        }

        m_frameIndex = m_dx->swapChain->GetCurrentBackBufferIndex();
        m_initialized = true;
        core::Log::Info("DX12 렌더러 초기화 완료: %u x %u", width, height);
        FlushDebugMessages();
        return true;
    }

    void DX12Renderer::Shutdown()
    {
        if (m_dx == nullptr)
        {
            return;
        }

        // 1. GPU가 하던 일을 다 끝낸 뒤에 해제한다
        if (m_initialized)
        {
            WaitIdle();
        }
        if (m_dx->deferredRelease != nullptr)
        {
            m_dx->deferredRelease->ReleaseAll();
        }
        if (m_dx->fenceEvent != nullptr)
        {
            CloseHandle(m_dx->fenceEvent);
            m_dx->fenceEvent = nullptr;
        }
        FlushDebugMessages();

        // 2. DX12 객체를 전부 해제한다
        m_dx.reset();
        m_initialized = false;
        core::Log::Info("DX12 렌더러 종료");

        // 3. 남은 객체(누수)를 보고한다. 결과는 Visual Studio 출력 창에 나온다
#ifdef _DEBUG
        ComPtr<IDXGIDebug1> dxgiDebug;
        if (SUCCEEDED(DXGIGetDebugInterface1(0, IID_PPV_ARGS(&dxgiDebug))))
        {
            dxgiDebug->ReportLiveObjects(DXGI_DEBUG_ALL,
                static_cast<DXGI_DEBUG_RLO_FLAGS>(DXGI_DEBUG_RLO_SUMMARY | DXGI_DEBUG_RLO_IGNORE_INTERNAL));
        }
#endif
    }

    void DX12Renderer::BeginFrame()
    {
        // 1. 이번에 쓸 백버퍼(프레임)를 GPU가 다 썼는지 기다린다
        m_frameIndex = m_dx->swapChain->GetCurrentBackBufferIndex();
        WaitForFrame(m_frameIndex);

        // 2. GPU가 끝낸 리소스는 이제 해제해도 된다
        m_dx->deferredRelease->Process(m_dx->fence->GetCompletedValue());

        // 3. 커맨드 기록 시작
        ID3D12CommandAllocator* allocator = m_dx->commandAllocators[m_frameIndex].Get();
        LE_HR(allocator->Reset());
        LE_HR(m_dx->commandList->Reset(allocator, nullptr));

        // 4. 백버퍼: PRESENT → RENDER_TARGET
        ID3D12Resource* backBuffer = m_dx->backBuffers[m_frameIndex].Get();
        CD3DX12_RESOURCE_BARRIER toRenderTarget = CD3DX12_RESOURCE_BARRIER::Transition(
            backBuffer, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
        m_dx->commandList->ResourceBarrier(1, &toRenderTarget);

        // 5. 지우고 렌더 타깃으로 지정
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_dx->rtvAllocator.GetCpuHandle(m_dx->backBufferRtvIndices[m_frameIndex]);
        m_dx->commandList->ClearRenderTargetView(rtv, kClearColor, 0, nullptr);
        m_dx->commandList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);

        // 6. 셰이더에서 보이는 힙은 ImGui와 공유하는 하나뿐이다
        ID3D12DescriptorHeap* heaps[1] = { m_dx->srvAllocator.GetHeap() };
        m_dx->commandList->SetDescriptorHeaps(1, heaps);
    }

    void DX12Renderer::EndFrame()
    {
        // 1. 백버퍼: RENDER_TARGET → PRESENT
        ID3D12Resource* backBuffer = m_dx->backBuffers[m_frameIndex].Get();
        CD3DX12_RESOURCE_BARRIER toPresent = CD3DX12_RESOURCE_BARRIER::Transition(
            backBuffer, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
        m_dx->commandList->ResourceBarrier(1, &toPresent);

        // 2. 기록 끝, 제출
        LE_HR(m_dx->commandList->Close());
        ID3D12CommandList* lists[1] = { m_dx->commandList.Get() };
        m_dx->commandQueue->ExecuteCommandLists(1, lists);

        // 3. 화면에 내보낸다 (수직 동기화 켬)
        HRESULT hr = m_dx->swapChain->Present(1, 0);
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
        {
            HRESULT reason = m_dx->device->GetDeviceRemovedReason();
            core::Log::Error("디바이스 제거됨: Present hr = 0x%08X, 이유 = 0x%08X",
                             static_cast<unsigned int>(hr), static_cast<unsigned int>(reason));
            FlushDebugMessages();
            LE_ASSERT(false, "Device Removed");
        }

        // 4. 이 프레임이 끝났을 때의 펜스 값을 기록해 둔다
        m_fenceValue++;
        LE_HR(m_dx->commandQueue->Signal(m_dx->fence.Get(), m_fenceValue));
        m_frameFenceValues[m_frameIndex] = m_fenceValue;

        FlushDebugMessages();
    }

    void DX12Renderer::ResizeSwapChain(uint32_t width, uint32_t height)
    {
        if (width == 0 || height == 0)
        {
            return;
        }
        if (width == m_width && height == m_height)
        {
            return;
        }

        // 1. 백버퍼를 GPU가 쓰고 있으면 ResizeBuffers가 실패한다. 다 끝날 때까지 기다린다
        WaitIdle();

        // 2. 백버퍼 참조를 모두 놓아야 ResizeBuffers를 할 수 있다
        ReleaseBackBuffers();

        // 3. 크기 변경 후 RTV 다시 만들기
        LE_HR(m_dx->swapChain->ResizeBuffers(kFrameCount, width, height, kBackBufferFormat, 0));
        m_width = width;
        m_height = height;
        CreateBackBufferViews();
        m_frameIndex = m_dx->swapChain->GetCurrentBackBufferIndex();

        core::Log::Info("스왑체인 크기 변경: %u x %u", width, height);
    }

    void DX12Renderer::WaitIdle()
    {
        // 초기화 도중에 실패했으면 큐나 펜스가 없을 수 있다
        if (!m_initialized)
        {
            return;
        }

        // 새 펜스 값을 Signal 하고, 그 값까지 GPU가 끝내기를 기다린다
        m_fenceValue++;
        LE_HR(m_dx->commandQueue->Signal(m_dx->fence.Get(), m_fenceValue));
        if (m_dx->fence->GetCompletedValue() < m_fenceValue)
        {
            LE_HR(m_dx->fence->SetEventOnCompletion(m_fenceValue, m_dx->fenceEvent));
            WaitForSingleObject(m_dx->fenceEvent, INFINITE);
        }

        // 모든 프레임이 끝났으니 프레임별 펜스 값도 지금 값으로 맞춘다
        for (uint32_t i = 0; i < kFrameCount; ++i)
        {
            m_frameFenceValues[i] = m_fenceValue;
        }
    }

    ID3D12Device* DX12Renderer::GetDevice() const
    {
        return m_dx->device.Get();
    }

    ID3D12CommandQueue* DX12Renderer::GetCommandQueue() const
    {
        return m_dx->commandQueue.Get();
    }

    ID3D12GraphicsCommandList* DX12Renderer::GetCommandList() const
    {
        return m_dx->commandList.Get();
    }

    ID3D12DescriptorHeap* DX12Renderer::GetSrvHeap() const
    {
        return m_dx->srvAllocator.GetHeap();
    }

    uint32_t DX12Renderer::GetFrameCount() const
    {
        return kFrameCount;
    }

    bool DX12Renderer::AllocateSrv(uint64_t& outCpuHandle, uint64_t& outGpuHandle)
    {
        uint32_t index = 0;
        if (!m_dx->srvAllocator.Allocate(index))
        {
            return false;
        }

        outCpuHandle = m_dx->srvAllocator.GetCpuHandle(index).ptr;
        outGpuHandle = m_dx->srvAllocator.GetGpuHandle(index).ptr;
        return true;
    }

    void DX12Renderer::FreeSrv(uint64_t cpuHandle)
    {
        D3D12_CPU_DESCRIPTOR_HANDLE handle = {};
        handle.ptr = static_cast<SIZE_T>(cpuHandle);
        uint32_t index = m_dx->srvAllocator.GetIndexFromCpuHandle(handle);

        // 지금 기록 중인 프레임이 끝나는 펜스 값 = 마지막으로 Signal 한 값 + 1
        m_dx->deferredRelease->ReleaseSrv(index, m_fenceValue + 1);
    }

    bool DX12Renderer::CreateBackBufferViews()
    {
        for (uint32_t i = 0; i < kFrameCount; ++i)
        {
            HRESULT hr = m_dx->swapChain->GetBuffer(i, IID_PPV_ARGS(&m_dx->backBuffers[i]));
            if (FAILED(hr))
            {
                core::Log::Error("백버퍼 %u 가져오기 실패 (hr = 0x%08X)", i, static_cast<unsigned int>(hr));
                return false;
            }

            if (i == 0)
            {
                m_dx->backBuffers[i]->SetName(L"BackBuffer0");
            }
            else
            {
                m_dx->backBuffers[i]->SetName(L"BackBuffer1");
            }

            D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_dx->rtvAllocator.GetCpuHandle(m_dx->backBufferRtvIndices[i]);
            m_dx->device->CreateRenderTargetView(m_dx->backBuffers[i].Get(), nullptr, rtv);
        }
        return true;
    }

    void DX12Renderer::ReleaseBackBuffers()
    {
        for (uint32_t i = 0; i < kFrameCount; ++i)
        {
            m_dx->backBuffers[i].Reset();
        }
    }

    void DX12Renderer::WaitForFrame(uint32_t frameIndex)
    {
        uint64_t valueToWait = m_frameFenceValues[frameIndex];
        if (m_dx->fence->GetCompletedValue() < valueToWait)
        {
            LE_HR(m_dx->fence->SetEventOnCompletion(valueToWait, m_dx->fenceEvent));
            WaitForSingleObject(m_dx->fenceEvent, INFINITE);
        }
    }

    void DX12Renderer::FlushDebugMessages()
    {
        // Debug Layer 메시지를 Log로 옮긴다 → Console 패널에서도 보인다
        if (m_dx == nullptr || m_dx->infoQueue == nullptr)
        {
            return;
        }

        UINT64 count = m_dx->infoQueue->GetNumStoredMessages();
        for (UINT64 i = 0; i < count; ++i)
        {
            // 1. 먼저 크기를 물어보고, 그만큼 버퍼를 만들어서 다시 받는다
            SIZE_T messageSize = 0;
            m_dx->infoQueue->GetMessage(i, nullptr, &messageSize);
            std::vector<char> buffer(messageSize);
            D3D12_MESSAGE* message = reinterpret_cast<D3D12_MESSAGE*>(buffer.data());
            if (FAILED(m_dx->infoQueue->GetMessage(i, message, &messageSize)))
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
        m_dx->infoQueue->ClearStoredMessages();
    }
}
