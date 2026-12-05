#include "Platform/Input.h"

namespace le::platform
{
    Input::Input()
        : m_mouseX(0)
        , m_mouseY(0)
        , m_pendingWheel(0.0f)
        , m_wheelDelta(0.0f)
        , m_mouseDeltaX(0)
        , m_mouseDeltaY(0)
        , m_lastFrameMouseX(0)
        , m_lastFrameMouseY(0)
    {
        for (int i = 0; i < kKeyCount; ++i)
        {
            m_keys[i] = false;
            m_pendingKeyPressed[i] = false;
            m_pendingKeyReleased[i] = false;
            m_keyPressed[i] = false;
            m_keyReleased[i] = false;
        }
        for (int i = 0; i < kButtonCount; ++i)
        {
            m_mouseButtons[i] = false;
            m_pendingButtonPressed[i] = false;
            m_pendingButtonReleased[i] = false;
            m_buttonPressed[i] = false;
            m_buttonReleased[i] = false;
        }
    }

    void Input::NewFrame()
    {
        // 1. 모아 둔 눌림 / 뗌을 이번 프레임 값으로 옮기고 비운다
        for (int i = 0; i < kKeyCount; ++i)
        {
            m_keyPressed[i] = m_pendingKeyPressed[i];
            m_keyReleased[i] = m_pendingKeyReleased[i];
            m_pendingKeyPressed[i] = false;
            m_pendingKeyReleased[i] = false;
        }
        for (int i = 0; i < kButtonCount; ++i)
        {
            m_buttonPressed[i] = m_pendingButtonPressed[i];
            m_buttonReleased[i] = m_pendingButtonReleased[i];
            m_pendingButtonPressed[i] = false;
            m_pendingButtonReleased[i] = false;
        }

        // 2. 휠
        m_wheelDelta = m_pendingWheel;
        m_pendingWheel = 0.0f;

        // 3. 마우스 이동량 = 지금 위치 - 지난 프레임 위치
        m_mouseDeltaX = m_mouseX - m_lastFrameMouseX;
        m_mouseDeltaY = m_mouseY - m_lastFrameMouseY;
        m_lastFrameMouseX = m_mouseX;
        m_lastFrameMouseY = m_mouseY;
    }

    bool Input::IsDown(KeyCode key) const
    {
        return m_keys[static_cast<int>(key)];
    }

    bool Input::IsDown(MouseButton button) const
    {
        return m_mouseButtons[static_cast<int>(button)];
    }

    bool Input::IsPressed(KeyCode key) const
    {
        return m_keyPressed[static_cast<int>(key)];
    }

    bool Input::IsPressed(MouseButton button) const
    {
        return m_buttonPressed[static_cast<int>(button)];
    }

    bool Input::IsReleased(KeyCode key) const
    {
        return m_keyReleased[static_cast<int>(key)];
    }

    bool Input::IsReleased(MouseButton button) const
    {
        return m_buttonReleased[static_cast<int>(button)];
    }

    int Input::GetMouseX() const
    {
        return m_mouseX;
    }

    int Input::GetMouseY() const
    {
        return m_mouseY;
    }

    int Input::GetMouseDeltaX() const
    {
        return m_mouseDeltaX;
    }

    int Input::GetMouseDeltaY() const
    {
        return m_mouseDeltaY;
    }

    float Input::GetWheelDelta() const
    {
        return m_wheelDelta;
    }

    void Input::OnKeyDown(KeyCode key)
    {
        if (key == KeyCode::Unknown)
        {
            return;
        }

        int index = static_cast<int>(key);
        // [주의] 키를 누르고 있으면 Windows가 WM_KEYDOWN을 계속 보낸다(자동 반복).
        //        이미 눌려 있던 키는 "새로 눌림"으로 치지 않는다.
        if (!m_keys[index])
        {
            m_pendingKeyPressed[index] = true;
        }
        m_keys[index] = true;
    }

    void Input::OnKeyUp(KeyCode key)
    {
        if (key == KeyCode::Unknown)
        {
            return;
        }

        int index = static_cast<int>(key);
        if (m_keys[index])
        {
            m_pendingKeyReleased[index] = true;
        }
        m_keys[index] = false;
    }

    void Input::OnMouseButtonDown(MouseButton button)
    {
        int index = static_cast<int>(button);
        m_mouseButtons[index] = true;
        m_pendingButtonPressed[index] = true;
    }

    void Input::OnMouseButtonUp(MouseButton button)
    {
        int index = static_cast<int>(button);
        m_mouseButtons[index] = false;
        m_pendingButtonReleased[index] = true;
    }

    void Input::OnMouseMove(int x, int y)
    {
        m_mouseX = x;
        m_mouseY = y;
    }

    void Input::OnMouseWheel(float delta)
    {
        // 한 프레임에 휠 메시지가 여러 번 올 수 있어서 더한다
        m_pendingWheel += delta;
    }

    void Input::OnFocusLost()
    {
        // [주의] Alt+Tab 등으로 포커스를 잃으면 KeyUp 메시지가 오지 않는다.
        //        그대로 두면 키가 계속 눌린 상태로 남기 때문에 전부 뗀 상태로 만든다.
        for (int i = 0; i < kKeyCount; ++i)
        {
            if (m_keys[i])
            {
                m_pendingKeyReleased[i] = true;
            }
            m_keys[i] = false;
            m_pendingKeyPressed[i] = false;
        }
        for (int i = 0; i < kButtonCount; ++i)
        {
            if (m_mouseButtons[i])
            {
                m_pendingButtonReleased[i] = true;
            }
            m_mouseButtons[i] = false;
            m_pendingButtonPressed[i] = false;
        }
    }
}
