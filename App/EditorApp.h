#pragma once

#include <memory>

namespace le::core
{
    class EventBus;
}

namespace le::platform
{
    class Input;
    class Timer;
    class Window;
}

namespace le::renderer
{
    class DX12Renderer;
}

namespace le::scene
{
    class MeshLibrary;
    class Scene;
}

namespace le::editor
{
    class ConsolePresenter;
    class EditorShellPresenter;
    class CommandHistory;
    class EditorCamera;
    class EditorShellView;
    class InspectorPresenter;
    class ObjectActions;
    class ObjectListPresenter;
    class ScenePresenter;
    class StatsPresenter;
    class RenderSettingsPresenter;
    class RenderSettingsStore;
    class Selection;
    class Shortcuts;
}

namespace le::app
{
    class ImGuiLayer;

    // Composition Root. 모든 구체 클래스를 여기서 만들고 생성자로 연결한다. 에디터 로직은 두지 않는다.
    // [설계] 전역 싱글턴 대신 여기서 만든 객체를 참조로 넘긴다. 누가 누구에게 의존하는지가 Init()에 다 보인다.
    class EditorApp
    {
    public:
        EditorApp();
        ~EditorApp();

        EditorApp(const EditorApp&) = delete;
        EditorApp& operator=(const EditorApp&) = delete;

        bool Init();
        void Run();
        void Shutdown();

    private:
        void Tick();
        // 처음 실행할 때 보이는 예제 오브젝트 (평면, 큐브, 구)
        void CreateDefaultScene();

        // [주의] 멤버 선언 순서 = 생성 순서다. 의존받는 쪽을 먼저 선언한다.
        //        파괴는 Shutdown()에서 지침 순서(GPU 대기 → ImGui → Editor → Renderer → Platform)대로 직접 한다.

        // 초기화 중에 나오는 로그부터 모으려고 Console Presenter를 제일 먼저 만든다
        std::unique_ptr<editor::ConsolePresenter> m_consolePresenter;

        // 도메인(Model). 이벤트 버스는 구독하는 쪽(Selection, Presenter)보다 먼저 만들고 나중에 지운다
        std::unique_ptr<core::EventBus> m_events;
        std::unique_ptr<scene::MeshLibrary> m_meshLibrary;
        std::unique_ptr<scene::Scene> m_scene;

        std::unique_ptr<platform::Input> m_input;
        std::unique_ptr<platform::Timer> m_timer;
        std::unique_ptr<platform::Window> m_window;
        std::unique_ptr<renderer::DX12Renderer> m_renderer;
        std::unique_ptr<ImGuiLayer> m_imgui;

        std::unique_ptr<editor::Selection> m_selection;
        std::unique_ptr<editor::RenderSettingsStore> m_renderSettingsStore;
        std::unique_ptr<editor::CommandHistory> m_history;
        std::unique_ptr<editor::ObjectActions> m_objectActions;
        std::unique_ptr<editor::EditorCamera> m_editorCamera;
        std::unique_ptr<editor::Shortcuts> m_shortcuts;

        std::unique_ptr<editor::ScenePresenter> m_scenePresenter;
        std::unique_ptr<editor::ObjectListPresenter> m_objectListPresenter;
        std::unique_ptr<editor::InspectorPresenter> m_inspectorPresenter;
        std::unique_ptr<editor::StatsPresenter> m_statsPresenter;
        std::unique_ptr<editor::RenderSettingsPresenter> m_renderSettingsPresenter;
        std::unique_ptr<editor::EditorShellPresenter> m_shellPresenter;
        std::unique_ptr<editor::EditorShellView> m_shellView;
    };
}
