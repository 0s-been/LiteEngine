#include "Platform/Window.h"

#include "Platform/Input.h"

#include "Core/Log.h"

#include <windows.h>
#include <windowsx.h>

namespace le::platform
{
    const wchar_t* kWindowClassName = L"LiteEngineWindowClass";

    // Win32 가상 키 코드를 KeyCode로 바꾼다. 에디터가 쓰지 않는 키는 Unknown.
    static KeyCode ConvertVirtualKey(WPARAM virtualKey)
    {
        // 1. 문자 키 A~Z는 가상 키 코드가 'A'~'Z'와 같다
        if (virtualKey >= 'A' && virtualKey <= 'Z')
        {
            int offset = static_cast<int>(virtualKey - 'A');
            return static_cast<KeyCode>(static_cast<int>(KeyCode::A) + offset);
        }

        // 2. F1~F12도 연속된 값이다
        if (virtualKey >= VK_F1 && virtualKey <= VK_F12)
        {
            int offset = static_cast<int>(virtualKey - VK_F1);
            return static_cast<KeyCode>(static_cast<int>(KeyCode::F1) + offset);
        }

        // 3. 나머지는 하나씩
        switch (virtualKey)
        {
        case VK_ESCAPE:
            return KeyCode::Escape;
        case VK_SPACE:
            return KeyCode::Space;
        case VK_RETURN:
            return KeyCode::Enter;
        case VK_TAB:
            return KeyCode::Tab;
        case VK_BACK:
            return KeyCode::Backspace;
        case VK_DELETE:
            return KeyCode::Delete;
        case VK_SHIFT:
            return KeyCode::Shift;
        case VK_CONTROL:
            return KeyCode::Ctrl;
        case VK_MENU:
            return KeyCode::Alt;
        default:
            return KeyCode::Unknown;
        }
    }

