#include "ImGuiLayer.h"

#include "Core/Assert.h"
#include "Core/Log.h"
#include "Platform/Window.h"
#include "Renderer/DX12/DX12Renderer.h"

#include <imgui.h>
#include <imgui_impl_dx12.h>
#include <imgui_impl_win32.h>

#include <windows.h>
#include <d3d12.h>

// imgui_impl_win32.h에는 이 선언이 주석으로 막혀 있어서 직접 선언한다 (windows.h 의존을 피하려는 imgui 쪽 설계)
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace le::app
{
    const float kFontSize = 16.0f;
    // [주의] ImGui 기본 폰트에는 한글이 없어서 로그의 한글이 ?로 나온다. Windows 기본 한글 폰트를 쓴다
    const char* kKoreanFontPath = "C:\\Windows\\Fonts\\malgun.ttf";

    // Window의 메시지 훅. ImGui가 마우스 / 키보드 메시지를 먼저 받는다
    static bool HandleWin32Message(void* windowHandle, uint32_t message, uint64_t wParam, int64_t lParam)
    {
        LRESULT result = ImGui_ImplWin32_WndProcHandler(static_cast<HWND>(windowHandle), message,
                                                        static_cast<WPARAM>(wParam), static_cast<LPARAM>(lParam));
        if (result != 0)
        {
            return true;
        }
        return false;
    }

    // ImGui DX12 백엔드가 폰트 텍스처 등을 위해 SRV 슬롯을 달라고 할 때 호출된다
    static void AllocateSrvForImGui(ImGui_ImplDX12_InitInfo* info,
                                    D3D12_CPU_DESCRIPTOR_HANDLE* outCpuHandle,
                                    D3D12_GPU_DESCRIPTOR_HANDLE* outGpuHandle)
    {
        renderer::DX12Renderer* dx12Renderer = static_cast<renderer::DX12Renderer*>(info->UserData);

        uint64_t cpuHandle = 0;
        uint64_t gpuHandle = 0;
        bool allocated = dx12Renderer->AllocateSrv(cpuHandle, gpuHandle);
        LE_ASSERT(allocated, "ImGui에 줄 SRV 슬롯이 부족합니다");

        outCpuHandle->ptr = static_cast<SIZE_T>(cpuHandle);
        outGpuHandle->ptr = static_cast<UINT64>(gpuHandle);
    }

    static void FreeSrvForImGui(ImGui_ImplDX12_InitInfo* info,
                                D3D12_CPU_DESCRIPTOR_HANDLE cpuHandle,
                                D3D12_GPU_DESCRIPTOR_HANDLE /*gpuHandle*/)
    {
        renderer::DX12Renderer* dx12Renderer = static_cast<renderer::DX12Renderer*>(info->UserData);
        dx12Renderer->FreeSrv(static_cast<uint64_t>(cpuHandle.ptr));
    }

    ImGuiLayer::ImGuiLayer(platform::Window& window, renderer::DX12Renderer& renderer)
        : m_window(window)
        , m_renderer(renderer)
        , m_initialized(false)
    {
    }

    ImGuiLayer::~ImGuiLayer()
    {
        Shutdown();
    }

    bool ImGuiLayer::Init()
    {
        // 1. 컨텍스트와 설정
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        // 멀티 뷰포트(패널을 OS 창 밖으로 꺼내기)는 가볍게 가려고 켜지 않았다
        ImGui::StyleColorsDark();

        // 2. 한글 폰트
        DWORD fontAttributes = GetFileAttributesA(kKoreanFontPath);
        if (fontAttributes != INVALID_FILE_ATTRIBUTES)
        {
            io.Fonts->AddFontFromFileTTF(kKoreanFontPath, kFontSize);
        }
        else
        {
            core::Log::Warn("한글 폰트를 찾지 못해 기본 폰트를 씁니다: %s", kKoreanFontPath);
        }

        // 3. Win32 백엔드
        if (!ImGui_ImplWin32_Init(m_window.GetNativeHandle()))
        {
            core::Log::Error("ImGui Win32 백엔드 초기화 실패");
            return false;
        }

        // 4. DX12 백엔드 (external/imgui/examples/example_win32_directx12 기준)
        ImGui_ImplDX12_InitInfo initInfo;
        initInfo.Device = m_renderer.GetDevice();
        initInfo.CommandQueue = m_renderer.GetCommandQueue();
        initInfo.NumFramesInFlight = static_cast<int>(m_renderer.GetFrameCount());
        initInfo.RTVFormat = static_cast<DXGI_FORMAT>(m_renderer.GetBackBufferFormat());
        initInfo.DSVFormat = DXGI_FORMAT_UNKNOWN;
        initInfo.UserData = &m_renderer;
        initInfo.SrvDescriptorHeap = m_renderer.GetSrvHeap();
        initInfo.SrvDescriptorAllocFn = AllocateSrvForImGui;
        initInfo.SrvDescriptorFreeFn = FreeSrvForImGui;
        if (!ImGui_ImplDX12_Init(&initInfo))
        {
            core::Log::Error("ImGui DX12 백엔드 초기화 실패");
            ImGui_ImplWin32_Shutdown();
            return false;
        }

        // 5. 이제부터 Win32 메시지를 ImGui가 먼저 본다
        //    [주의] 컨텍스트가 생기기 전에 훅을 걸면 ImGui 함수가 빈 컨텍스트에 접근해서 터진다
        m_window.SetMessageHook(HandleWin32Message);

        m_initialized = true;
        core::Log::Info("ImGui 초기화 완료 (%s)", IMGUI_VERSION);
        return true;
    }

    void ImGuiLayer::Shutdown()
    {
        if (!m_initialized)
        {
            return;
        }

        // 훅부터 떼어야 종료 중에 오는 메시지가 지워진 컨텍스트로 가지 않는다
        m_window.SetMessageHook(nullptr);

        ImGui_ImplDX12_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        m_initialized = false;
    }

    void ImGuiLayer::BeginFrame()
    {
        ImGui_ImplDX12_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
    }

    bool ImGuiLayer::IsTextInputActive() const
    {
        if (!m_initialized)
        {
            return false;
        }
        return ImGui::GetIO().WantTextInput;
    }

    void ImGuiLayer::Render()
    {
        ImGui::Render();
        ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), m_renderer.GetCommandList());
    }
}
