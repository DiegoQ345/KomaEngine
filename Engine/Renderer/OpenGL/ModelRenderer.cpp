#include "ModelRenderer.hpp"

#include "Material.hpp"
#include "Renderer.hpp"
#include "Shader.hpp"
#include "Core/Logger.hpp"
#include "Core/AssetPaths.hpp"
#include "SkinningMatrices.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>

bool ModelRenderer::s_ForceDisableSkinningAB = false;

ModelRenderer::ModelRenderer(
    std::shared_ptr<const Model> model,
    std::vector<std::shared_ptr<Material>> materials
)
    : m_Model(std::move(model))
    , m_Materials(std::move(materials))
{
    BuildSkinnedGpuData();
    if (m_Model && m_Model->SkeletonData)
    {
        SkinningBuildResult sres = BuildSkinningData(*m_Model);
        m_SkinningBuildResult = std::move(sres);
        m_HasSkinningBuildResult = true;
        // create palette SSBOs
        m_PaletteSSBOs.resize(m_Model->Meshes.size(), 0);
        for (std::size_t mi = 0; mi < m_Model->Meshes.size(); ++mi)
        {
            if (mi >= m_SkinningBuildResult.meshPalettes.size()) continue;
            const auto& pal = m_SkinningBuildResult.meshPalettes[mi];
            if (pal.skinMatrices.empty()) continue;
            GLuint ssbo = 0;
            glGenBuffers(1, &ssbo);
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, ssbo);
            glBufferData(GL_SHADER_STORAGE_BUFFER, static_cast<GLsizeiptr>(pal.skinMatrices.size() * sizeof(glm::mat4)), pal.skinMatrices.data(), GL_DYNAMIC_DRAW);
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
            m_PaletteSSBOs[mi] = ssbo;
        }
        try {
            m_SkinnedBasicShader = std::make_shared<Shader>(AssetPath("Shaders/skinned_basic.vert").string().c_str(), AssetPath("Shaders/basic.frag").string().c_str());
        } catch (...) {
            Logger::Warning("ModelRenderer: failed to load skinned_basic.vert shader");
        }
        try {
            m_SkinnedShadowShader = std::make_shared<Shader>(AssetPath("Shaders/skinned_shadow_depth.vert").string().c_str(), AssetPath("Shaders/shadow_depth.frag").string().c_str());
        } catch (...) {
            Logger::Warning("ModelRenderer: failed to load skinned_shadow_depth.vert shader");
        }
    }
}

ModelRenderer::~ModelRenderer()
{
    for (GLuint ssbo : m_PaletteSSBOs)
    {
        if (ssbo != 0) glDeleteBuffers(1, &ssbo);
    }
    m_PaletteSSBOs.clear();
}

void ModelRenderer::BuildSkinnedGpuData()
{
    m_SkinnedGpuByMeshIndex.clear();
    if (!m_Model)
        return;
    m_SkinnedGpuByMeshIndex.resize(m_Model->Meshes.size());

    std::size_t skinnedMeshCount = 0;
    std::size_t totalVertices = 0;
    std::size_t totalInfluencesGpu = 0;
    const bool modelHasSkeleton = (m_Model->SkeletonData && !m_Model->SkeletonData->bones.empty());
    for (std::size_t i = 0; i < m_Model->Meshes.size(); ++i)
    {
        const ModelMesh& mm = m_Model->Meshes[i];
        if (mm.SkinWeights.empty() || mm.BoneBindings.empty())
            continue;
        if (!modelHasSkeleton)
            continue;
        auto sk = std::make_unique<SkinnedMeshGpuData>(mm);
        if (sk && sk->IsValid())
        {
            totalVertices += sk->GetVertexCount();
            totalInfluencesGpu += sk->GetTotalInfluences();
            skinnedMeshCount++;
            m_SkinnedGpuByMeshIndex[i] = std::move(sk);
        }
    }
    if (skinnedMeshCount > 0)
    {
        Logger::Info("SkinnedMeshGpuData (GL) built: skinnedMeshes=" + std::to_string(skinnedMeshCount) +
                     " verticesProcessed=" + std::to_string(totalVertices) +
                     " totalInfluencesGPU=" + std::to_string(totalInfluencesGpu));
    }
}

