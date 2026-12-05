# Core: 수학, 로그, 이벤트, ID, 기하
# 의존: 없음 (외부: DirectXMath - Windows SDK에 포함)
add_library(Core STATIC
    include/Core/Assert.h
    include/Core/EventBus.h
    include/Core/Frustum.h
    include/Core/Geometry.h
    include/Core/ILogSink.h
    include/Core/Intersect.h
    include/Core/Log.h
    include/Core/Math.h
    include/Core/ObjectId.h
    include/Core/Primitives.h
    src/EventBus.cpp
    src/Frustum.cpp
    src/Geometry.cpp
    src/Intersect.cpp
    src/Log.cpp
    src/Math.cpp
    src/Primitives.cpp
)
target_include_directories(Core
    PUBLIC include
    PRIVATE src
)
le_set_module_options(Core)
set_target_properties(Core PROPERTIES FOLDER "Engine")