    // Win32 창 프로시저. 실제 처리는 Window::HandleMessage에 넘긴다.
    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        // 1. 창을 만들 때 CreateWindowExW에 넘긴 Window 포인터를 창에 저장해 둔다
        if (message == WM_NCCREATE)
        {
            CREATESTRUCTW* createStruct = reinterpret_cast<CREATESTRUCTW*>(lParam);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(createStruct->lpCreateParams));
        }

        // 2. 저장해 둔 Window 포인터를 꺼내서 처리를 넘긴다
        Window* window = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (window == nullptr)
        {
            return DefWindowProcW(hwnd, message, wParam, lParam);
        }

        // [주의] 훅에서 true가 나오면 DefWindowProc을 부르지 않고 바로 끝내야 해서,
        //        반환 값 -1은 "기본 처리로 넘겨라"라는 뜻으로 쓴다
        int64_t result = window->HandleMessage(message, wParam, lParam);
        if (result == -1)
        {
            return DefWindowProcW(hwnd, message, wParam, lParam);
        }
        return static_cast<LRESULT>(result);
    }

    Window::Window(Input& input)
        : m_input(input)
        , m_handle(nullptr)
        , m_messageHook(nullptr)
        , m_width(0)
        , m_height(0)
        , m_minimized(false)
        , m_resized(false)
    {
    }

    Window::~Window()
    {
        Destroy();
    }

    bool Window::Create(const std::wstring& title, uint32_t width, uint32_t height)
    {
        HINSTANCE instance = GetModuleHandleW(nullptr);

        // 1. 창 클래스 등록
        WNDCLASSEXW windowClass = {};
        windowClass.cbSize = sizeof(WNDCLASSEXW);
        windowClass.style = CS_HREDRAW | CS_VREDRAW;
        windowClass.lpfnWndProc = WindowProc;
        windowClass.hInstance = instance;
        windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        windowClass.lpszClassName = kWindowClassName;
        if (RegisterClassExW(&windowClass) == 0)
        {
            core::Log::Error("창 클래스 등록 실패 (GetLastError = %lu)", GetLastError());
            return false;
        }

        // 2. 클라이언트 영역이 width x height가 되도록 창 전체 크기를 계산
        RECT rect = { 0, 0, static_cast<LONG>(width), static_cast<LONG>(height) };
        AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);
        int windowWidth = rect.right - rect.left;
        int windowHeight = rect.bottom - rect.top;

        // 3. 창 생성. 마지막 인자로 this를 넘겨서 WM_NCCREATE에서 꺼내 쓴다
        HWND hwnd = CreateWindowExW(0, kWindowClassName, title.c_str(), WS_OVERLAPPEDWINDOW,
                                    CW_USEDEFAULT, CW_USEDEFAULT, windowWidth, windowHeight,
                                    nullptr, nullptr, instance, this);
        if (hwnd == nullptr)
        {
            core::Log::Error("창 생성 실패 (GetLastError = %lu)", GetLastError());
            return false;
        }
        m_handle = hwnd;

        // 4. 실제 클라이언트 크기를 저장하고 창을 보여 준다
        RECT clientRect = {};
        GetClientRect(hwnd, &clientRect);
        m_width = static_cast<uint32_t>(clientRect.right - clientRect.left);
        m_height = static_cast<uint32_t>(clientRect.bottom - clientRect.top);

        ShowWindow(hwnd, SW_SHOWDEFAULT);
        UpdateWindow(hwnd);

        core::Log::Info("창 생성: %u x %u", m_width, m_height);
        return true;
    }

    void Window::Destroy()
    {
        // [주의] 사용자가 X 버튼으로 닫으면 WM_DESTROY에서 이미 m_handle이 nullptr가 된다
        if (m_handle != nullptr)
        {
            DestroyWindow(static_cast<HWND>(m_handle));
            m_handle = nullptr;
        }

        // 클래스가 이미 해제됐으면 실패하지만 문제는 없다
        UnregisterClassW(kWindowClassName, GetModuleHandleW(nullptr));
    }

    bool Window::PollEvents()
    {
        MSG message = {};
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
        {
            if (message.message == WM_QUIT)
            {
                return false;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        return true;
    }

    void Window::SetMessageHook(MessageHook hook)
    {
        m_messageHook = hook;
    }

    void* Window::GetNativeHandle() const
    {
        return m_handle;
    }

    uint32_t Window::GetWidth() const
    {
        return m_width;
    }

    uint32_t Window::GetHeight() const
    {
        return m_height;
    }

    bool Window::IsWindowMinimized() const
    {
        return m_minimized;
    }

    bool Window::ConsumeResized()
    {
        bool resized = m_resized;
        m_resized = false;
        return resized;
    }

    int64_t Window::HandleMessage(uint32_t message, uint64_t wParam, int64_t lParam)
    {
        // 1. 훅(ImGui)이 먼저 본다
        if (m_messageHook != nullptr)
        {
            bool handled = m_messageHook(m_handle, message, wParam, lParam);
            if (handled)
            {
                return 1;
            }
        }

        // 2. 우리가 처리할 메시지
        switch (message)
        {
        case WM_SIZE:
        {
            m_width = LOWORD(lParam);
            m_height = HIWORD(lParam);
            if (wParam == SIZE_MINIMIZED)
            {
                m_minimized = true;
            }
            else
            {
                m_minimized = false;
            }
            m_resized = true;
            return 0;
        }
        case WM_DESTROY:
            // 창이 이미 파괴되었으니 핸들을 비워서 Destroy()가 다시 파괴하지 않게 한다
            m_handle = nullptr;
            PostQuitMessage(0);
            return 0;

        case WM_KEYDOWN:
        case WM_SYSKEYDOWN:
            m_input.OnKeyDown(ConvertVirtualKey(wParam));
            break; // Alt+F4 같은 시스템 키가 동작하도록 기본 처리로 넘긴다

        case WM_KEYUP:
        case WM_SYSKEYUP:
            m_input.OnKeyUp(ConvertVirtualKey(wParam));
            break;

        case WM_LBUTTONDOWN:
            m_input.OnMouseButtonDown(MouseButton::Left);
            return 0;
        case WM_LBUTTONUP:
            m_input.OnMouseButtonUp(MouseButton::Left);
            return 0;
        case WM_RBUTTONDOWN:
            m_input.OnMouseButtonDown(MouseButton::Right);
            return 0;
        case WM_RBUTTONUP:
            m_input.OnMouseButtonUp(MouseButton::Right);
            return 0;
        case WM_MBUTTONDOWN:
            m_input.OnMouseButtonDown(MouseButton::Middle);
            return 0;
        case WM_MBUTTONUP:
            m_input.OnMouseButtonUp(MouseButton::Middle);
            return 0;

        case WM_MOUSEMOVE:
        {
            int x = GET_X_LPARAM(lParam);
            int y = GET_Y_LPARAM(lParam);
            m_input.OnMouseMove(x, y);
            return 0;
        }
        case WM_MOUSEWHEEL:
        {
            float delta = static_cast<float>(GET_WHEEL_DELTA_WPARAM(wParam)) / static_cast<float>(WHEEL_DELTA);
            m_input.OnMouseWheel(delta);
            return 0;
        }
        case WM_KILLFOCUS:
            m_input.OnFocusLost();
            return 0;
        }

        // -1: 창 프로시저에서 DefWindowProc으로 넘긴다
        return -1;
    }
}