bool ModelRenderer::UpdateSkinningData(const SkinningBuildResult& result)
{
    if (!m_Model || !m_HasSkinningBuildResult)
    {
        Logger::Error("ModelRenderer: cannot update skinning data without initialized skinning");
        return false;
    }
    if (result.meshPalettes.size() != m_Model->Meshes.size())
    {
        Logger::Error("ModelRenderer: skinning palette count does not match mesh count");
        return false;
    }

    for (std::size_t mi = 0; mi < m_Model->Meshes.size(); ++mi)
    {
        if (mi >= m_PaletteSSBOs.size() || m_PaletteSSBOs[mi] == 0)
            continue;
        const ModelMesh& mesh = m_Model->Meshes[mi];
        if (result.meshPalettes[mi].skinMatrices.size() != mesh.BoneBindings.size())
        {
            Logger::Error("ModelRenderer: palette size mismatch for mesh " + std::to_string(mi));
            return false;
        }
        for (const glm::mat4& matrix : result.meshPalettes[mi].skinMatrices)
        {
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r)
                    if (!std::isfinite(matrix[c][r]))
                    {
                        Logger::Error("ModelRenderer: non-finite skinning palette matrix for mesh " + std::to_string(mi));
                        return false;
                    }
        }
    }

    while (glGetError() != GL_NO_ERROR)
    {
    }

    const auto uploadPalettes = [&](const SkinningBuildResult& source) {
        for (std::size_t mi = 0; mi < m_Model->Meshes.size(); ++mi)
        {
            if (mi >= m_PaletteSSBOs.size() || m_PaletteSSBOs[mi] == 0)
                continue;
            const auto& matrices = source.meshPalettes[mi].skinMatrices;
            if (matrices.empty())
                continue;
            glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_PaletteSSBOs[mi]);
            glBufferSubData(
                GL_SHADER_STORAGE_BUFFER,
                0,
                static_cast<GLsizeiptr>(matrices.size() * sizeof(glm::mat4)),
                matrices.data()
            );
        }
        glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);
        return glGetError();
    };

    const SkinningBuildResult previous = m_SkinningBuildResult;
    const GLenum error = uploadPalettes(result);
    if (error != GL_NO_ERROR)
    {
        const GLenum restoreError = uploadPalettes(previous);
        Logger::Error("ModelRenderer: failed to update skinning palettes, GL error " + std::to_string(error));
        if (restoreError != GL_NO_ERROR)
            Logger::Error("ModelRenderer: failed to restore previous skinning palettes, GL error " + std::to_string(restoreError));
        return false;
    }

    m_SkinningBuildResult = result;
    return true;
}

void ModelRenderer::SetSkinWeightDebug(bool enabled, std::size_t meshIndex, std::size_t skeletonBoneIndex)
{
    m_SkinWeightDebugEnabled = enabled;
    m_SkinWeightDebugMeshIndex = meshIndex;
    m_SkinWeightDebugBoneIndex = skeletonBoneIndex;
}

int ModelRenderer::ResolveSkinWeightDebugPaletteIndex(std::size_t meshIndex) const
{
    if (!m_SkinWeightDebugEnabled || meshIndex != m_SkinWeightDebugMeshIndex)
        return -1;
    if (!m_Model || meshIndex >= m_SkinnedGpuByMeshIndex.size())
        return -1;
    const auto& sk = m_SkinnedGpuByMeshIndex[meshIndex];
    if (!sk || !sk->IsValid())
        return -1;
    const auto& palette = sk->GetPaletteSkeletonIndices();
    for (std::size_t i = 0; i < palette.size(); ++i)
    {
        if (palette[i] == static_cast<std::uint32_t>(m_SkinWeightDebugBoneIndex))
            return static_cast<int>(i);
    }
    return -1;
}

void ModelRenderer::Draw(const glm::mat4& worldTransform, Renderer& renderer) const
{
    DrawNode(m_Model->RootNode, glm::mat4(1.0f), worldTransform, renderer);
}

