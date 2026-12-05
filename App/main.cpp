#include "EditorApp.h"

#include <windows.h>

int main()
{
    // 콘솔 출력을 UTF-8로 맞춘다
    // [주의] 소스를 /utf-8로 컴파일하기 때문에, 이걸 안 하면 콘솔(기본 CP949)에서 한글 로그가 깨진다
    SetConsoleOutputCP(CP_UTF8);

    le::app::EditorApp app;
    bool initialized = app.Init();
    if (initialized)
    {
        app.Run();
    }
    app.Shutdown();

    if (!initialized)
    {
        return 1;
    }
    return 0;
}
