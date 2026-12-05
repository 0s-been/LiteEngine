# App: 조립(Composition Root), 메인 루프, ImGui 백엔드 연결
# 의존: 전부
add_executable(LiteEditor
    main.cpp
    EditorApp.h
    EditorApp.cpp
    ImGuiLayer.h
    ImGuiLayer.cpp
)
target_link_libraries(LiteEditor PRIVATE
    Core Scene Platform Renderer Editor
    imgui imgui_backends
    d3d12 dxgi
)
le_set_module_options(LiteEditor)
