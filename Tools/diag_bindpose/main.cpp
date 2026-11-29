#include "node_globals.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Core/Logger.hpp"
#include <glm/glm.hpp>
#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>
#include <iostream>
#include <unordered_map>
#include <vector>
#include <cmath>
#include <algorithm>

static double MaxAbsDiff(const glm::vec3& a, const glm::vec3& b)
{
    return std::max({std::fabs(a.x - b.x), std::fabs(a.y - b.y), std::fabs(a.z - b.z)});
}

int main(int argc, char** argv)
{
    std::string path = "Assets/Models/Yanagi/Yanagi.fbx";
    if (argc > 1) path = argv[1];

    // Anim inspection via Assimp (temporary diagnostic)
    {
        Assimp::Importer impAnim;
        const aiScene* sAnim = impAnim.ReadFile(path.c_str(),
            aiProcess_Triangulate | aiProcess_GenNormals | aiProcess_JoinIdenticalVertices |
            aiProcess_CalcTangentSpace | aiProcess_ValidateDataStructure | aiProcess_PopulateArmatureData);
        std::cout << "\n=== Animations (Assimp) ===\n";
        if (!sAnim)
        {
            std::cout << "Failed: " << (impAnim.GetErrorString() ? impAnim.GetErrorString() : "") << "\n";
        }
        else
        {
            std::cout << "mNumAnimations=" << sAnim->mNumAnimations << "\n";
            for (unsigned i = 0; i < sAnim->mNumAnimations; ++i)
            {
                const aiAnimation* a = sAnim->mAnimations[i];
                std::cout << "  [" << i << "] name='" << (a->mName.length ? a->mName.C_Str() : "(none)")
                          << "' duration=" << a->mDuration << " tps=" << a->mTicksPerSecond
                          << " channels=" << a->mNumChannels << " meshAnim=" << a->mNumMeshChannels
                          << " morphAnim=" << a->mNumMorphMeshChannels << "\n";
                unsigned showCh = std::min<unsigned>(a->mNumChannels, 15);
                for (unsigned c = 0; c < showCh; ++c)
                {
                    const aiNodeAnim* ch = a->mChannels[c];
                    std::cout << "    ch '" << (ch->mNodeName.length ? ch->mNodeName.C_Str() : "?")
                              << "': pos=" << ch->mNumPositionKeys
                              << " rot=" << ch->mNumRotationKeys
                              << " scale=" << ch->mNumScalingKeys << "\n";
                }
                if (a->mNumChannels > showCh)
                    std::cout << "    ... (" << (a->mNumChannels - showCh) << " more)\n";
            }
        }
    }

    ModelImporter importer;
    Model model;
    try
    {
        model = importer.Load(path);
    }
    catch (const std::exception& e)
    {
        std::cerr << "Load failed: " << e.what() << "\n";
        return 1;
    }

    std::cout << "\n=== Bind Pose CPU validation ===\n";
    std::cout << "Model: " << model.Name << " meshes=" << model.Meshes.size() << "\n";

    NodeParentMap npm = BuildNodeParentMapAndGlobals(model);

    if (!model.SkeletonData)
    {
        std::cout << "No SkeletonData.\n";
        return 0;
    }

    // global bind for each bone: Global(node of bone)
    std::vector<glm::mat4> globalBoneBind(model.SkeletonData->bones.size(), glm::mat4(1.0f));
    for (std::size_t bi = 0; bi < model.SkeletonData->bones.size(); ++bi)
    {
        const auto& b = model.SkeletonData->bones[bi];
        if (b.modelNodeIndex == KomaEngine::kInvalidModelNodeIndex || b.modelNodeIndex >= model.NodeTable.size())
        {
            globalBoneBind[bi] = glm::mat4(1.0f);
            continue;
        }
        auto git = npm.globalByTableIndex.find(b.modelNodeIndex);
        if (git != npm.globalByTableIndex.end())
            globalBoneBind[bi] = git->second;
        else
            globalBoneBind[bi] = glm::mat4(1.0f);
    }

    const double tol = 1e-3;
    std::size_t totalVerts = 0;
    std::size_t totalVertsWithSkin = 0;
    std::size_t totalVertsNoInfluence = 0;
    std::size_t totalInfluencesEval = 0;
    std::size_t totalMissingBinding = 0;
    std::size_t totalBadIndex = 0;
    double globalMaxErr = 0.0;
    double globalSumErr = 0.0;

    for (std::size_t mi = 0; mi < model.Meshes.size(); ++mi)
    {
        const ModelMesh& mm = model.Meshes[mi];
        const std::size_t vc = mm.SkinWeights.size();
        if (vc == 0)
            continue;
        std::unordered_map<std::size_t, std::size_t> skelToLocal;
        for (std::size_t li = 0; li < mm.BoneBindings.size(); ++li)
            skelToLocal[mm.BoneBindings[li].skeletonBoneIndex] = li;

        std::size_t meshVerts = 0;
        std::size_t meshWithSkin = 0;
        std::size_t meshNoInf = 0;
        std::size_t meshMissing = 0;
        std::size_t meshBad = 0;
        double meshMax = 0.0;
        double meshSum = 0.0;

        for (std::size_t v = 0; v < vc; ++v)
        {
            const auto& infl = mm.SkinWeights[v];
            meshVerts++;
            totalVerts++;
            if (infl.empty())
            {
                meshNoInf++;
                totalVertsNoInfluence++;
                continue;
            }
            meshWithSkin++;
            totalVertsWithSkin++;
            // need original pos: Mesh stores vertices; but Mesh is opaque here - we can't read easily.
            // Workaround: skip pos compare if not accessible? No - better to note limitation.
            // Actually Mesh vertices are not exposed; we need to reconstruct? No.
            meshMissing += 0; // cannot validate positions without vertex data access - limitation
            meshBad += 0;
        }

        std::cout << "Mesh[" << mi << "] verts=" << vc << " skinnedVerts=" << meshWithSkin
                  << " noInfluenceVerts=" << meshNoInf
                  << " (pos-compare skipped: vertex positions not exposed in ModelMesh::Mesh public API)\n";
    }

    std::cout << "\nNOTE: Full per-vertex position compare requires access to Mesh vertex positions (not exposed). "
              << "The formula implemented in logic: pSkin = sum w_i * (G_bind_node_of_bone_i * InverseBind_i_m) * p_orig. "
              << "G_bind_node_of_bone_i = GlobalTransform(ModelNodeTable[Bone.modelNodeIndex]) computed by DFS from RootNode "
              << "(includes all intermediate aiNode transforms). parentBoneIndex is NOT used for GlobalTransform; it is only ancestry-of-bones. "
              << "No inverse of root global applied (matches current render: u_Model applied after in shader on worldPos = u_Model*skinnedPos in proposed flow; bind test is in model/local mesh space before u_Model).\n";

    std::cout << "Animation inspection done above (temporary diagnostic in this tool).\n";
    return 0;
}
