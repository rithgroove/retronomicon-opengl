#include "retronomicon/graphics/renderer/opengl_renderer.h"
#include "retronomicon/graphics/opengl_texture.h"

#include "retronomicon/graphics/renderer/quad_parameters.h"
#include <algorithm>
#include <cmath>
#include <cstring>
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
        layout (location = 2) in vec4 aColor;

        uniform mat4 uProjection;

        out vec2 TexCoord;
        flat out vec4 Tint;

        void main() {
            gl_Position = uProjection * vec4(aPos, 0.0, 1.0);
            TexCoord = aTexCoord;
            Tint = aColor;
        }
    )";

    const char* fragmentSrc = R"(
        #version 330 core
        in vec2 TexCoord;
        flat in vec4 Tint;
        out vec4 FragColor;

        uniform sampler2D uTexture;

        void main() {
            vec4 texColor = texture(uTexture, TexCoord);
            FragColor = texColor * Tint;
        }
    )";

    m_bufferSize = m_bufferNext = 0;
    m_shaderProgram = createShaderProgram(vertexSrc, fragmentSrc);

    // --- Streamed Quad Geometry ---
    glGenVertexArrays(1, &m_VAO);
    glGenBuffers(1, &m_VBO);
    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, x));
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, u));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, r));
    for (int i = 0; i < 3; ++i) glEnableVertexAttribArray(i);
    glBindVertexArray(0);

    glUseProgram(m_shaderProgram);
    glUniform1i(glGetUniformLocation(m_shaderProgram, "uTexture"), 0);

    updateOutputSize();
    setViewport({0, 0, m_width, m_height}, Vec2(m_width, m_height));

    m_initialized = true;

    std::cout << "OpenGLRenderer initialized. GL Version: "
              << glGetString(GL_VERSION) << std::endl;
}

void OpenGLRenderer::updateOutputSize() {
    int width = 0, height = 0;
    glfwGetFramebufferSize(m_window, &width, &height);
    // Keep the last usable size while the window is minimized.
    if (width <= 0 || height <= 0) return;
    m_width = width;
    m_height = height;
}

void OpenGLRenderer::setViewport(const retronomicon::graphics::renderer::Viewport& viewport, const Vec2& units) {
    if (viewport.width <= 0 || viewport.height <= 0 || units.x <= 0 || units.y <= 0) return;
    // OpenGL measures from the bottom left. Quads are clipped to the viewport.
    glViewport(viewport.x, m_height - viewport.y - viewport.height, viewport.width, viewport.height);
    const glm::mat4 projection = glm::ortho(0.0f, units.x, units.y, 0.0f, -1.0f, 1.0f);
    glUseProgram(m_shaderProgram);
    glUniformMatrix4fv(glGetUniformLocation(m_shaderProgram, "uProjection"),
                       1, GL_FALSE, &projection[0][0]);
}

void OpenGLRenderer::setClip(const std::optional<retronomicon::graphics::renderer::Viewport>& area) {
    if (!area) {
        glDisable(GL_SCISSOR_TEST);
        return;
    }
    glEnable(GL_SCISSOR_TEST);
    glScissor(area->x, m_height - area->y - area->height, area->width, area->height);
}

void OpenGLRenderer::clear() {
    if (!m_initialized) return;
    setClip(std::nullopt); // glClear also obeys the scissor test.
    updateOutputSize();
    setViewport({0, 0, m_width, m_height}, Vec2(m_width, m_height));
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

    appendQuad(*texture, target, source, rotation, alpha, color);
    drawVertices(*texture, QuadParameters(target, source, alpha, color).isCrop(*texture));
}

