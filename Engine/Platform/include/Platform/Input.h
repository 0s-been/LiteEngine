#pragma once

#include "Platform/KeyCode.h"

namespace le::platform
{
    // 키보드와 마우스의 현재 상태를 저장한다. Window가 Win32 메시지를 받으면 On... 함수로 알려 준다.
    // TODO(M4): 이번 프레임에 눌림 / 뗌(IsPressed / IsReleased), 마우스 델타, deltaTime을 추가한다.
    class Input
    {
    public:
        Input();

        Input(const Input&) = delete;
        Input& operator=(const Input&) = delete;

        // 상태 조회
        bool IsDown(KeyCode key) const;
        bool IsDown(MouseButton button) const;
        int GetMouseX() const;
        int GetMouseY() const;

        // Window에서만 호출한다
        void OnKeyDown(KeyCode key);
        void OnKeyUp(KeyCode key);
        void OnMouseButtonDown(MouseButton button);
        void OnMouseButtonUp(MouseButton button);
        void OnMouseMove(int x, int y);
        void OnMouseWheel(float delta);
        void OnFocusLost();

    private:
        bool m_keys[static_cast<int>(KeyCode::Count)];
        bool m_mouseButtons[static_cast<int>(MouseButton::Count)];
        int m_mouseX;
        int m_mouseY;
        float m_wheelDelta;
    };
}
