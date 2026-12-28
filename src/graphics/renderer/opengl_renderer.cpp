#include "retronomicon/graphics/renderer/opengl_renderer.h"
#include "retronomicon/graphics/opengl_texture.h"

#include "retronomicon/graphics/renderer/quad_parameters.h"
#include <iostream>
#include <stdexcept>
#include <glad/gl.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace retronomicon::opengl::graphics::renderer {

using retronomicon::graphics::renderer::defaultClearColor;
using retronomicon::graphics::renderer::QuadParameters;

OpenGLRenderer::OpenGLRenderer(GLFWwindow* window, int width, int height)
    : m_window(window), m_width(width), m_height(height) {}

OpenGLRenderer::~OpenGLRenderer() {
    shutdown();
}

void OpenGLRenderer::init() {
    if (!m_window)
        throw std::runtime_error("OpenGLRenderer::init() — window is null!");

    glfwMakeContextCurrent(m_window);

    // --- Clear Color ---
    glClearColor(defaultClearColor.r(), defaultClearColor.g(), defaultClearColor.b(), 1.0f);

    // Atlas regions must never interpolate across a neighbouring texel.
    glGenSamplers(1, &m_cropSampler);
    glSamplerParameteri(m_cropSampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glSamplerParameteri(m_cropSampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glSamplerParameteri(m_cropSampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glSamplerParameteri(m_cropSampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    // --- Compile shaders ---
    const char* vertexSrc = R"(
        #version 330 core
        layout (location = 0) in vec2 aPos;
        layout (location = 1) in vec2 aTexCoord;

        uniform mat4 uProjection;
        uniform mat4 uTransform;
        uniform vec2 uTexOffset;
        uniform vec2 uTexScale;

        out vec2 TexCoord;

        void main() {
            gl_Position = uProjection * uTransform * vec4(aPos, 0.0, 1.0);
            TexCoord = uTexOffset + aTexCoord * uTexScale;
        }
    )";

    const char* fragmentSrc = R"(
        #version 330 core
        in vec2 TexCoord;
        out vec4 FragColor;

        uniform sampler2D uTexture;
        uniform vec4 uColor;

        void main() {
            vec4 texColor = texture(uTexture, TexCoord);
            FragColor = texColor * uColor;
        }
    )";

    m_shaderProgram = createShaderProgram(vertexSrc, fragmentSrc);

    // --- Quad Geometry ---
    float vertices[] = {
        // pos      // tex
        0.0f, 1.0f, 0.0f, 1.0f,
        1.0f, 0.0f, 1.0f, 0.0f,
        0.0f, 0.0f, 0.0f, 0.0f,

        0.0f, 1.0f, 0.0f, 1.0f,
        1.0f, 1.0f, 1.0f, 1.0f,
        1.0f, 0.0f, 1.0f, 0.0f,
    };

    glGenVertexArrays(1, &m_VAO);
    glGenBuffers(1, &m_VBO);

    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(vertices), vertices, GL_STATIC_DRAW);

    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);

    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));
    glEnableVertexAttribArray(1);

    glBindVertexArray(0);

    m_width = m_height = 0; // Force the first viewport and projection update.
    updateOutputSize();

    m_initialized = true;

    std::cout << "OpenGLRenderer initialized. GL Version: "
              << glGetString(GL_VERSION) << std::endl;
}

void OpenGLRenderer::updateOutputSize() {
    int width = 0, height = 0;
    glfwGetFramebufferSize(m_window, &width, &height);
    // Keep the last usable size while the window is minimized.
    if (width <= 0 || height <= 0 || (width == m_width && height == m_height)) return;
    m_width = width;
    m_height = height;

    glViewport(0, 0, m_width, m_height);
    const glm::mat4 projection = glm::ortho(
        0.0f, (float)m_width,
        (float)m_height, 0.0f,
        -1.0f, 1.0f
    );
    glUseProgram(m_shaderProgram);
    glUniformMatrix4fv(glGetUniformLocation(m_shaderProgram, "uProjection"),
                       1, GL_FALSE, &projection[0][0]);
}

void OpenGLRenderer::clear() {
    if (!m_initialized) return;
    updateOutputSize();
    glClear(GL_COLOR_BUFFER_BIT);
}

void OpenGLRenderer::show() {
    if (!m_window) return;
    glfwSwapBuffers(m_window);
    glfwPollEvents();
}

bool OpenGLRenderer::shouldClose() const {
    return m_window ? glfwWindowShouldClose(m_window) : true;
}

