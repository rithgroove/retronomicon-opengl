#include "retronomicon/input/glfw_raw_input.h"
#include "retronomicon/input/glfw_key.h"

namespace retronomicon::opengl::input {

    GLFWRawInput::GLFWRawInput(GLFWwindow* window)
        : m_window(window), m_mouseX(0.0), m_mouseY(0.0), m_mouseButtons(0) {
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

        m_mouseButtons = 0;
        if (glfwGetMouseButton(m_window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS)
            m_mouseButtons |= 1 << 0;
        if (glfwGetMouseButton(m_window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS)
            m_mouseButtons |= 1 << 1;
        if (glfwGetMouseButton(m_window, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS)
            m_mouseButtons |= 1 << 2;

        // Example: push some events (optional — placeholder)
        if (glfwGetKey(m_window, GLFW_KEY_ESCAPE) == GLFW_PRESS) {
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

    bool GLFWRawInput::isKeyPressed(retronomicon::input::Key key) const {
        int glfwKey = toGLFWKey(key);
        if (glfwKey < 0)
            return false;

        // Mouse buttons
        if (glfwKey >= GLFW_MOUSE_BUTTON_1 && glfwKey <= GLFW_MOUSE_BUTTON_8) {
            return glfwGetMouseButton(m_window, glfwKey) == GLFW_PRESS;
        }

        // Keyboard
        return glfwGetKey(m_window, glfwKey) == GLFW_PRESS;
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
