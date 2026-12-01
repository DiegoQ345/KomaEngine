#pragma once

#include "Assets/Import/ModelImporter.hpp"

#include <glm/mat4x4.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

class SkinnedMeshGpuData;

struct MeshPalette
{
    std::vector<glm::mat4> skinMatrices; // same order as paletteSkeletonIndices / BoneBindings
};

struct SkinningBuildResult
{
    std::vector<glm::mat4> globalNodeMatrices;   // indexed by ModelNode index (NodeTable)
    std::vector<glm::mat4> globalBoneMatrices;   // indexed by skeleton bone index
    std::vector<std::size_t> invalidBoneNodeIndices; // bones with invalid modelNodeIndex
    // per ModelMesh index
    std::vector<MeshPalette> meshPalettes;
    std::size_t meshesWithPalette = 0;
    std::size_t totalMatricesGenerated = 0;
    std::size_t nanInfMatrices = 0;
    std::size_t outOfRangePaletteRefs = 0;
};

// Compute global node matrices and skin palettes for the current node local transforms (bind/default pose as stored).
// Does not apply external rootTransform (ModelRenderer rootTransform) to these matrices.
SkinningBuildResult BuildSkinningData(const Model& model);

SkinningBuildResult BuildSkinningData(
    const Model& model,
    const std::vector<glm::mat4>& nodeLocalTransforms
);
