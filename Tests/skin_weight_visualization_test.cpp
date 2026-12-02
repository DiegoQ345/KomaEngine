#include "TestSupport.hpp"
#include "Core/AssetPaths.hpp"
#include "Renderer/OpenGL/Material.hpp"
#include "Renderer/OpenGL/Mesh.hpp"
#include "Renderer/OpenGL/ModelRenderer.hpp"
#include "Renderer/OpenGL/Renderer.hpp"
#include "Renderer/OpenGL/Shader.hpp"
#include "Renderer/OpenGL/SkinWeightDebug.hpp"
#include "Animation/BoneInspector.hpp"

#include <glm/vec3.hpp>
#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace
{
    bool NearVec3(const glm::vec3& a, const glm::vec3& b, float eps = 1e-4f)
    {
        return std::fabs(a.x - b.x) <= eps && std::fabs(a.y - b.y) <= eps && std::fabs(a.z - b.z) <= eps;
    }

    std::shared_ptr<Model> MakeSimpleSkinnedModel()
    {
        auto model = std::make_shared<Model>();
        model->Name = "SimpleSkinned";

        model->RootNode.Name = "Root";
        ModelNode boneNode;
        boneNode.Name = "BoneNode";
        model->RootNode.Children.push_back(boneNode);
        BuildNodeTable(*model);

        model->SkeletonData = std::make_shared<KomaEngine::Skeleton>();
        KomaEngine::Bone boneA; boneA.name = "BoneA"; boneA.modelNodeIndex = 1; model->SkeletonData->bones.push_back(boneA);
        KomaEngine::Bone boneB; boneB.name = "BoneB"; boneB.modelNodeIndex = 1; model->SkeletonData->bones.push_back(boneB);
        model->SkeletonData->nameToIndex["BoneA"] = 0;
        model->SkeletonData->nameToIndex["BoneB"] = 1;

        std::vector<Mesh::Vertex> vertices(4);
        for (auto& v : vertices) { v = {}; v.nx = 0; v.ny = 0; v.nz = 1; v.tw = 1; }
        vertices[0].px = 0; vertices[0].py = 0; vertices[0].pz = 0;
        vertices[1].px = 1; vertices[1].py = 0; vertices[1].pz = 0;
        vertices[2].px = 1; vertices[2].py = 1; vertices[2].pz = 0;
        vertices[3].px = 0; vertices[3].py = 1; vertices[3].pz = 0;
        std::vector<unsigned int> indices{0, 1, 2, 0, 2, 3};

        ModelMesh meshA;
        meshA.Mesh = std::make_shared<Mesh>(vertices, indices);
        meshA.SkinWeights.resize(4);
        // vertex 0: no SkinWeights entry -> weight 0
        meshA.SkinWeights[1].push_back({0, 0.25f});  // 0.25
        meshA.SkinWeights[2].push_back({0, 0.5f});   // 0.5
        meshA.SkinWeights[3].push_back({0, 1.0f});   // 1.0
        meshA.BoneBindings.push_back({0, glm::mat4(1.0f)});

        ModelMesh meshB;
        meshB.Mesh = std::make_shared<Mesh>(vertices, indices);
        meshB.SkinWeights.resize(4);
        meshB.SkinWeights[0].push_back({1, 0.75f});
        meshB.SkinWeights[1].push_back({1, 0.5f});
        meshB.SkinWeights[2].push_back({1, 0.25f});
        meshB.SkinWeights[3].push_back({1, 0.0f});
        meshB.BoneBindings.push_back({1, glm::mat4(1.0f)});

        model->Meshes.push_back(meshA);
        model->Meshes.push_back(meshB);
        model->RootNode.MeshIndices.push_back(0);
        model->RootNode.MeshIndices.push_back(1);
        return model;
    }
}

