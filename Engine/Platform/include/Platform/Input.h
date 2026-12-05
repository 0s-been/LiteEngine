#pragma once

#include "Platform/KeyCode.h"

namespace le::platform
{
    // 키보드와 마우스 상태를 저장한다. Window가 Win32 메시지를 받으면 On... 함수로 알려 준다.
    // [설계] 메시지는 프레임 중간 아무 때나 오지만, 게임 / 에디터 로직은 "이번 프레임에 눌렸나"를 알고 싶다.
    //        그래서 메시지로 받은 변화는 모아 두기만 하고, 프레임 시작(NewFrame)에 한 번에 이번 프레임 값으로 확정한다.
    //        한 프레임 안에서 눌렀다 뗀 아주 짧은 입력도 놓치지 않는다.
    class Input
    {
    public:
        Input();

        Input(const Input&) = delete;
        Input& operator=(const Input&) = delete;

        // 프레임마다 메시지 처리(PollEvents) 직후에 한 번 부른다
        void NewFrame();

        // 지금 눌려 있나
        bool IsDown(KeyCode key) const;
        bool IsDown(MouseButton button) const;
        // 이번 프레임에 새로 눌렸나 / 떼어졌나
        bool IsPressed(KeyCode key) const;
        bool IsPressed(MouseButton button) const;
        bool IsReleased(KeyCode key) const;
        bool IsReleased(MouseButton button) const;

        // 마우스 위치는 창 클라이언트 영역 기준 픽셀
        int GetMouseX() const;
        int GetMouseY() const;
        // 지난 프레임에서 이번 프레임까지 움직인 양 (픽셀)
        int GetMouseDeltaX() const;
        int GetMouseDeltaY() const;
        // 이번 프레임의 휠 칸 수 (위로 굴리면 +)
        float GetWheelDelta() const;

        // Window에서만 호출한다
        void OnKeyDown(KeyCode key);
        void OnKeyUp(KeyCode key);
        void OnMouseButtonDown(MouseButton button);
        void OnMouseButtonUp(MouseButton button);
        void OnMouseMove(int x, int y);
        void OnMouseWheel(float delta);
        void OnFocusLost();

    private:
        static const int kKeyCount = static_cast<int>(KeyCode::Count);
        static const int kButtonCount = static_cast<int>(MouseButton::Count);

        // 지금 상태 (메시지가 올 때마다 바뀐다)
        bool m_keys[kKeyCount];
        bool m_mouseButtons[kButtonCount];
        int m_mouseX;
        int m_mouseY;

        // 다음 NewFrame까지 모아 두는 변화
        bool m_pendingKeyPressed[kKeyCount];
        bool m_pendingKeyReleased[kKeyCount];
        bool m_pendingButtonPressed[kButtonCount];
        bool m_pendingButtonReleased[kButtonCount];
        float m_pendingWheel;

        // NewFrame에서 확정한 이번 프레임 값
        bool m_keyPressed[kKeyCount];
        bool m_keyReleased[kKeyCount];
        bool m_buttonPressed[kButtonCount];
        bool m_buttonReleased[kButtonCount];
        float m_wheelDelta;
        int m_mouseDeltaX;
        int m_mouseDeltaY;
        int m_lastFrameMouseX;
        int m_lastFrameMouseY;
    };
}
