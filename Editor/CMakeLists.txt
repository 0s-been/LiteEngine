# Editor: Services(선택, Undo, 카메라, 단축키) / UI(Presenters, Views)
# 의존: Core, Scene, Platform, Renderer(Camera 타입만) (외부: imgui - Views만)
# [주의] "Renderer는 Camera만", "imgui는 Views만" 규칙은 CMake로 막을 수 없어서
#        tools/check_includes.py로 검사한다.
add_library(Editor STATIC
    # Presenters (ImGui include 금지)
    include/Editor/UI/Presenters/ConsolePresenter.h
    include/Editor/UI/Presenters/EditorShellPresenter.h
    include/Editor/UI/Presenters/ScenePresenter.h
    src/UI/Presenters/ConsolePresenter.cpp
    src/UI/Presenters/EditorShellPresenter.cpp
    src/UI/Presenters/ScenePresenter.cpp

    # Views (ImGui는 여기서만)
    include/Editor/UI/Views/IPanel.h
    include/Editor/UI/Views/ConsoleView.h
    include/Editor/UI/Views/EditorShellView.h
    include/Editor/UI/Views/InspectorView.h
    include/Editor/UI/Views/ObjectsView.h
    include/Editor/UI/Views/SceneView.h
    src/UI/Views/ConsoleView.cpp
    src/UI/Views/EditorShellView.cpp
    src/UI/Views/InspectorView.cpp
    src/UI/Views/ObjectsView.cpp
    src/UI/Views/SceneView.cpp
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
