# Scene: 오브젝트, 트랜스폼, 메시 저장소, 레이캐스트
# 의존: Core
add_library(Scene STATIC
    include/Scene/Light.h
    include/Scene/Material.h
    include/Scene/MeshLibrary.h
    include/Scene/Scene.h
    include/Scene/SceneObject.h
    include/Scene/Transform.h
    src/Light.cpp
    src/Material.cpp
    src/MeshLibrary.cpp
    src/Scene.cpp
    src/Transform.cpp
)
target_include_directories(Scene
    PUBLIC include
    PRIVATE src
)
target_link_libraries(Scene PUBLIC Core)
le_set_module_options(Scene)
set_target_properties(Scene PROPERTIES FOLDER "Engine")
