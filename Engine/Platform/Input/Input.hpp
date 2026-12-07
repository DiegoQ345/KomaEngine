#pragma once

#include <glm/vec2.hpp>

struct GLFWwindow;

enum class Key
{
    W,
    A,
    S,
    D,
    Escape,
    Space,
    Up,
    Down,
    Left,
    Right,
    LeftShift,
    RightShift,
    LeftControl,
    RightControl,
    F1,
    F2,
    F3,
    F4,
    F5,
    F6,
    F7,
    F8,
    F9,
    F10,
    F11,
    F12,
    G,
    H,
    J,
    K,
    L,
    N,
    M,
    I,
    P,
    R,
    T,
    Y,
    U
};

enum class MouseButton
{
    Left,
    Right,
    Middle
};

class Input
{
public:
    explicit Input(GLFWwindow* window);
    ~Input() = default;

    Input(const Input&) = delete;
    Input& operator=(const Input&) = delete;

    void Update();

    bool IsKeyPressed(Key key) const;
    bool IsKeyDown(Key key) const { return IsKeyPressed(key); }
    bool IsMouseButtonPressed(MouseButton button) const;
    glm::vec2 GetMousePosition() const;
    glm::vec2 GetMouseDelta() const;

private:
    GLFWwindow* m_Window;

    glm::vec2 m_LastMousePos{0.0f};
    glm::vec2 m_MouseDelta{0.0f};
    bool m_MouseInitialized = false;
};
