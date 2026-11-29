#include "DebugLineRenderer.hpp"

#include "Core/AssetPaths.hpp"
#include "Core/Logger.hpp"
#include "Shader.hpp"

#include <glm/gtc/type_ptr.hpp>

#include <algorithm>
#include <cstddef>

DebugLineRenderer::DebugLineRenderer() = default;

DebugLineRenderer::~DebugLineRenderer()
{
    Shutdown();
}

bool DebugLineRenderer::Initialize()
{
    if (m_Initialized)
        return true;

    try
    {
        m_Shader = std::make_unique<Shader>(
            AssetPath("Shaders/debug_line.vert").string().c_str(),
            AssetPath("Shaders/debug_line.frag").string().c_str()
        );
    }
    catch (...)
    {
        Logger::Error("DebugLineRenderer: failed to load debug line shaders");
        return false;
    }

    glGenVertexArrays(1, &m_VAO);
    glGenBuffers(1, &m_VBO);
    if (m_VAO == 0 || m_VBO == 0)
    {
        Logger::Error("DebugLineRenderer: failed to create line buffers");
        Shutdown();
        return false;
    }

    glBindVertexArray(m_VAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, Position)));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<void*>(offsetof(Vertex, Color)));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    m_Initialized = true;
    return true;
}

void DebugLineRenderer::Shutdown()
{
    if (m_VBO != 0)
    {
        glDeleteBuffers(1, &m_VBO);
        m_VBO = 0;
    }
    if (m_VAO != 0)
    {
        glDeleteVertexArrays(1, &m_VAO);
        m_VAO = 0;
    }
    m_Shader.reset();
    m_Vertices.clear();
    m_Initialized = false;
}

void DebugLineRenderer::Begin()
{
    m_Vertices.clear();
}

void DebugLineRenderer::AddLine(const glm::vec3& from, const glm::vec3& to, const glm::vec3& color)
{
    m_Vertices.push_back({from, color});
    m_Vertices.push_back({to, color});
}

void DebugLineRenderer::End()
{
    if (!m_Initialized)
        return;

    glBindBuffer(GL_ARRAY_BUFFER, m_VBO);
    glBufferData(
        GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(m_Vertices.size() * sizeof(Vertex)),
        m_Vertices.empty() ? nullptr : m_Vertices.data(),
        GL_DYNAMIC_DRAW
    );
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void DebugLineRenderer::DrawRange(const glm::mat4& viewProjection, std::size_t start, std::size_t count) const
{
    if (!m_Initialized || m_Vertices.empty() || count == 0 || start >= m_Vertices.size())
        return;

    const std::size_t drawCount = std::min(count, m_Vertices.size() - start);

    GLint previousProgram = 0;
    GLint previousVAO = 0;
    GLboolean previousDepthTest = GL_FALSE;
    glGetIntegerv(GL_CURRENT_PROGRAM, &previousProgram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &previousVAO);
    previousDepthTest = glIsEnabled(GL_DEPTH_TEST);

    m_Shader->Bind();
    m_Shader->SetMat4("u_ViewProjection", viewProjection);
    glBindVertexArray(m_VAO);

    glDisable(GL_DEPTH_TEST);
    glDrawArrays(GL_LINES, static_cast<GLint>(start), static_cast<GLint>(drawCount));
    if (previousDepthTest)
        glEnable(GL_DEPTH_TEST);

    glBindVertexArray(static_cast<GLuint>(previousVAO));
    glUseProgram(static_cast<GLuint>(previousProgram));
}
