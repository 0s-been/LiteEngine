#include "Renderer/DX12/DX12Renderer.h"

#include "CommandContext.h"
#include "DX12Device.h"
#include "DeferredReleaseQueue.h"
#include "DescriptorAllocator.h"
#include "SceneViewTarget.h"
#include "SwapChain.h"

#include "Core/Assert.h"
#include "Core/Log.h"

namespace le::renderer
{
    const uint32_t kRtvHeapCapacity = 16;
    const uint32_t kDsvHeapCapacity = 4;
    const uint32_t kSrvHeapCapacity = 256;
    const float kBackBufferClearColor[4] = { 0.10f, 0.10f, 0.12f, 1.0f };

    DX12Renderer::DX12Renderer()
        : m_frameIndex(0)
        , m_initialized(false)
    {
    }

    DX12Renderer::~DX12Renderer()
    {
        Shutdown();
    }

    bool DX12Renderer::Init(void* windowHandle, uint32_t width, uint32_t height)
    {
        // 1. 디바이스, 큐, 펜스
        m_device = std::make_unique<DX12Device>();
        if (!m_device->Init())
        {
            return false;
        }
        ID3D12Device* device = m_device->GetDevice();

        // 2. 디스크립터 힙
        m_rtvAllocator = std::make_unique<DescriptorAllocator>();
        if (!m_rtvAllocator->Init(device, D3D12_DESCRIPTOR_HEAP_TYPE_RTV, kRtvHeapCapacity, false, L"RtvHeap"))
        {
            return false;
        }
        m_dsvAllocator = std::make_unique<DescriptorAllocator>();
        if (!m_dsvAllocator->Init(device, D3D12_DESCRIPTOR_HEAP_TYPE_DSV, kDsvHeapCapacity, false, L"DsvHeap"))
        {
            return false;
        }
        m_srvAllocator = std::make_unique<DescriptorAllocator>();
        if (!m_srvAllocator->Init(device, D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, kSrvHeapCapacity, true, L"SharedSrvHeap"))
        {
            return false;
        }
        m_deferredRelease = std::make_unique<DeferredReleaseQueue>(*m_srvAllocator);

        // 3. 스왑체인
        m_swapChain = std::make_unique<SwapChain>(*m_device, *m_rtvAllocator);
        if (!m_swapChain->Init(static_cast<HWND>(windowHandle), width, height))
        {
            return false;
        }

        // 4. 커맨드 리스트
        m_commands = std::make_unique<CommandContext>(*m_device);
        if (!m_commands->Init())
        {
            return false;
        }

        // 5. 씬 뷰 오프스크린 타깃 (텍스처는 패널 크기를 알게 되는 첫 ResizeSceneView에서 만든다)
        m_sceneView = std::make_unique<SceneViewTarget>(*m_device, *m_rtvAllocator, *m_dsvAllocator,
                                                        *m_srvAllocator, *m_deferredRelease);
        if (!m_sceneView->Init())
        {
            return false;
        }

        m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
        m_initialized = true;
        core::Log::Info("DX12 렌더러 초기화 완료: %u x %u", width, height);
        m_device->FlushDebugMessages();
        return true;
    }

    void DX12Renderer::Shutdown()
    {
        if (m_device == nullptr)
        {
            return;
        }

        // 1. GPU가 하던 일을 다 끝낸 뒤에 해제한다
        WaitIdle();
        if (m_deferredRelease != nullptr)
        {
            m_deferredRelease->ReleaseAll();
        }

        // 2. 만든 순서의 반대로 해제한다
        if (m_sceneView != nullptr)
        {
            m_sceneView->Shutdown();
        }
        m_sceneView.reset();
        m_commands.reset();
        m_swapChain.reset();
        m_deferredRelease.reset();
        m_srvAllocator.reset();
        m_dsvAllocator.reset();
        m_rtvAllocator.reset();
        m_device.reset();
        m_initialized = false;
        core::Log::Info("DX12 렌더러 종료");

        // 3. 남은 객체(누수)를 보고한다. 결과는 Visual Studio 출력 창에 나온다
        DX12Device::ReportLiveObjects();
    }

    void DX12Renderer::BeginFrame()
    {
        // 1. 이번 백버퍼(프레임)의 지난 명령을 GPU가 다 끝내기를 기다리고 기록 시작
        m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();
        m_commands->Begin(m_frameIndex);
        ID3D12GraphicsCommandList* commandList = m_commands->GetList();

        // 2. GPU가 끝낸 리소스는 이제 해제해도 된다
        m_deferredRelease->Process(m_device->GetCompletedFenceValue());

        // 3. 백버퍼: PRESENT → RENDER_TARGET, 지우고 렌더 타깃으로 지정
        m_swapChain->GetBackBuffer(m_frameIndex).Transition(commandList, D3D12_RESOURCE_STATE_RENDER_TARGET);
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_swapChain->GetRtv(m_frameIndex);
        commandList->ClearRenderTargetView(rtv, kBackBufferClearColor, 0, nullptr);
        commandList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);

