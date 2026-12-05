#include "Core/Log.h"
#include "Editor/EditorModule.h"
#include "Platform/PlatformModule.h"
#include "Renderer/RendererModule.h"
#include "Scene/SceneModule.h"

#include <windows.h>

int main()
{
    // 1. 콘솔 출력을 UTF-8로 맞춘다
    // [주의] 소스를 /utf-8로 컴파일하기 때문에, 이걸 안 하면 콘솔(기본 CP949)에서 한글 로그가 깨진다
    SetConsoleOutputCP(CP_UTF8);

    le::core::Log::Info("LiteEditor 시작");

    // 2. 모든 모듈이 링크되는지 확인한다
    // TODO(M1): EditorApp이 생기면 이 확인 코드를 지운다
    le::core::Log::Info("모듈 연결 확인: Core, %s, %s, %s, %s",
                        le::scene::GetModuleName(),
                        le::platform::GetModuleName(),
                        le::renderer::GetModuleName(),
                        le::editor::GetModuleName());

    le::core::Log::Info("LiteEditor 종료");
    return 0;
}
