# LiteEngine 루트 CMake
# [설계] 모듈마다 static library 타깃을 하나씩 만든다.
#        target_link_libraries에 적은 모듈의 include/ 폴더만 보이기 때문에,
#        의존성 표(docs/guide/01_Architecture.md 3절)에 없는 include는 컴파일 에러가 난다.
cmake_minimum_required(VERSION 3.25)

project(LiteEngine LANGUAGES CXX)

# 1. C++ 표준
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# 2. 출력 경로: 실행 파일은 build/bin/<Config>/, 라이브러리는 build/lib/<Config>/
#    (Visual Studio 생성기는 뒤에 <Config> 폴더를 알아서 붙인다)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# 3. 우리 모듈에만 붙이는 공통 컴파일 옵션
#    external/ 코드에는 붙이지 않는다. (/W4 경고를 우리가 고칠 수 없기 때문)
function(le_set_module_options targetName)
    target_compile_options(${targetName} PRIVATE /W4 /permissive- /utf-8)
    target_compile_definitions(${targetName} PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
endfunction()

# 4. 외부 라이브러리 (imgui, d3dx12)
add_subdirectory(external)

# 5. 모듈 (안쪽 → 바깥 순서)
add_subdirectory(Engine/Core)
add_subdirectory(Engine/Scene)
add_subdirectory(Engine/Platform)
add_subdirectory(Engine/Renderer)
add_subdirectory(Editor)
add_subdirectory(App)

# 7. 테스트 (콘솔 실행 파일)
enable_testing()
add_subdirectory(tests)

# 6. Visual Studio에서 F5를 누르면 에디터가 실행되도록 시작 프로젝트 지정
set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT LiteEditor)