void OpenGLRenderer::renderBatch(const retronomicon::graphics::renderer::DrawCommand* commands, std::size_t count) {
    if (!m_initialized || count == 0) return;
    const auto& first = commands[0];
    auto glTex = std::dynamic_pointer_cast<retronomicon::opengl::graphics::OpenGLTexture>(first.texture);
    if (!glTex) {
        std::cerr << "RenderBatch: texture is not an OpenGLTexture" << std::endl;
        return;
    }
    for (std::size_t i = 0; i < count; ++i) {
        const auto& command = commands[i];
        appendQuad(*glTex, command.destination, command.source, command.rotation, 1.0f, command.tint,
                   command.flipX);
    }
    drawVertices(*glTex, QuadParameters(first.destination, first.source, 1, first.tint).isCrop(*glTex));
}

void OpenGLRenderer::appendQuad(const Texture& texture, const Rect& target, const Rect& source,
                                float rotation, float alpha, const Color& color, bool flipX) {
    const QuadParameters quad(target, source, alpha, color);
    if (!quad.fits(texture)) return;

    const float radians = glm::radians(rotation);
    const float cosine = std::cos(radians), sine = std::sin(radians);
    const float texW = texture.getWidth(), texH = texture.getHeight();
    // Stay just inside a crop. An edge on the centre of a pixel would otherwise
    // show the next picture of an atlas.
    const float inset = quad.isCrop(texture) ? 0.01f : 0.0f;
    const auto corner = [&](float x, float y) {
        // Rotate around the anchor, which sits at the target position.
        const float localX = x * target.getWidth() - quad.pivot.x;
        const float localY = y * target.getHeight() - quad.pivot.y;
        return Vertex{target.getX() + localX * cosine - localY * sine,
                      target.getY() + localX * sine + localY * cosine,
                      (quad.source.getX() + inset + (flipX ? 1 - x : x) * (quad.source.getWidth() - 2 * inset)) / texW,
                      (quad.source.getY() + inset + y * (quad.source.getHeight() - 2 * inset)) / texH,
                      quad.tint.r(), quad.tint.g(), quad.tint.b(), quad.tint.a()};
    };
    const Vertex topLeft = corner(0, 0), topRight = corner(1, 0);
    const Vertex bottomLeft = corner(0, 1), bottomRight = corner(1, 1);
    m_vertices.insert(m_vertices.end(),
                      {bottomLeft, topRight, topLeft, bottomLeft, bottomRight, topRight});
}

void OpenGLRenderer::drawVertices(const Texture& texture, bool crop) {
    if (m_vertices.empty()) return;
    glUseProgram(m_shaderProgram);
    glActiveTexture(GL_TEXTURE0);
    texture.bind();
    glBindSampler(0, crop ? m_cropSampler : 0);

    // Append to one large buffer. The unsynchronized write is safe because it
    // never touches a range that an earlier draw uses. When the buffer is full,
    // replacing its store leaves the old one to the draws still in flight.
    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    if (m_bufferNext + m_vertices.size() > m_bufferSize) {
        m_bufferSize = std::max({m_bufferSize, m_vertices.size(), std::size_t(6 * 4096)});
        m_bufferNext = 0;
        glBufferData(GL_ARRAY_BUFFER, m_bufferSize * sizeof(Vertex), nullptr, GL_STREAM_DRAW);
    }
    const auto bytes = m_vertices.size() * sizeof(Vertex);
    void* store = glMapBufferRange(GL_ARRAY_BUFFER, m_bufferNext * sizeof(Vertex), bytes,
        GL_MAP_WRITE_BIT | GL_MAP_INVALIDATE_RANGE_BIT | GL_MAP_UNSYNCHRONIZED_BIT);
    if (store) {
        std::memcpy(store, m_vertices.data(), bytes);
        if (glUnmapBuffer(GL_ARRAY_BUFFER)) {
            glDrawArrays(GL_TRIANGLES, static_cast<GLint>(m_bufferNext), static_cast<GLsizei>(m_vertices.size()));
        }
        m_bufferNext += m_vertices.size();
    }
    glBindVertexArray(0);
    glBindSampler(0, 0);
    texture.unbind();
    m_vertices.clear();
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
