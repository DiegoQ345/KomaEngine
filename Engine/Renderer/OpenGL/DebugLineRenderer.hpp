#pragma once

#include <glad/gl.h>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <memory>
#include <vector>

class Shader;

class DebugLineRenderer
{
public:
    DebugLineRenderer();
    ~DebugLineRenderer();

    DebugLineRenderer(const DebugLineRenderer&) = delete;
    DebugLineRenderer& operator=(const DebugLineRenderer&) = delete;

    bool Initialize();
    void Shutdown();

    void Begin();
    void AddLine(const glm::vec3& from, const glm::vec3& to, const glm::vec3& color);
    void End();

    std::size_t GetVertexCount() const { return m_Vertices.size(); }

    void DrawRange(const glm::mat4& viewProjection, std::size_t start, std::size_t count) const;

private:
    struct Vertex
    {
        glm::vec3 Position;
        glm::vec3 Color;
    };

    bool m_Initialized = false;
    GLuint m_VAO = 0;
    GLuint m_VBO = 0;
    std::vector<Vertex> m_Vertices;
    std::unique_ptr<Shader> m_Shader;
};
