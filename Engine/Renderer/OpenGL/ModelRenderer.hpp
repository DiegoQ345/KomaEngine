#pragma once

#include "Assets/Import/ModelImporter.hpp"
#include "SkinnedMeshGpuData.hpp"
#include "SkinningMatrices.hpp"

#include <glad/gl.h>
#include <glm/mat4x4.hpp>

#include <memory>
#include <vector>

class Material;
class Renderer;
class Shader;

class ModelRenderer
{
public:
    ModelRenderer(
        std::shared_ptr<const Model> model,
        std::vector<std::shared_ptr<Material>> materials
    );
    ~ModelRenderer();

    ModelRenderer(const ModelRenderer&) = delete;
    ModelRenderer& operator=(const ModelRenderer&) = delete;

    void Draw(const glm::mat4& worldTransform, Renderer& renderer) const;
    void DrawDepth(const glm::mat4& worldTransform, const Shader& shader, Renderer& renderer) const;
    bool UpdateSkinningData(const SkinningBuildResult& result);
    void SetSkinWeightDebug(bool enabled, std::size_t meshIndex, std::size_t skeletonBoneIndex);

    const std::shared_ptr<const Model>& GetModel() const { return m_Model; }
    const std::vector<std::shared_ptr<Material>>& GetMaterials() const { return m_Materials; }
    Shader* GetSkinnedBasicShader() const { return m_SkinnedBasicShader.get(); }
    Shader* GetSkinnedShadowShader() const { return m_SkinnedShadowShader.get(); }
    bool IsSkinWeightDebugEnabled() const { return m_SkinWeightDebugEnabled; }
    std::size_t GetSkinWeightDebugMeshIndex() const { return m_SkinWeightDebugMeshIndex; }
    std::size_t GetSkinWeightDebugBoneIndex() const { return m_SkinWeightDebugBoneIndex; }
    int ResolveSkinWeightDebugPaletteIndex(std::size_t meshIndex) const;

    static bool s_ForceDisableSkinningAB; // A = reference (no skinning), B = skinned

private:
    void BuildSkinnedGpuData();
    void DrawNode(
        const ModelNode& node,
        const glm::mat4& parentWorld,
        const glm::mat4& rootTransform,
        Renderer& renderer
    ) const;

    void DrawDepthNode(
        const ModelNode& node,
        const glm::mat4& parentWorld,
        const glm::mat4& rootTransform,
        const Shader& shader,
        Renderer& renderer
    ) const;

    std::shared_ptr<const Model> m_Model;
    std::vector<std::shared_ptr<Material>> m_Materials;
    std::vector<std::unique_ptr<SkinnedMeshGpuData>> m_SkinnedGpuByMeshIndex;
    SkinningBuildResult m_SkinningBuildResult;
    bool m_HasSkinningBuildResult = false;
    std::vector<GLuint> m_PaletteSSBOs;
    std::shared_ptr<Shader> m_SkinnedBasicShader;
    std::shared_ptr<Shader> m_SkinnedShadowShader;
    bool m_SkinWeightDebugEnabled = false;
    std::size_t m_SkinWeightDebugMeshIndex = 0;
    std::size_t m_SkinWeightDebugBoneIndex = 0;
};
