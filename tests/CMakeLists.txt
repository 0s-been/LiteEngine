# 테스트 실행 파일 (콘솔). ctest 또는 build/bin/<Config>/ 에서 직접 실행한다
#
# SceneTests  : Core + Scene만 링크한다. 구조 검증 시나리오 3 - DX12 / Win32 / ImGui 없이 빌드되는지 확인
# CommandTests: Editor의 Command / CommandHistory / ObjectActions (UI는 쓰지 않음)

add_executable(SceneTests
    TestHelper.h
    SceneTests.cpp
)
target_link_libraries(SceneTests PRIVATE Core Scene)
le_set_module_options(SceneTests)
set_target_properties(SceneTests PROPERTIES FOLDER "Tests")
add_test(NAME SceneTests COMMAND SceneTests)

add_executable(CommandTests
    TestHelper.h
    CommandTests.cpp
)
target_link_libraries(CommandTests PRIVATE Core Scene Editor)
le_set_module_options(CommandTests)
set_target_properties(CommandTests PROPERTIES FOLDER "Tests")
add_test(NAME CommandTests COMMAND CommandTests)
