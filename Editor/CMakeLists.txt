# Editor: Services(선택, Undo, 카메라, 단축키) / UI(Presenters, Views)
# 의존: Core, Scene, Platform, Renderer(Camera 타입만) (외부: imgui - Views만)
# [주의] "Renderer는 Camera만", "imgui는 Views만" 규칙은 CMake로 막을 수 없어서
#        tools/check_includes.py로 검사한다.
add_library(Editor STATIC
    # Services (Model 쪽 에디터 기능)
    include/Editor/Services/Commands/CommandHistory.h
    include/Editor/Services/Commands/ICommand.h
    include/Editor/Services/Commands/ObjectCommands.h
    include/Editor/Services/Commands/PropertyCommands.h
    include/Editor/Services/EditorCamera.h
    include/Editor/Services/RenderSettingsStore.h
    include/Editor/Services/ObjectActions.h
    include/Editor/Services/Selection.h
    include/Editor/Services/Shortcuts.h
    src/Services/Commands/CommandHistory.cpp
    src/Services/Commands/ObjectCommands.cpp
    src/Services/Commands/PropertyCommands.cpp
    src/Services/EditorCamera.cpp
    src/Services/RenderSettingsStore.cpp
    src/Services/ObjectActions.cpp
    src/Services/Selection.cpp
    src/Services/Shortcuts.cpp

    # Presenters (ImGui include 금지)
    include/Editor/UI/Presenters/ConsolePresenter.h
    include/Editor/UI/Presenters/EditorShellPresenter.h
    include/Editor/UI/Presenters/InspectorPresenter.h
    include/Editor/UI/Presenters/ObjectListPresenter.h
    include/Editor/UI/Presenters/RenderSettingsPresenter.h
    include/Editor/UI/Presenters/ScenePresenter.h
    include/Editor/UI/Presenters/StatsPresenter.h
    src/UI/Presenters/ConsolePresenter.cpp
    src/UI/Presenters/EditorShellPresenter.cpp
    src/UI/Presenters/InspectorPresenter.cpp
    src/UI/Presenters/ObjectListPresenter.cpp
    src/UI/Presenters/RenderSettingsPresenter.cpp
    src/UI/Presenters/ScenePresenter.cpp
    src/UI/Presenters/StatsPresenter.cpp

    # Views (ImGui는 여기서만)
    include/Editor/UI/Views/IPanel.h
    include/Editor/UI/Views/ConsoleView.h
    include/Editor/UI/Views/EditorShellView.h
    include/Editor/UI/Views/InspectorView.h
    include/Editor/UI/Views/ObjectListView.h
    include/Editor/UI/Views/RenderSettingsView.h
    include/Editor/UI/Views/SceneView.h
    include/Editor/UI/Views/StatsView.h
    src/UI/Views/ConsoleView.cpp
    src/UI/Views/EditorShellView.cpp
    src/UI/Views/InspectorView.cpp
    src/UI/Views/ObjectListView.cpp
    src/UI/Views/RenderSettingsView.cpp
    src/UI/Views/SceneView.cpp
    src/UI/Views/StatsView.cpp
)
target_include_directories(Editor
    PUBLIC include
    PRIVATE src
)
target_link_libraries(Editor
    PUBLIC Core Scene Platform Renderer
    PRIVATE imgui
)
le_set_module_options(Editor)
