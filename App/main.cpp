#include "Core/Log.h"
#include "Platform/Input.h"
#include "Platform/Window.h"
#include "Renderer/DX12/DX12Renderer.h"

#include <windows.h>

int main()
{
    SetConsoleOutputCP(CP_UTF8);

    // TODO(M1): 단계 확인용 임시 코드. EditorApp이 생기면 바꾼다
    le::platform::Input input;
    le::platform::Window window(input);
    if (!window.Create(L"LiteEditor", 1600, 900))
    {
        return 1;
    }
    le::renderer::DX12Renderer renderer;
    if (!renderer.Init(window.GetNativeHandle(), window.GetWidth(), window.GetHeight()))
    {
        return 1;
    }
    while (window.PollEvents())
    {
        if (window.ConsumeResized())
        {
            renderer.ResizeSwapChain(window.GetWidth(), window.GetHeight());
        }
        if (window.IsWindowMinimized())
        {
            Sleep(10);
            continue;
        }
        renderer.BeginFrame();
        renderer.EndFrame();
    }
    renderer.Shutdown();
    le::core::Log::Info("LiteEditor 종료");
    return 0;
}
