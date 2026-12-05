#include "Platform/Input.h"

namespace le::platform
{
    Input::Input()
        : m_mouseX(0)
        , m_mouseY(0)
        , m_wheelDelta(0.0f)
    {
        for (int i = 0; i < static_cast<int>(KeyCode::Count); ++i)
        {
            m_keys[i] = false;
        }
        for (int i = 0; i < static_cast<int>(MouseButton::Count); ++i)
        {
            m_mouseButtons[i] = false;
        }
    }

    bool Input::IsDown(KeyCode key) const
    {
        return m_keys[static_cast<int>(key)];
    }

    bool Input::IsDown(MouseButton button) const
    {
        return m_mouseButtons[static_cast<int>(button)];
    }

    int Input::GetMouseX() const
    {
        return m_mouseX;
    }

    int Input::GetMouseY() const
    {
        return m_mouseY;
    }

    void Input::OnKeyDown(KeyCode key)
    {
        if (key == KeyCode::Unknown)
        {
            return;
        }
        m_keys[static_cast<int>(key)] = true;
    }

    void Input::OnKeyUp(KeyCode key)
    {
        if (key == KeyCode::Unknown)
        {
            return;
        }
        m_keys[static_cast<int>(key)] = false;
    }

    void Input::OnMouseButtonDown(MouseButton button)
    {
        m_mouseButtons[static_cast<int>(button)] = true;
    }

    void Input::OnMouseButtonUp(MouseButton button)
    {
        m_mouseButtons[static_cast<int>(button)] = false;
    }

    void Input::OnMouseMove(int x, int y)
    {
        m_mouseX = x;
        m_mouseY = y;
    }

    void Input::OnMouseWheel(float delta)
    {
        // 한 프레임에 휠 메시지가 여러 번 올 수 있어서 더한다
        m_wheelDelta += delta;
    }

    void Input::OnFocusLost()
    {
        // [주의] Alt+Tab 등으로 포커스를 잃으면 KeyUp 메시지가 오지 않는다.
        //        그대로 두면 키가 계속 눌린 상태로 남기 때문에 전부 뗀 상태로 만든다.
        for (int i = 0; i < static_cast<int>(KeyCode::Count); ++i)
        {
            m_keys[i] = false;
        }
        for (int i = 0; i < static_cast<int>(MouseButton::Count); ++i)
        {
            m_mouseButtons[i] = false;
        }
    }
}
