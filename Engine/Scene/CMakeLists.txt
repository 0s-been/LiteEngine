# Scene: 오브젝트, 트랜스폼, 메시 저장소, 레이캐스트
# 의존: Core
add_library(Scene STATIC
    include/Scene/MeshLibrary.h
    src/MeshLibrary.cpp
)
target_include_directories(Scene
    PUBLIC include
    PRIVATE src
)
target_link_libraries(Scene PUBLIC Core)
le_set_module_options(Scene)
set_target_properties(Scene PROPERTIES FOLDER "Engine")
