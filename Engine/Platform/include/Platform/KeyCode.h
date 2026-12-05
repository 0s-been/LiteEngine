#pragma once

namespace le::platform
{
    // 에디터가 쓰는 키. Win32 가상 키 코드는 Window.cpp 안에서만 이 값으로 바꾼다.
    // [설계] 바깥 모듈이 VK_ 상수(windows.h)를 몰라도 키를 다룰 수 있게 하려고 따로 정의했다.
    enum class KeyCode
    {
        Unknown = 0,

        A, B, C, D, E, F, G, H, I, J, K, L, M,
        N, O, P, Q, R, S, T, U, V, W, X, Y, Z,

        F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12,

        Escape,
        Space,
        Enter,
        Tab,
        Backspace,
        Delete,
        Shift,
        Ctrl,
        Alt,

        Count // 배열 크기용. 실제 키가 아니다
    };

    enum class MouseButton
    {
        Left = 0,
        Right,
        Middle,

        Count
    };
}
