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

SkinningBuildResult BuildSkinningData(const Model& model)
{
    SkinningBuildResult res;
    if (model.NodeTable.empty())
    {
        Logger::Warning("BuildSkinningData: NodeTable is empty");
        return res;
    }
    res.globalNodeMatrices.assign(model.NodeTable.size(), glm::mat4(1.0f));

    // DFS from RootNode: assign globalNodeMatrices by walking the same structure as ModelNode tree
    // Build index map from node pointer not stored; easier: walk RootNode and also we need mapping by ModelNode index.
    // ModelImporter fills NodeTable in traversal order and sets aiNodeToModelIndex; but here we have NodeTable.
    // Alternative: traverse RootNode and when we visit, the NodeTable entry was pushed in order? In ModelImporter:
    // they push nullptr placeholder, set aiNodeToModelIndex[node] = thisModelIndex, then later set NodeTable[thisModelIndex]=shared_ptr(result).
    // So NodeTable[i] corresponds to the i-th node created in DFS order. But we don't have parent links by index except via tree.
    // Easier: re-traverse Model::RootNode tree and assign by matching? No easy way. Better: traverse by DFS and use a counter/index by the same order?
    // Simpler: traverse the tree and fill by finding index via pointer? Store a map from ModelNode* to index.
    const std::size_t totalNodes = model.NodeTable.size();
    // DFS traversal in order: fill globalNodeMatrices by dfsIndex == NodeTable index (import assigns indices in this order)
    res.globalNodeMatrices.assign(totalNodes, glm::mat4(1.0f));
    std::size_t dfsIndex = 0;
    std::function<void(const ModelNode&, const glm::mat4&)> dfsFill = [&](const ModelNode& node, const glm::mat4& parentGlobal)
    {
        const glm::mat4 g = parentGlobal * node.LocalTransform;
        if (dfsIndex < res.globalNodeMatrices.size())
        {
            res.globalNodeMatrices[dfsIndex] = g;
            dfsIndex++;
        }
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
