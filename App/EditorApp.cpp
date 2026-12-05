#include "EditorApp.h"

#include "ImGuiLayer.h"

#include "Core/Log.h"
#include "Editor/UI/Presenters/ConsolePresenter.h"
#include "Editor/UI/Presenters/EditorShellPresenter.h"
#include "Editor/UI/Views/ConsoleView.h"
#include "Editor/UI/Views/EditorShellView.h"
#include "Editor/UI/Views/InspectorView.h"
#include "Editor/UI/Views/ObjectsView.h"
#include "Editor/UI/Views/SceneView.h"
#include "Platform/Input.h"
#include "Platform/Window.h"
#include "Renderer/DX12/DX12Renderer.h"

#include <windows.h>

namespace le::app
{
    const uint32_t kInitialWindowWidth = 1600;
    const uint32_t kInitialWindowHeight = 900;
    // 최소화 중에는 그리지 않으니 CPU를 쉬게 한다
    const DWORD kMinimizedSleepMs = 10;

    EditorApp::EditorApp()
    {
    }

    EditorApp::~EditorApp()
    {
        Shutdown();
    }

    bool EditorApp::Init()
    {
        // 1. Console Presenter를 Log에 등록 (이후 로그가 Console 패널에도 나온다)
        m_consolePresenter = std::make_unique<editor::ConsolePresenter>();
        core::Log::AddSink(m_consolePresenter.get());
        core::Log::Info("LiteEditor 시작");

        // 2. Platform
        m_input = std::make_unique<platform::Input>();
        m_window = std::make_unique<platform::Window>(*m_input);
        if (!m_window->Create(L"LiteEditor", kInitialWindowWidth, kInitialWindowHeight))
        {
            return false;
        }

        // 3. Renderer
        m_renderer = std::make_unique<renderer::DX12Renderer>();
        if (!m_renderer->Init(m_window->GetNativeHandle(), m_window->GetWidth(), m_window->GetHeight()))
        {
            return false;
        }

        // 4. ImGui
        m_imgui = std::make_unique<ImGuiLayer>(*m_window, *m_renderer);
        if (!m_imgui->Init())
        {
            return false;
        }

        // 5. Editor UI: 셸과 패널 등록
        //    [설계] 패널을 추가할 때는 여기에 AddPanel 한 줄만 늘어난다
        m_shellPresenter = std::make_unique<editor::EditorShellPresenter>();
        m_shellView = std::make_unique<editor::EditorShellView>(*m_shellPresenter);
        m_shellView->AddPanel(std::make_unique<editor::ObjectsView>());
        m_shellView->AddPanel(std::make_unique<editor::SceneView>());
        m_shellView->AddPanel(std::make_unique<editor::InspectorView>());
        m_shellView->AddPanel(std::make_unique<editor::ConsoleView>(*m_consolePresenter));

        core::Log::Info("초기화 완료");
        return true;
    }

    void EditorApp::Run()
    {
        while (true)
        {
            // 1. Win32 메시지 → (ImGui 훅) → Input. 창이 닫혔으면 끝
            if (!m_window->PollEvents())
            {
                break;
            }

            // 2. File > Exit
            if (m_shellPresenter->IsExitRequested())
            {
                break;
            }

            Tick();
        }
    }

    void EditorApp::Tick()
    {
        // 프레임 순서는 docs/guide/01_Architecture.md 6절을 따른다

        // 0. 창 크기 변경 / 최소화 처리
        if (m_window->ConsumeResized())
        {
            m_renderer->ResizeSwapChain(m_window->GetWidth(), m_window->GetHeight());
        }
        if (m_window->IsWindowMinimized())
        {
            Sleep(kMinimizedSleepMs);
            return;
        }

        // TODO(M4): input.NewFrame(), shortcuts.Update(), editorCamera.Update()

        // 3. UI: View → Presenter
        m_imgui->BeginFrame();
        m_shellView->Draw();

        // TODO(M3): scene.FlushDestroyed()

        // 6. 그리기: 백버퍼 지우기 → UI → Present
        m_renderer->BeginFrame();
        m_imgui->Render();
        m_renderer->EndFrame();
    }

    void EditorApp::Shutdown()
    {
        // 1. GPU 대기
        if (m_renderer != nullptr)
        {
            m_renderer->WaitIdle();
        }

        // 2. ImGui
        if (m_imgui != nullptr)
        {
            m_imgui->Shutdown();
            m_imgui.reset();
        }

        // 3. Editor
        m_shellView.reset();
        m_shellPresenter.reset();

        // 4. Renderer
        if (m_renderer != nullptr)
        {
            m_renderer->Shutdown();
            m_renderer.reset();
        }

        // 5. Platform
        m_window.reset();
        m_input.reset();

        // 6. 마지막으로 Console Presenter를 Log에서 떼고 해제한다
        if (m_consolePresenter != nullptr)
        {
            core::Log::Info("LiteEditor 종료");
            core::Log::RemoveSink(m_consolePresenter.get());
            m_consolePresenter.reset();
        }
    }
}