        // 4. 셰이더에서 보이는 힙은 ImGui와 공유하는 하나뿐이다
        ID3D12DescriptorHeap* heaps[1] = { m_srvAllocator->GetHeap() };
        commandList->SetDescriptorHeaps(1, heaps);
    }

    void DX12Renderer::RenderScene(const scene::MeshLibrary& meshes, const Camera& camera)
    {
        // 패널 크기를 아직 모르면(첫 프레임) 텍스처가 없다
        if (!m_sceneView->IsReady())
        {
            return;
        }

        ID3D12GraphicsCommandList* commandList = m_commands->GetList();

        // 1. 씬 뷰 텍스처에 그리기
        m_sceneView->BeginRender(commandList);
        // TODO(M2): 메시 그리기
        (void)meshes;
        (void)camera;
        m_sceneView->EndRender(commandList);

        // 2. 이 다음에 ImGui가 백버퍼에 그리기 때문에 렌더 타깃을 백버퍼로 되돌려 둔다
        D3D12_CPU_DESCRIPTOR_HANDLE rtv = m_swapChain->GetRtv(m_frameIndex);
        commandList->OMSetRenderTargets(1, &rtv, FALSE, nullptr);
    }

    void DX12Renderer::ResizeSceneView(uint32_t width, uint32_t height)
    {
        m_sceneView->Resize(width, height);
    }

    uint64_t DX12Renderer::GetSceneViewTextureId() const
    {
        return m_sceneView->GetTextureId();
    }

    void DX12Renderer::EndFrame()
    {
        ID3D12GraphicsCommandList* commandList = m_commands->GetList();

        // 1. 백버퍼: RENDER_TARGET → PRESENT
        m_swapChain->GetBackBuffer(m_frameIndex).Transition(commandList, D3D12_RESOURCE_STATE_PRESENT);

        // 2. 제출하고 화면에 내보낸다
        m_commands->Submit();
        HRESULT hr = m_swapChain->Present();
        if (hr == DXGI_ERROR_DEVICE_REMOVED || hr == DXGI_ERROR_DEVICE_RESET)
        {
            m_device->LogDeviceRemoved(hr);
            LE_ASSERT(false, "Device Removed");
        }

        // 3. 이 프레임이 끝났을 때의 펜스 값을 기록해 둔다
        uint64_t fenceValue = m_device->Signal();
        m_commands->SetFrameFenceValue(fenceValue);

        m_device->FlushDebugMessages();
    }

    void DX12Renderer::ResizeSwapChain(uint32_t width, uint32_t height)
    {
        if (width == 0 || height == 0)
        {
            return;
        }
        if (width == m_swapChain->GetWidth() && height == m_swapChain->GetHeight())
        {
            return;
        }

        // 백버퍼를 GPU가 쓰고 있으면 ResizeBuffers가 실패한다. 다 끝날 때까지 기다린다
        WaitIdle();
        m_swapChain->Resize(width, height);
        m_frameIndex = m_swapChain->GetCurrentBackBufferIndex();

        core::Log::Info("스왑체인 크기 변경: %u x %u", width, height);
    }

    void DX12Renderer::WaitIdle()
    {
        if (m_device == nullptr)
        {
            return;
        }
        m_device->WaitIdle();
    }

    ID3D12Device* DX12Renderer::GetDevice() const
    {
        return m_device->GetDevice();
    }

    ID3D12CommandQueue* DX12Renderer::GetCommandQueue() const
    {
        return m_device->GetQueue();
    }

    ID3D12GraphicsCommandList* DX12Renderer::GetCommandList() const
    {
        return m_commands->GetList();
    }

    ID3D12DescriptorHeap* DX12Renderer::GetSrvHeap() const
    {
        return m_srvAllocator->GetHeap();
    }

    uint32_t DX12Renderer::GetFrameCount() const
    {
        return kFrameCount;
    }

    uint32_t DX12Renderer::GetBackBufferFormat() const
    {
        return static_cast<uint32_t>(kBackBufferFormat);
    }

    bool DX12Renderer::AllocateSrv(uint64_t& outCpuHandle, uint64_t& outGpuHandle)
    {
        uint32_t index = 0;
        if (!m_srvAllocator->Allocate(index))
        {
            return false;
        }

        outCpuHandle = m_srvAllocator->GetCpuHandle(index).ptr;
        outGpuHandle = m_srvAllocator->GetGpuHandle(index).ptr;
        return true;
    }

    void DX12Renderer::FreeSrv(uint64_t cpuHandle)
    {
        D3D12_CPU_DESCRIPTOR_HANDLE handle = {};
        handle.ptr = static_cast<SIZE_T>(cpuHandle);
        uint32_t index = m_srvAllocator->GetIndexFromCpuHandle(handle);

        // 지금 기록 중인 프레임이 끝나는 펜스 값 = 마지막으로 Signal 한 값 + 1
        m_deferredRelease->ReleaseSrv(index, m_device->GetLastSignaledValue() + 1);
    }
}
