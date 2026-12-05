#pragma once

#include <cstdint>
#include <string>

namespace le::platform
{
    class Input;

    // Win32 메시지를 다른 곳(ImGui)이 먼저 볼 수 있게 하는 훅.
    // 매개변수는 HWND, UINT, WPARAM, LPARAM을 windows.h 없이 표현한 것이다.
    // true를 돌려주면 그 메시지는 처리된 것으로 보고 Window는 더 이상 처리하지 않는다.
    using MessageHook = bool (*)(void* windowHandle, uint32_t message, uint64_t wParam, int64_t lParam);

    // Win32 창 하나를 만들고 메시지를 처리한다. 입력 메시지는 Input에 전달한다.
    // [설계] 공개 헤더에 windows.h를 넣지 않으려고 HWND를 void*로 들고 있다.
    class Window
    {
    public:
        explicit Window(Input& input);
        ~Window();

        Window(const Window&) = delete;
        Window& operator=(const Window&) = delete;

        bool Create(const std::wstring& title, uint32_t width, uint32_t height);
        void Destroy();

        // 쌓인 메시지를 모두 처리한다. 창이 닫혔으면 false를 돌려준다.
        bool PollEvents();

        void SetMessageHook(MessageHook hook);

        void* GetNativeHandle() const;
        uint32_t GetWidth() const;
        uint32_t GetHeight() const;
        bool IsWindowMinimized() const; // [주의] IsMinimized는 windowsx.h의 매크로(IsIconic)와 이름이 겹쳐서 쓰지 않는다

        // 지난번 호출 이후 크기가 바뀌었으면 true를 돌려주고 표시를 지운다
        bool ConsumeResized();

        // [주의] Window.cpp의 창 프로시저에서만 호출한다
        int64_t HandleMessage(uint32_t message, uint64_t wParam, int64_t lParam);

    private:
        Input& m_input;
        void* m_handle;
        MessageHook m_messageHook;
        uint32_t m_width;
        uint32_t m_height;
        bool m_minimized;
        bool m_resized;
    };
}
