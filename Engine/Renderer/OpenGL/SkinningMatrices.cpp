#include "SkinningMatrices.hpp"

#include "SkinnedMeshGpuData.hpp"
#include "Core/Logger.hpp"

#include <cmath>
#include <functional>
#include <limits>
#include <string>
#include <unordered_set>

namespace
{
    bool IsMatFinite(const glm::mat4& m)
    {
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                if (!std::isfinite(m[c][r])) return false;
        return true;
    }
}

namespace
{
    SkinningBuildResult BuildSkinningDataInternal(
        const Model& model,
        const std::vector<glm::mat4>* nodeLocalTransforms
    )
    {
        SkinningBuildResult res;
        if (model.NodeTable.empty())
        {
            Logger::Warning("BuildSkinningData: NodeTable is empty");
            return res;
        }
        if (nodeLocalTransforms != nullptr)
        {
            if (nodeLocalTransforms->size() != model.NodeTable.size())
            {
                Logger::Error("BuildSkinningData: node local transform count does not match NodeTable");
                return res;
            }
            for (const glm::mat4& transform : *nodeLocalTransforms)
            {
                if (!IsMatFinite(transform))
                {
                    Logger::Error("BuildSkinningData: non-finite node local transform");
                    return res;
                }
            }
        }

        const std::size_t totalNodes = model.NodeTable.size();
        res.globalNodeMatrices.assign(totalNodes, glm::mat4(1.0f));
        std::size_t dfsIndex = 0;
        std::function<void(const ModelNode&, const glm::mat4&)> dfsFill = [&](const ModelNode& node, const glm::mat4& parentGlobal)
        {
            if (dfsIndex >= res.globalNodeMatrices.size())
                return;
            const glm::mat4& local = nodeLocalTransforms != nullptr
                ? (*nodeLocalTransforms)[dfsIndex]
                : node.LocalTransform;
            const glm::mat4 g = parentGlobal * local;
            res.globalNodeMatrices[dfsIndex] = g;
            dfsIndex++;
            for (const auto& child : node.Children)
                dfsFill(child, g);
        };
        dfsFill(model.RootNode, glm::mat4(1.0f));

    // bones
    if (model.SkeletonData)
    {
        res.globalBoneMatrices.assign(model.SkeletonData->bones.size(), glm::mat4(1.0f));
        for (std::size_t bi = 0; bi < model.SkeletonData->bones.size(); ++bi)
        {
            const auto& b = model.SkeletonData->bones[bi];
            if (b.modelNodeIndex == KomaEngine::kInvalidModelNodeIndex || b.modelNodeIndex >= res.globalNodeMatrices.size())
            {
                res.invalidBoneNodeIndices.push_back(bi);
                res.globalBoneMatrices[bi] = glm::mat4(1.0f);
                continue;
            }
            res.globalBoneMatrices[bi] = res.globalNodeMatrices[b.modelNodeIndex];
        }
    }

    // palettes
    res.meshPalettes.resize(model.Meshes.size());
    if (!model.SkeletonData)
    {
        return res;
    }
    for (std::size_t mi = 0; mi < model.Meshes.size(); ++mi)
    {
        const ModelMesh& mm = model.Meshes[mi];
        if (mm.BoneBindings.empty() || mm.SkinWeights.empty())
            continue;
        if (mm.SkinWeights.size() == 0)
            continue;
        MeshPalette mp;
        mp.skinMatrices.resize(mm.BoneBindings.size(), glm::mat4(1.0f));
        for (std::size_t pi = 0; pi < mm.BoneBindings.size(); ++pi)
        {
            const auto& bb = mm.BoneBindings[pi];
            if (bb.skeletonBoneIndex >= res.globalBoneMatrices.size())
            {
                res.outOfRangePaletteRefs++;
                mp.skinMatrices[pi] = glm::mat4(1.0f);
                continue;
            }
            const glm::mat4& GB = res.globalBoneMatrices[bb.skeletonBoneIndex];
            mp.skinMatrices[pi] = GB * bb.inverseBindMatrix;
            if (!IsMatFinite(mp.skinMatrices[pi]))
                res.nanInfMatrices++;
        }
        res.meshPalettes[mi] = std::move(mp);
        res.meshesWithPalette++;
        res.totalMatricesGenerated += mm.BoneBindings.size();
    }

    return res;
    }
}

SkinningBuildResult BuildSkinningData(const Model& model)
{
    return BuildSkinningDataInternal(model, nullptr);
}

SkinningBuildResult BuildSkinningData(
    const Model& model,
    const std::vector<glm::mat4>& nodeLocalTransforms
)
{
    return BuildSkinningDataInternal(model, &nodeLocalTransforms);
}
