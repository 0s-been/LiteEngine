#include "EditorApp.h"

#include "ImGuiLayer.h"

#include "Core/EventBus.h"
#include "Core/Log.h"
#include "Editor/Services/Commands/CommandHistory.h"
#include "Editor/Services/EditorCamera.h"
#include "Editor/Services/RenderSettingsStore.h"
#include "Editor/Services/ObjectActions.h"
#include "Editor/Services/Selection.h"
#include "Editor/Services/Shortcuts.h"
#include "Editor/UI/Presenters/ConsolePresenter.h"
#include "Editor/UI/Presenters/EditorShellPresenter.h"
#include "Editor/UI/Presenters/InspectorPresenter.h"
#include "Editor/UI/Presenters/ObjectListPresenter.h"
#include "Editor/UI/Presenters/ScenePresenter.h"
#include "Editor/UI/Presenters/StatsPresenter.h"
#include "Editor/UI/Presenters/RenderSettingsPresenter.h"
#include "Editor/UI/Views/ConsoleView.h"
#include "Editor/UI/Views/EditorShellView.h"
#include "Editor/UI/Views/InspectorView.h"
#include "Editor/UI/Views/ObjectListView.h"
#include "Editor/UI/Views/SceneView.h"
#include "Editor/UI/Views/StatsView.h"
#include "Editor/UI/Views/RenderSettingsView.h"
#include "Platform/Input.h"
#include "Platform/Timer.h"
#include "Platform/Window.h"
#include "Renderer/DX12/DX12Renderer.h"
#include "Scene/MeshLibrary.h"
#include "Scene/Scene.h"

#include <windows.h>

#include <string>

namespace le::app
{
    const uint32_t kInitialWindowWidth = 1600;
    const uint32_t kInitialWindowHeight = 900;
    // 최소화 중에는 그리지 않으니 CPU를 쉬게 한다
    const DWORD kMinimizedSleepMs = 10;

    // 실행 파일이 있는 폴더 (끝에 \ 포함). 셰이더는 빌드 후 이 폴더의 shaders\로 복사된다
    // [설계] 경로를 정하는 건 조립하는 쪽(App)의 일이라서 렌더러에는 폴더 경로만 넘긴다
    static std::wstring GetExecutableDirectory()
    {
        wchar_t path[MAX_PATH] = {};
        GetModuleFileNameW(nullptr, path, MAX_PATH);

        std::wstring fullPath = path;
        size_t lastSlash = fullPath.find_last_of(L"\\/");
        if (lastSlash == std::wstring::npos)
        {
            return L"";
        }
        return fullPath.substr(0, lastSlash + 1);
    }

    EditorApp::EditorApp()
    {
    }

    EditorApp::~EditorApp()
    {
        Shutdown();
    }

