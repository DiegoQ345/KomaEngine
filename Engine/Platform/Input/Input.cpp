#include "Input.hpp"

#include "Core/Logger.hpp"

#include <GLFW/glfw3.h>

#include <stdexcept>

namespace
{
    int MapKey(Key key)
    {
        switch (key)
        {
            case Key::W:      return GLFW_KEY_W;
            case Key::A:      return GLFW_KEY_A;
            case Key::S:      return GLFW_KEY_S;
            case Key::D:      return GLFW_KEY_D;
            case Key::Escape: return GLFW_KEY_ESCAPE;
            case Key::Space:  return GLFW_KEY_SPACE;
            case Key::Up:     return GLFW_KEY_UP;
            case Key::Down:   return GLFW_KEY_DOWN;
            case Key::Left:   return GLFW_KEY_LEFT;
            case Key::Right:  return GLFW_KEY_RIGHT;
            case Key::LeftShift:    return GLFW_KEY_LEFT_SHIFT;
            case Key::RightShift:   return GLFW_KEY_RIGHT_SHIFT;
            case Key::LeftControl:  return GLFW_KEY_LEFT_CONTROL;
            case Key::RightControl: return GLFW_KEY_RIGHT_CONTROL;
            case Key::F1:           return GLFW_KEY_F1;
            case Key::F2:           return GLFW_KEY_F2;
            case Key::F3:           return GLFW_KEY_F3;
            case Key::F4:           return GLFW_KEY_F4;
            case Key::F5:           return GLFW_KEY_F5;
            case Key::F6:           return GLFW_KEY_F6;
            case Key::F7:           return GLFW_KEY_F7;
            case Key::F8:           return GLFW_KEY_F8;
            case Key::F9:           return GLFW_KEY_F9;
            case Key::F10:          return GLFW_KEY_F10;
            case Key::F11:          return GLFW_KEY_F11;
            case Key::F12:          return GLFW_KEY_F12;
            case Key::G:            return GLFW_KEY_G;
            case Key::H:            return GLFW_KEY_H;
            case Key::J:            return GLFW_KEY_J;
            case Key::K:            return GLFW_KEY_K;
            case Key::L:            return GLFW_KEY_L;
            case Key::N:            return GLFW_KEY_N;
            case Key::M:            return GLFW_KEY_M;
            case Key::I:            return GLFW_KEY_I;
            case Key::P:            return GLFW_KEY_P;
            case Key::R:            return GLFW_KEY_R;
            case Key::T:            return GLFW_KEY_T;
            case Key::Y:            return GLFW_KEY_Y;
            case Key::U:            return GLFW_KEY_U;
        }

        return GLFW_KEY_UNKNOWN;
    }

    int MapMouseButton(MouseButton button)
    {
        switch (button)
        {
            case MouseButton::Left:   return GLFW_MOUSE_BUTTON_LEFT;
            case MouseButton::Right:  return GLFW_MOUSE_BUTTON_RIGHT;
            case MouseButton::Middle: return GLFW_MOUSE_BUTTON_MIDDLE;
        }

        return -1;
    }
}

Input::Input(GLFWwindow* window)
    : m_Window(window)
{
    if (m_Window == nullptr)
    {
        Logger::Error("Input received a null GLFWwindow handle");
        throw std::runtime_error("Input received a null GLFWwindow handle");
    }
}

void Input::Update()
{
    double x = 0.0f;
    double y = 0.0f;
    glfwGetCursorPos(m_Window, &x, &y);

    const glm::vec2 position{
        static_cast<float>(x),
        static_cast<float>(y)
    };

    if (!m_MouseInitialized)
    {
        m_LastMousePos = position;
        m_MouseDelta = glm::vec2{0.0f};
        m_MouseInitialized = true;
        return;
    }

    m_MouseDelta = position - m_LastMousePos;
    m_LastMousePos = position;
}

bool Input::IsKeyPressed(Key key) const
{
    return glfwGetKey(m_Window, MapKey(key)) == GLFW_PRESS;
}

bool Input::IsMouseButtonPressed(MouseButton button) const
{
    return glfwGetMouseButton(m_Window, MapMouseButton(button)) == GLFW_PRESS;
}

glm::vec2 Input::GetMousePosition() const
{
    double x = 0.0f;
    double y = 0.0f;
    glfwGetCursorPos(m_Window, &x, &y);

    return glm::vec2{
        static_cast<float>(x),
        static_cast<float>(y)
    };
}

glm::vec2 Input::GetMouseDelta() const
{
    return m_MouseDelta;
}
