#include "Renderer.hpp"

#include "Material.hpp"
#include "Mesh.hpp"
#include "Shader.hpp"

#include <glad/gl.h>

Renderer::Renderer()
{
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    glFrontFace(GL_CCW);
}

void Renderer::SetClearColor(float r, float g, float b, float a)
{
    glClearColor(r, g, b, a);
}

void Renderer::Clear() const
{
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

void Renderer::Draw(const Mesh& mesh) const
{
    mesh.Draw();
    ++const_cast<Renderer*>(this)->m_DrawCallsThisFrame;
}

void Renderer::Draw(const Mesh& mesh, const Material& material) const
{
    material.Bind();
    if (const auto& shader = material.GetShader())
        shader->SetInt("u_DebugSkinWeightEnabled", 0);
    mesh.Draw();
    ++const_cast<Renderer*>(this)->m_DrawCallsThisFrame;
}

void Renderer::SetFrontFaceWinding(bool clockwise) const
{
    glFrontFace(clockwise ? GL_CW : GL_CCW);
}

void Renderer::BeginFrameStats()
{
    m_DrawCallsThisFrame = 0;
}

void Renderer::AddDrawCall(uint32_t count)
{
    m_DrawCallsThisFrame += count;
}

uint32_t Renderer::GetDrawCalls() const
{
    return m_DrawCallsThisFrame;
}