    bool EditorApp::Init()
    {
        // 0. 작업 폴더를 실행 파일 폴더로 고정한다.
        //    render_settings.ini와 imgui.ini는 작업 폴더에 저장되는데, Visual Studio에서 실행하면 작업 폴더가
        //    프로젝트 폴더가 되고 exe를 직접 실행하면 exe 폴더가 돼서 설정 파일이 두 군데로 나뉘었다
        std::wstring executableDirectory = GetExecutableDirectory();
        if (!executableDirectory.empty())
        {
            SetCurrentDirectoryW(executableDirectory.c_str());
        }

        // 1. Console Presenter를 Log에 등록 (이후 로그가 Console 패널에도 나온다)
        m_consolePresenter = std::make_unique<editor::ConsolePresenter>();
        core::Log::AddSink(m_consolePresenter.get());
        core::Log::Info("LiteEditor 시작");

        // 2. 도메인: 이벤트 버스, 기본 도형 메시, 씬
        m_events = std::make_unique<core::EventBus>();
        m_meshLibrary = std::make_unique<scene::MeshLibrary>();
        m_meshLibrary->CreatePrimitiveMeshes();
        m_scene = std::make_unique<scene::Scene>(*m_events);

        // 3. Platform
        m_input = std::make_unique<platform::Input>();
        m_timer = std::make_unique<platform::Timer>();
        m_window = std::make_unique<platform::Window>(*m_input);
        if (!m_window->Create(L"LiteEditor", kInitialWindowWidth, kInitialWindowHeight))
        {
            return false;
        }

        // 4. Renderer
        m_renderer = std::make_unique<renderer::DX12Renderer>();
        std::wstring shaderDirectory = GetExecutableDirectory() + L"shaders\\";
        if (!m_renderer->Init(m_window->GetNativeHandle(), m_window->GetWidth(), m_window->GetHeight(), shaderDirectory))
        {
            return false;
        }

        // 5. ImGui
        m_imgui = std::make_unique<ImGuiLayer>(*m_window, *m_renderer);
        if (!m_imgui->Init())
        {
            return false;
        }

        // 6. Editor 서비스
        m_selection = std::make_unique<editor::Selection>(*m_events);
        m_history = std::make_unique<editor::CommandHistory>();
        m_renderSettingsStore = std::make_unique<editor::RenderSettingsStore>("render_settings.ini");
        m_objectActions = std::make_unique<editor::ObjectActions>(*m_scene, *m_meshLibrary, *m_selection, *m_history);
        m_editorCamera = std::make_unique<editor::EditorCamera>();
        m_shortcuts = std::make_unique<editor::Shortcuts>(*m_scene, *m_meshLibrary, *m_selection, *m_objectActions,
                                                          *m_history, *m_editorCamera);

        // 7. Editor UI: Presenter를 만들고 View에 넘겨 패널로 등록한다
        //    [설계] 패널을 추가할 때는 여기에 Presenter 생성 한 줄 + AddPanel 한 줄만 늘어난다
        m_scenePresenter = std::make_unique<editor::ScenePresenter>(*m_scene, *m_meshLibrary, *m_selection,
                                                                    *m_editorCamera);
        m_objectListPresenter = std::make_unique<editor::ObjectListPresenter>(*m_scene, *m_selection,
                                                                              *m_objectActions, *m_shortcuts, *m_events);
        m_inspectorPresenter = std::make_unique<editor::InspectorPresenter>(*m_scene, *m_meshLibrary,
                                                                            *m_selection, *m_objectActions);
        m_statsPresenter = std::make_unique<editor::StatsPresenter>(*m_scene);
        m_renderSettingsPresenter = std::make_unique<editor::RenderSettingsPresenter>(*m_renderSettingsStore,
                                                                                      *m_editorCamera);
        m_shellPresenter = std::make_unique<editor::EditorShellPresenter>(*m_objectActions, *m_history, *m_selection,
                                                                          *m_shortcuts);
        m_shellView = std::make_unique<editor::EditorShellView>(*m_shellPresenter);
        m_shellView->AddPanel(std::make_unique<editor::ObjectListView>(*m_objectListPresenter));
        m_shellView->AddPanel(std::make_unique<editor::SceneView>(*m_scenePresenter));
        m_shellView->AddPanel(std::make_unique<editor::InspectorView>(*m_inspectorPresenter));
        m_shellView->AddPanel(std::make_unique<editor::ConsoleView>(*m_consolePresenter));
        m_shellView->AddPanel(std::make_unique<editor::StatsView>(*m_statsPresenter));
        m_shellView->AddPanel(std::make_unique<editor::RenderSettingsView>(*m_renderSettingsPresenter));

        // 8. 예제 씬
        CreateDefaultScene();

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

        // 2. 이번 프레임 입력 확정, deltaTime
        m_input->NewFrame();
        float deltaTime = m_timer->Tick();

        // 창 크기 변경 / 최소화 처리
        if (m_window->ConsumeResized())
        {
            m_renderer->ResizeSwapChain(m_window->GetWidth(), m_window->GetHeight());
        }
        if (m_window->IsWindowMinimized())
        {
            Sleep(kMinimizedSleepMs);
            return;
        }

        // 3. UI: View → Presenter
        //    씬 뷰 텍스처 ID는 렌더러 → Presenter로, 패널 크기는 Presenter → 렌더러로 App이 옮겨 준다
        m_scenePresenter->BeginFrame();
        m_scenePresenter->SetTextureId(m_renderer->GetSceneViewTextureId());
        m_statsPresenter->OnFrame(deltaTime, m_renderer->GetLastStats().drawCalls); // 드로우콜은 지난 프레임 값
        m_imgui->BeginFrame();
        m_shellView->Draw();
        m_renderer->ResizeSceneView(m_scenePresenter->GetViewportWidth(), m_scenePresenter->GetViewportHeight());

        // 4. 단축키와 카메라 (입력 분배: 글자 입력 중이면 키보드를 막고, 드래그는 씬 뷰 위에서만 시작한다)
        bool keyboardBlocked = m_imgui->IsTextInputActive();
        m_shortcuts->Update(*m_input, keyboardBlocked);
        m_editorCamera->Update(*m_input, deltaTime, m_scenePresenter->IsViewportHovered(), keyboardBlocked);

        // 5. 지울 표시가 된 오브젝트를 실제로 지운다 (ObjectDestroyed → Selection, Objects 목록 갱신)
        m_scene->FlushDestroyed();

        // 6. 그리기: 백버퍼 지우기 → 씬 뷰 텍스처에 씬 → 백버퍼에 UI → Present
        m_renderer->BeginFrame();
        renderer::Camera camera = m_editorCamera->GetCamera();
        m_renderer->SetSettings(m_renderSettingsPresenter->GetSettings());
        m_renderer->RenderScene(*m_scene, *m_meshLibrary, camera, m_selection->GetSelected());
        m_renderSettingsPresenter->SetStats(m_renderer->GetLastStats());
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
        m_inspectorPresenter.reset();
        m_statsPresenter.reset();
        m_renderSettingsPresenter.reset();
        m_objectListPresenter.reset();
        m_scenePresenter.reset();
        m_shortcuts.reset();
        m_editorCamera.reset();
        m_objectActions.reset();
        m_history.reset();
        m_renderSettingsStore.reset();
        m_selection.reset();

        // 4. Renderer
        if (m_renderer != nullptr)
        {
            m_renderer->Shutdown();
            m_renderer.reset();
        }

        // 5. Platform
        m_window.reset();
        m_timer.reset();
        m_input.reset();

        // 6. 도메인 (구독자가 모두 사라진 뒤에 이벤트 버스를 지운다)
        m_scene.reset();
        m_meshLibrary.reset();
        m_events.reset();

        // 7. 마지막으로 Console Presenter를 Log에서 떼고 해제한다
        if (m_consolePresenter != nullptr)
        {
            core::Log::Info("LiteEditor 종료");
            core::Log::RemoveSink(m_consolePresenter.get());
            m_consolePresenter.reset();
        }
    }

