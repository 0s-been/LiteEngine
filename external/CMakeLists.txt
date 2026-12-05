# 외부 라이브러리 타깃
# [주의] external/ 안의 소스 파일은 수정하지 않는다. 필요한 설정은 여기 CMake에서만 한다.
#
# 버전
#   imgui   : v1.93.1-docking (https://github.com/ocornut/imgui)
#   d3dx12  : DirectX-Headers v1.614.1 의 include/directx/d3dx12*.h (https://github.com/microsoft/DirectX-Headers)
#             [주의] 최신(v1.721)은 Windows SDK 10.0.26100의 d3d12.h에 없는 타입을 써서 컴파일되지 않는다.
#                    SDK의 d3d12.h에 맞는 버전을 골랐다.

# 1. imgui 코어
#    [설계] Editor(Views)와 App이 쓴다. 백엔드는 따로 나눠서 Editor가 Win32 / DX12 백엔드를 보지 못하게 한다.
#    imgui_demo.cpp는 지금 쓰지 않아서 빌드에 넣지 않았다.
add_library(imgui STATIC
    imgui/imgui.cpp
    imgui/imgui_draw.cpp
    imgui/imgui_tables.cpp
    imgui/imgui_widgets.cpp
)
target_include_directories(imgui PUBLIC imgui)

# 2. imgui 백엔드 (Win32 + DX12) - App 전용
add_library(imgui_backends STATIC
    imgui/backends/imgui_impl_win32.cpp
    imgui/backends/imgui_impl_dx12.cpp
)
target_include_directories(imgui_backends PUBLIC imgui/backends)
target_link_libraries(imgui_backends PUBLIC imgui PRIVATE d3d12 dxgi)

# 3. d3dx12 (헤더만 있음) - Renderer 비공개 구현 전용
add_library(d3dx12 INTERFACE)
target_include_directories(d3dx12 INTERFACE d3dx12)

# Visual Studio 솔루션 탐색기에서 외부 타깃을 한 폴더에 모아 둔다
# [주의] imgui 소스는 UTF-8이라서 /utf-8 없이 컴파일하면 한국어 Windows(CP949)에서 C4819 경고가 난다
target_compile_options(imgui PRIVATE /utf-8)
target_compile_options(imgui_backends PRIVATE /utf-8)

set_property(GLOBAL PROPERTY USE_FOLDERS ON)
set_target_properties(imgui imgui_backends PROPERTIES FOLDER "External")