void ModelRenderer::DrawNode(
    const ModelNode& node,
    const glm::mat4& parentWorld,
    const glm::mat4& rootTransform,
    Renderer& renderer
) const
{
    const glm::mat4 world = parentWorld * node.LocalTransform;
    const glm::mat4 finalTransform = rootTransform * world;

    renderer.SetFrontFaceWinding(glm::determinant(finalTransform) < 0.0f);

    for (const std::size_t meshIndex : node.MeshIndices)
    {
        const ModelMesh& entry = m_Model->Meshes[meshIndex];
        const std::size_t materialIndex = std::min(entry.MaterialIndex, m_Materials.size() - 1);
        const std::shared_ptr<Material>& material = m_Materials[materialIndex];

        const bool hasSkinned = (!s_ForceDisableSkinningAB) && (meshIndex < m_SkinnedGpuByMeshIndex.size() && m_SkinnedGpuByMeshIndex[meshIndex] && m_SkinnedGpuByMeshIndex[meshIndex]->IsValid());
        if (hasSkinned && m_SkinnedBasicShader && meshIndex < m_PaletteSSBOs.size() && m_PaletteSSBOs[meshIndex] != 0)
        {
            const bool debugMesh = m_SkinWeightDebugEnabled && meshIndex == m_SkinWeightDebugMeshIndex;
            int debugPaletteIndex = -1;
            if (debugMesh)
            {
                const auto& palette = m_SkinnedGpuByMeshIndex[meshIndex]->GetPaletteSkeletonIndices();
                for (std::size_t i = 0; i < palette.size(); ++i)
                {
                    if (palette[i] == static_cast<std::uint32_t>(m_SkinWeightDebugBoneIndex))
                    {
                        debugPaletteIndex = static_cast<int>(i);
                        break;
                    }
                }
            }
            const int debugEnabled = debugMesh ? 1 : 0;
            material->Bind();
            m_SkinnedBasicShader->Bind();
            m_SkinnedBasicShader->SetInt("u_UseTexture", (material->GetTexture() != nullptr) ? 1 : 0);
            m_SkinnedBasicShader->SetInt("u_UseNormalMap", material->GetUseNormalMap() ? 1 : 0);
            m_SkinnedBasicShader->SetInt("u_UsePBR", material->GetUsePBR() ? 1 : 0);
            m_SkinnedBasicShader->SetVec3("u_BaseColor", material->GetBaseColor());
            m_SkinnedBasicShader->SetFloat("u_Metallic", material->GetMetallic());
            m_SkinnedBasicShader->SetFloat("u_Roughness", material->GetRoughness());
            m_SkinnedBasicShader->SetInt("u_TextureSampler", 0);
            m_SkinnedBasicShader->SetInt("u_NormalSampler", 1);
            m_SkinnedBasicShader->SetMat4("u_Model", rootTransform);
            m_SkinnedBasicShader->SetInt("u_SkinningEnabled", 1);
            m_SkinnedBasicShader->SetInt("u_DebugSkinWeightEnabled", debugEnabled);
            m_SkinnedBasicShader->SetInt("u_DebugSelectedPaletteIndex", debugPaletteIndex);
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SkinnedMeshGpuData::kBindingRanges, m_SkinnedGpuByMeshIndex[meshIndex]->GetRangeSSBO());
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SkinnedMeshGpuData::kBindingInfluences, m_SkinnedGpuByMeshIndex[meshIndex]->GetInfluenceSSBO());
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SkinnedMeshGpuData::kBindingPalette, m_PaletteSSBOs[meshIndex]);
            renderer.Draw(*entry.Mesh);
        }
        else
        {
            material->GetShader()->Bind();
            material->GetShader()->SetInt("u_DebugSkinWeightEnabled", 0);
            material->GetShader()->SetMat4("u_Model", finalTransform);
            renderer.Draw(*entry.Mesh, *material);
        }
    }

    renderer.SetFrontFaceWinding(false);

    for (const ModelNode& child : node.Children)
    {
        DrawNode(child, world, rootTransform, renderer);
    }
}

void ModelRenderer::DrawDepth(
    const glm::mat4& worldTransform,
    const Shader& shader,
    Renderer& renderer
) const
{
    shader.Bind();
    DrawDepthNode(m_Model->RootNode, glm::mat4(1.0f), worldTransform, shader, renderer);
}

void ModelRenderer::DrawDepthNode(
    const ModelNode& node,
    const glm::mat4& parentWorld,
    const glm::mat4& rootTransform,
    const Shader& shader,
    Renderer& renderer
) const
{
    const glm::mat4 world = parentWorld * node.LocalTransform;
    const glm::mat4 finalTransform = rootTransform * world;

    renderer.SetFrontFaceWinding(glm::determinant(finalTransform) < 0.0f);

    for (const std::size_t meshIndex : node.MeshIndices)
    {
        const bool hasSkinned = (!s_ForceDisableSkinningAB) && (meshIndex < m_SkinnedGpuByMeshIndex.size() && m_SkinnedGpuByMeshIndex[meshIndex] && m_SkinnedGpuByMeshIndex[meshIndex]->IsValid());
        if (hasSkinned && m_SkinnedShadowShader && meshIndex < m_PaletteSSBOs.size() && m_PaletteSSBOs[meshIndex] != 0)
        {
            m_SkinnedShadowShader->Bind();
            m_SkinnedShadowShader->SetMat4("u_Model", rootTransform);
            m_SkinnedShadowShader->SetInt("u_SkinningEnabled", 1);
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SkinnedMeshGpuData::kBindingRanges, m_SkinnedGpuByMeshIndex[meshIndex]->GetRangeSSBO());
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SkinnedMeshGpuData::kBindingInfluences, m_SkinnedGpuByMeshIndex[meshIndex]->GetInfluenceSSBO());
            glBindBufferBase(GL_SHADER_STORAGE_BUFFER, SkinnedMeshGpuData::kBindingPalette, m_PaletteSSBOs[meshIndex]);
            renderer.Draw(*m_Model->Meshes[meshIndex].Mesh);
        }
        else
        {
            shader.SetMat4("u_Model", finalTransform);
            renderer.Draw(*m_Model->Meshes[meshIndex].Mesh);
        }
    }

    renderer.SetFrontFaceWinding(false);

    for (const ModelNode& child : node.Children)
    {
        DrawDepthNode(child, world, rootTransform, shader, renderer);
    }
}