    void EditorApp::CreateDefaultScene()
    {
        // 사용자 조작이 아니라서 Command(Undo 기록)를 거치지 않고 Scene에 바로 만든다
        // (시작하자마자 Ctrl+Z로 예제 오브젝트가 사라지면 이상하다)
        scene::SceneObject plane;
        plane.name = "Plane";
        plane.hasMeshRenderer = true;
        plane.meshRenderer.mesh = m_meshLibrary->GetPrimitiveMesh(core::PrimitiveType::Plane);
        plane.meshRenderer.material.baseColor = scene::Color{ 0.60f, 0.60f, 0.60f, 1.0f };
        m_scene->CreateObject(plane);

        scene::SceneObject cube;
        cube.name = "Cube";
        cube.hasMeshRenderer = true;
        cube.meshRenderer.mesh = m_meshLibrary->GetPrimitiveMesh(core::PrimitiveType::Cube);
        cube.meshRenderer.material.baseColor = scene::Color{ 0.90f, 0.55f, 0.20f, 1.0f };
        cube.transform.SetPosition(core::Vec3(-1.5f, 0.5f, 0.0f));
        m_scene->CreateObject(cube);

        scene::SceneObject sphere;
        sphere.name = "Sphere";
        sphere.hasMeshRenderer = true;
        sphere.meshRenderer.mesh = m_meshLibrary->GetPrimitiveMesh(core::PrimitiveType::Sphere);
        sphere.meshRenderer.material.baseColor = scene::Color{ 0.30f, 0.60f, 0.90f, 1.0f };
        sphere.transform.SetPosition(core::Vec3(1.5f, 0.5f, 0.0f));
        m_scene->CreateObject(sphere);
    }
}
