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

# 셰이더(assets/shaders)를 실행 파일 옆 shaders/ 폴더로 복사한다
# [주의] .hlsl을 소스 목록에 넣으면 Visual Studio가 FXC로 컴파일하려고 해서 넣지 않았다
add_custom_command(TARGET LiteEditor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/assets/shaders
            $<TARGET_FILE_DIR:LiteEditor>/shaders
    COMMENT "셰이더 복사"
)

# 노멀맵 텍스처(assets/textures)도 실행 파일 옆 textures/ 폴더로 복사한다
add_custom_command(TARGET LiteEditor POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/assets/textures
            $<TARGET_FILE_DIR:LiteEditor>/textures
    COMMENT "텍스처 복사"
)
