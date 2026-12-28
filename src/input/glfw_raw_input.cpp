#include "retronomicon/input/glfw_raw_input.h"
#include "retronomicon/input/glfw_key.h"

#include <algorithm>

namespace retronomicon::opengl::input {

    GLFWRawInput::GLFWRawInput(GLFWwindow* window)
        : m_window(window), m_mouseX(0.0), m_mouseY(0.0), m_mouseButtons(0) {
        // Keep a press until poll() has read it, even if the key is already up again.
        glfwSetInputMode(m_window, GLFW_STICKY_KEYS, GLFW_TRUE);
        glfwSetInputMode(m_window, GLFW_STICKY_MOUSE_BUTTONS, GLFW_TRUE);
    }

    void GLFWRawInput::poll() {
        m_events.clear();
        glfwPollEvents();

        // Mouse state
        glfwGetCursorPos(m_window, &m_mouseX, &m_mouseY);
        // Report output pixels, which differ from window units on high-DPI displays.
        int windowWidth = 0, windowHeight = 0, outputWidth = 0, outputHeight = 0;
        glfwGetWindowSize(m_window, &windowWidth, &windowHeight);
        glfwGetFramebufferSize(m_window, &outputWidth, &outputHeight);
        if (windowWidth > 0 && windowHeight > 0) {
            m_mouseX *= double(outputWidth) / windowWidth;
            m_mouseY *= double(outputHeight) / windowHeight;
        }

        std::vector<GLFWgamepadstate> gamepads;
        for (int id = GLFW_JOYSTICK_1; id <= GLFW_JOYSTICK_LAST; ++id) {
            GLFWgamepadstate gamepad;
            if (glfwGetGamepadState(id, &gamepad)) gamepads.push_back(gamepad);
        }

        // Read all keys here, because reading a sticky key resets it.
        const auto isDown = [&](Key key) {
            const int button = toGLFWButton(key);
            if (button >= 0) {
                return std::any_of(gamepads.begin(), gamepads.end(), [&](const auto& gamepad) {
                    return gamepad.buttons[button] == GLFW_PRESS;
                });
            }
            const int trigger = toGLFWTrigger(key);
            if (trigger >= 0) {
                // GLFW reports triggers from -1 to 1.
                return std::any_of(gamepads.begin(), gamepads.end(), [&](const auto& gamepad) {
                    return gamepad.axes[trigger] > 0.0f;
                });
            }
            const int code = toGLFWKey(key);
            if (code < 0) return false;
            const auto read = [&] {
                return (code <= GLFW_MOUSE_BUTTON_LAST ? glfwGetMouseButton(m_window, code)
                                                       : glfwGetKey(m_window, code)) == GLFW_PRESS;
            };
            // A released sticky key still reads as pressed once. That is a new tap only if
            // the key was up before. Otherwise the second read gives its real state.
            const bool pressed = read();
            return pressed && isKeyPressed(key) ? read() : pressed;
        };
        for (std::size_t i = 0; i < m_pressed.size(); ++i) {
            m_pressed.set(i, isDown(static_cast<Key>(i)));
        }

        m_mouseButtons = 0;
        if (isKeyPressed(Key::MouseLeft)) m_mouseButtons |= 1 << 0;
        if (isKeyPressed(Key::MouseRight)) m_mouseButtons |= 1 << 1;
        if (isKeyPressed(Key::MouseMiddle)) m_mouseButtons |= 1 << 2;

        // Example: push some events (optional — placeholder)
        if (isKeyPressed(Key::Escape)) {
            m_events.push_back("ESCAPE_PRESSED");
        }
    }

    void GLFWRawInput::clear() {
        m_events.clear();
    }

    const std::vector<std::string>& GLFWRawInput::getEvents() const {
        return m_events;
    }

    bool GLFWRawInput::isQuitRequested() const {
        return glfwWindowShouldClose(m_window) == GLFW_TRUE;
    }

    bool GLFWRawInput::isKeyPressed(Key key) const {
        const auto index = static_cast<std::size_t>(key);
        return index < m_pressed.size() && m_pressed.test(index);
    }

    int GLFWRawInput::getMouseX() const {
        return static_cast<int>(m_mouseX);
    }

    int GLFWRawInput::getMouseY() const {
        return static_cast<int>(m_mouseY);
    }

    unsigned int GLFWRawInput::getMouseButtons() const {
        return m_mouseButtons;
    }

} // namespace retronomicon::opengl::input
