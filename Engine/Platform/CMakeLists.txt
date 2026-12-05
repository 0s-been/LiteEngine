# Platform: Window, Input (Win32는 src/의 비공개 구현)
# 의존: Core (외부: user32 - 비공개)
add_library(Platform STATIC
    include/Platform/Input.h
    include/Platform/KeyCode.h
    include/Platform/Timer.h
    include/Platform/Window.h
    src/Input.cpp
    src/Timer.cpp
    src/Window.cpp
)
target_include_directories(Platform
    PUBLIC include
    PRIVATE src
)
target_link_libraries(Platform
    PUBLIC Core
    PRIVATE user32
)
le_set_module_options(Platform)
set_target_properties(Platform PROPERTIES FOLDER "Engine")