int main()
{
    TestGlContext gl;
    TestChecks checks;

    try
    {
        checks.Section("Heatmap mapping");
        checks.Check(NearVec3(KomaEngine::SkinWeightToHeatmapColor(0.0f), glm::vec3(0,0,1)), "weight 0 is blue");
        checks.Check(NearVec3(KomaEngine::SkinWeightToHeatmapColor(0.25f), glm::vec3(0,1,1)), "weight 0.25 is cyan");
        checks.Check(NearVec3(KomaEngine::SkinWeightToHeatmapColor(0.5f), glm::vec3(0,1,0)), "weight 0.5 is green");
        checks.Check(NearVec3(KomaEngine::SkinWeightToHeatmapColor(0.75f), glm::vec3(1,1,0)), "weight 0.75 is yellow");
        checks.Check(NearVec3(KomaEngine::SkinWeightToHeatmapColor(1.0f), glm::vec3(1,0,0)), "weight 1 is red");
        glm::vec3 mid = KomaEngine::SkinWeightToHeatmapColor(0.125f);
        checks.Check(mid.x >= 0.0f && mid.x <= 0.01f && mid.y > 0.49f && mid.y < 0.51f && mid.z > 0.99f, "intermediate value interpolates smoothly");
        glm::vec3 clampLow = KomaEngine::SkinWeightToHeatmapColor(-1.0f);
        glm::vec3 clampHigh = KomaEngine::SkinWeightToHeatmapColor(2.0f);
        checks.Check(NearVec3(clampLow, glm::vec3(0,0,1)), "below 0 clamps to blue");
        checks.Check(NearVec3(clampHigh, glm::vec3(1,0,0)), "above 1 clamps to red");

        checks.Section("ModelRenderer debug state and selection");
        auto model = MakeSimpleSkinnedModel();
        auto shader = std::make_shared<Shader>(AssetPath("Shaders/basic.vert").string().c_str(), AssetPath("Shaders/basic.frag").string().c_str());
        std::vector<std::shared_ptr<Material>> materials{
            std::make_shared<Material>(shader, nullptr),
            std::make_shared<Material>(shader, nullptr)
        };
        ModelRenderer renderer(model, materials);

        checks.Check(!renderer.IsSkinWeightDebugEnabled(), "debug disabled by default");
        renderer.SetSkinWeightDebug(true, 0, 0);
        checks.Check(renderer.IsSkinWeightDebugEnabled(), "debug enabled");
        checks.Check(renderer.GetSkinWeightDebugMeshIndex() == 0, "debug mesh index set");
        checks.Check(renderer.GetSkinWeightDebugBoneIndex() == 0, "debug bone index set");
        checks.Check(renderer.ResolveSkinWeightDebugPaletteIndex(0) == 0, "mesh 0 resolves BoneA palette index");
        checks.Check(renderer.ResolveSkinWeightDebugPaletteIndex(1) == -1, "mesh 1 does not contain BoneA in selected debug mesh context");

        checks.Section("Bone without influence in mesh / vertices without entry");
        renderer.SetSkinWeightDebug(true, 0, 1); // BoneB not in mesh 0
        checks.Check(renderer.ResolveSkinWeightDebugPaletteIndex(0) == -1, "bone not in mesh palette returns -1 (all-zero weights)");
        renderer.SetSkinWeightDebug(true, 1, 1);
        checks.Check(renderer.ResolveSkinWeightDebugPaletteIndex(1) == 0, "BoneB resolves in mesh 1");

        checks.Section("Change bone and mesh");
        renderer.SetSkinWeightDebug(true, 1, 0); // BoneA not in mesh 1
        checks.Check(renderer.GetSkinWeightDebugMeshIndex() == 1, "mesh changed");
        checks.Check(renderer.GetSkinWeightDebugBoneIndex() == 0, "bone changed");
        checks.Check(renderer.ResolveSkinWeightDebugPaletteIndex(1) == -1, "changed bone not in mesh 1");
        renderer.SetSkinWeightDebug(true, 0, 0);
        checks.Check(renderer.ResolveSkinWeightDebugPaletteIndex(0) == 0, "changed back to mesh 0 bone A");

        checks.Section("Invalid indices and data");
        renderer.SetSkinWeightDebug(true, 99, 0);
        checks.Check(renderer.ResolveSkinWeightDebugPaletteIndex(99) == -1, "invalid mesh index resolves -1");
        renderer.SetSkinWeightDebug(true, 0, 999);
        checks.Check(renderer.ResolveSkinWeightDebugPaletteIndex(0) == -1, "invalid bone index resolves -1");

        checks.Section("No modification of SkinWeights");
        auto snapshotA = model->Meshes[0].SkinWeights;
        auto snapshotB = model->Meshes[1].SkinWeights;
        renderer.SetSkinWeightDebug(true, 0, 0);
        renderer.ResolveSkinWeightDebugPaletteIndex(0);
        renderer.SetSkinWeightDebug(false, 0, 0);
        bool sameA = snapshotA.size() == model->Meshes[0].SkinWeights.size();
        bool sameB = snapshotB.size() == model->Meshes[1].SkinWeights.size();
        for (size_t vi = 0; vi < snapshotA.size() && sameA; ++vi)
        {
            sameA = snapshotA[vi].size() == model->Meshes[0].SkinWeights[vi].size();
            for (size_t ii = 0; ii < snapshotA[vi].size() && sameA; ++ii)
                sameA = snapshotA[vi][ii].boneIndex == model->Meshes[0].SkinWeights[vi][ii].boneIndex &&
                        snapshotA[vi][ii].weight == model->Meshes[0].SkinWeights[vi][ii].weight;
        }
        for (size_t vi = 0; vi < snapshotB.size() && sameB; ++vi)
        {
            sameB = snapshotB[vi].size() == model->Meshes[1].SkinWeights[vi].size();
            for (size_t ii = 0; ii < snapshotB[vi].size() && sameB; ++ii)
                sameB = snapshotB[vi][ii].boneIndex == model->Meshes[1].SkinWeights[vi][ii].boneIndex &&
                        snapshotB[vi][ii].weight == model->Meshes[1].SkinWeights[vi][ii].weight;
        }
        checks.Check(sameA && sameB, "SkinWeights unchanged after debug operations");

        checks.Section("Bone in palette but no affected vertices");
        {
            auto m2 = std::make_shared<Model>(*model);
            // Mesh 0 has BoneA in BoneBindings and influences. Add BoneB to mesh 0 BoneBindings but no SkinWeights for BoneB.
            m2->Meshes[0].BoneBindings.push_back({1, glm::mat4(1.0f)});
            // Rebuild GPU data by constructing renderer
            ModelRenderer r2(m2, materials);
            r2.SetSkinWeightDebug(true, 0, 1); // BoneB in palette, no influences
            checks.Check(r2.ResolveSkinWeightDebugPaletteIndex(0) >= 0, "bone present in palette resolves local index");
            BoneInspector insp2; insp2.Inspect(*m2);
            auto q = insp2.GetSkinInfluencesForBone(0, 1);
            checks.Check(q.IsValidQuery() && !q.HasResults(), "bone in palette with no vertices affected has no influences");
        }

        checks.Section("Bone distributed across several meshes / smart selection / K-L / bone change");
        {
            auto m3 = MakeSimpleSkinnedModel();
            // Make BoneA also influence mesh 1
            m3->Meshes[1].BoneBindings.insert(m3->Meshes[1].BoneBindings.begin(), {0, glm::mat4(1.0f)});
            m3->Meshes[1].SkinWeights[0].push_back({0, 0.5f});
            BoneInspector insp3; insp3.Inspect(*m3);

            auto affectedForBone = [&](std::size_t boneIdx) {
                std::vector<std::size_t> affected;
                for (std::size_t mi = 0; mi < m3->Meshes.size(); ++mi)
                {
                    const auto& mm = m3->Meshes[mi];
                    if (mm.SkinWeights.empty() || mm.BoneBindings.empty()) continue;
                    auto q = insp3.GetSkinInfluencesForBone(mi, boneIdx);
                    if (q.IsValidQuery() && q.HasResults()) affected.push_back(mi);
                }
                return affected;
            };

            auto affectedA = affectedForBone(0);
            auto affectedB = affectedForBone(1);
            checks.Check(affectedA.size() == 2, "BoneA distributed across two meshes");
            checks.Check(affectedB.size() == 1 && affectedB[0] == 1, "BoneB affects only mesh 1");

            // Smart selection: pick first affected mesh
            std::size_t cursor = 0;
            checks.Check(!affectedA.empty() && affectedA[cursor] == 0, "smart selection picks first affected mesh");

            // K/L cycle among affected meshes
            cursor = (cursor + 1) % affectedA.size();
            checks.Check(affectedA[cursor] == 1, "L moves to next affected mesh");
            cursor = (cursor == 0) ? affectedA.size() - 1 : cursor - 1;
            checks.Check(affectedA[cursor] == 0, "K moves to previous affected mesh");

            // Change bone updates affected meshes
            auto affectedAfterChange = affectedForBone(1);
            checks.Check(affectedAfterChange.size() == 1, "changing bone updates affected mesh list");
        }

        checks.Section("Bone with no influences in any mesh");
        {
            auto m4 = MakeSimpleSkinnedModel();
            KomaEngine::Bone boneC;
            boneC.name = "BoneC";
            boneC.modelNodeIndex = 1;
            boneC.parentBoneIndex = -1;
            boneC.localBindTransform = glm::mat4(1.0f);
            m4->SkeletonData->bones.push_back(boneC);
            m4->SkeletonData->nameToIndex["BoneC"] = 2;
            BoneInspector insp4; insp4.Inspect(*m4);
            std::vector<std::size_t> affected;
            for (std::size_t mi = 0; mi < m4->Meshes.size(); ++mi)
            {
                auto q = insp4.GetSkinInfluencesForBone(mi, 2);
                if (q.IsValidQuery() && q.HasResults()) affected.push_back(mi);
            }
            checks.Check(affected.empty(), "bone with no influences in any mesh yields empty affected list");
        }

        checks.Section("Global/local palette correspondence");
        {
            auto m5 = MakeSimpleSkinnedModel();
            // mesh 0 bindings: [BoneA]; mesh 1 bindings: [BoneB, BoneA] - BoneA local index 1 in mesh 1
            m5->Meshes[1].BoneBindings.push_back({0, glm::mat4(1.0f)});
            m5->Meshes[1].SkinWeights[0].push_back({0, 0.3f});
            ModelRenderer r5(m5, materials);
            r5.SetSkinWeightDebug(true, 1, 0);
            checks.Check(r5.ResolveSkinWeightDebugPaletteIndex(1) == 1, "global BoneA maps to local palette index 1 in mesh 1");
            r5.SetSkinWeightDebug(true, 1, 1);
            checks.Check(r5.ResolveSkinWeightDebugPaletteIndex(1) == 0, "global BoneB maps to local palette index 0 in mesh 1");
        }

        checks.Section("Debug state independence and reversibility");
        {
            ModelRenderer r6(model, materials);
            r6.SetSkinWeightDebug(true, 0, 0);
            checks.Check(r6.IsSkinWeightDebugEnabled(), "J-on state enabled");
            r6.SetSkinWeightDebug(false, 0, 0);
            checks.Check(!r6.IsSkinWeightDebugEnabled(), "J-off state disabled");
            r6.SetSkinWeightDebug(true, 1, 1);
            checks.Check(r6.GetSkinWeightDebugMeshIndex() == 1 && r6.GetSkinWeightDebugBoneIndex() == 1, "state updates on change");
            r6.SetSkinWeightDebug(false, 0, 0);
            checks.Check(!r6.IsSkinWeightDebugEnabled(), "reversible off after changes");
        }

        checks.Section("No modification of original data (extended)");
        {
            auto m7 = MakeSimpleSkinnedModel();
            m7->Meshes[0].BoneBindings.push_back({1, glm::mat4(1.0f)});
            auto snapA = m7->Meshes[0].SkinWeights;
            auto snapB = m7->Meshes[1].SkinWeights;
            auto bindA = m7->Meshes[0].BoneBindings;
            auto bindB = m7->Meshes[1].BoneBindings;
            ModelRenderer r7(m7, materials);
            BoneInspector insp7; insp7.Inspect(*m7);
            for (int i = 0; i < 4; ++i)
            {
                r7.SetSkinWeightDebug(i % 2 == 0, i % 2, (std::size_t)(i % 2));
                r7.ResolveSkinWeightDebugPaletteIndex(i % 2);
                insp7.GetSkinInfluencesForBone(i % 2, i % 2);
            }
            bool sameSkinA = snapA.size() == m7->Meshes[0].SkinWeights.size();
            for (size_t vi = 0; vi < snapA.size() && sameSkinA; ++vi) {
                sameSkinA = snapA[vi].size() == m7->Meshes[0].SkinWeights[vi].size();
                for (size_t ii = 0; ii < snapA[vi].size() && sameSkinA; ++ii)
                    sameSkinA = snapA[vi][ii].boneIndex == m7->Meshes[0].SkinWeights[vi][ii].boneIndex && snapA[vi][ii].weight == m7->Meshes[0].SkinWeights[vi][ii].weight;
            }
            bool sameSkinB = snapB.size() == m7->Meshes[1].SkinWeights.size();
            for (size_t vi = 0; vi < snapB.size() && sameSkinB; ++vi) {
                sameSkinB = snapB[vi].size() == m7->Meshes[1].SkinWeights[vi].size();
                for (size_t ii = 0; ii < snapB[vi].size() && sameSkinB; ++ii)
                    sameSkinB = snapB[vi][ii].boneIndex == m7->Meshes[1].SkinWeights[vi][ii].boneIndex && snapB[vi][ii].weight == m7->Meshes[1].SkinWeights[vi][ii].weight;
            }
            checks.Check(sameSkinA, "mesh0 SkinWeights unchanged");
            checks.Check(sameSkinB, "mesh1 SkinWeights unchanged");
            bool bindSameA = bindA.size() == m7->Meshes[0].BoneBindings.size();
            for (size_t i = 0; i < bindA.size() && bindSameA; ++i) bindSameA = bindA[i].skeletonBoneIndex == m7->Meshes[0].BoneBindings[i].skeletonBoneIndex;
            checks.Check(bindSameA, "mesh0 BoneBindings unchanged");
        }

        checks.Section("Compatibility with normal render path");
        renderer.SetSkinWeightDebug(false, 0, 0);
        Renderer glRenderer;
        glRenderer.SetClearColor(0,0,0,1);
        glRenderer.Clear();
        renderer.Draw(glm::mat4(1.0f), glRenderer);
        checks.Check(glGetError() == GL_NO_ERROR, "normal draw without debug produces no GL error");
        renderer.SetSkinWeightDebug(true, 0, 0);
        renderer.Draw(glm::mat4(1.0f), glRenderer);
        checks.Check(glGetError() == GL_NO_ERROR, "debug draw produces no GL error");
        renderer.SetSkinWeightDebug(false, 0, 0);
        renderer.Draw(glm::mat4(1.0f), glRenderer);
        checks.Check(glGetError() == GL_NO_ERROR, "draw after disabling debug produces no GL error");
    }
    catch (const std::exception& e)
    {
        checks.Check(false, std::string("exception: ") + e.what());
    }

    std::cout << "skin_weight_visualization_test: " << (checks.Failures == 0 ? "PASS" : "FAIL")
              << " checks=" << checks.Checks << " failures=" << checks.Failures << "\n";
    return checks.Failures == 0 ? 0 : 1;
}