void OpenGLRenderer::shutdown() {
    if (m_cropSampler) glDeleteSamplers(1, &m_cropSampler);
    m_cropSampler = 0;
    if (m_VAO) glDeleteVertexArrays(1, &m_VAO);
    if (m_VBO) glDeleteBuffers(1, &m_VBO);
    if (m_shaderProgram) glDeleteProgram(m_shaderProgram);

    m_initialized = false;
}

void OpenGLRenderer::render(std::shared_ptr<Texture> texture,
                            const Vec2& position,
                            const Vec2& scale,
                            float rotation,
                            float alpha) {
    if (!texture) return;

    Rect target{
        position.x, position.y,
        texture->getWidth() * scale.x,
        texture->getHeight() * scale.y
    };

    Rect source{0, 0,
        (float)texture->getWidth(),
        (float)texture->getHeight()
    };

    renderQuad(texture, target, source, rotation, alpha, Color::White());
}

void OpenGLRenderer::renderQuad(std::shared_ptr<Texture> texture,
                                const Rect& target,
                                const Rect& source,
                                float rotation,
                                float alpha,
                                const Color& color) {
    if (!m_initialized || !texture) return;

    auto glTex = std::dynamic_pointer_cast<retronomicon::opengl::graphics::OpenGLTexture>(texture);
    if (!glTex) {
        std::cerr << "RenderQuad: texture is not an OpenGLTexture" << std::endl;
        return;
    }

    const QuadParameters quad(target, source, alpha, color);
    if (!quad.fits(*texture)) return;
    glUseProgram(m_shaderProgram);

    glm::mat4 transform(1.0f);
    transform = glm::translate(transform, glm::vec3(target.getX(), target.getY(), 0.0f));
    transform = glm::rotate(transform, glm::radians(rotation), glm::vec3(0, 0, 1));
    transform = glm::translate(transform, glm::vec3(-quad.pivot.x, -quad.pivot.y, 0.0f));
    transform = glm::scale(transform, glm::vec3(target.getWidth(), target.getHeight(), 1.0f));

    const float texW = texture->getWidth();
    const float texH = texture->getHeight();
    const glm::vec2 texOffset(quad.source.getX() / texW, quad.source.getY() / texH);
    const glm::vec2 texScale(quad.source.getWidth() / texW, quad.source.getHeight() / texH);

    GLint uTransformLoc = glGetUniformLocation(m_shaderProgram, "uTransform");
    GLint uTexOffsetLoc = glGetUniformLocation(m_shaderProgram, "uTexOffset");
    GLint uTexScaleLoc  = glGetUniformLocation(m_shaderProgram, "uTexScale");
    GLint uColorLoc     = glGetUniformLocation(m_shaderProgram, "uColor");
    GLint uTextureLoc   = glGetUniformLocation(m_shaderProgram, "uTexture");

    glUniformMatrix4fv(uTransformLoc, 1, GL_FALSE, &transform[0][0]);
    glUniform2fv(uTexOffsetLoc, 1, &texOffset[0]);
    glUniform2fv(uTexScaleLoc, 1, &texScale[0]);
    glUniform4f(uColorLoc, quad.tint.r(), quad.tint.g(), quad.tint.b(), quad.tint.a());
    glUniform1i(uTextureLoc, 0);

    glActiveTexture(GL_TEXTURE0);
    glTex->bind();
    glBindSampler(0, quad.isCrop(*texture) ? m_cropSampler : 0);

    glBindVertexArray(m_VAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glBindVertexArray(0);
    glBindSampler(0, 0);
    glTex->unbind();
}


unsigned int OpenGLRenderer::compileShader(unsigned int type, const char* src) {
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &src, nullptr);
    glCompileShader(shader);

    GLint success;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
    if (!success) {
        char log[512];
        glGetShaderInfoLog(shader, 512, nullptr, log);
        throw std::runtime_error(std::string("Shader compile error: ") + log);
    }
    return shader;
}

unsigned int OpenGLRenderer::createShaderProgram(const char* vertSrc, const char* fragSrc) {
    GLuint vs = compileShader(GL_VERTEX_SHADER, vertSrc);
    GLuint fs = compileShader(GL_FRAGMENT_SHADER, fragSrc);
    GLuint prog = glCreateProgram();
    glAttachShader(prog, vs);
    glAttachShader(prog, fs);
    glLinkProgram(prog);

    GLint success;
    glGetProgramiv(prog, GL_LINK_STATUS, &success);
    if (!success) {
        char log[512];
        glGetProgramInfoLog(prog, 512, nullptr, log);
        throw std::runtime_error(std::string("Shader link error: ") + log);
    }

    glDeleteShader(vs);
    glDeleteShader(fs);
    return prog;
}

} // namespace retronomicon::opengl::graphics::renderer
