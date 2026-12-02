#include "TestSupport.hpp"

#include <cmath>
#include <cstddef>
#include <iostream>
#include <limits>
#include <string>
#include <vector>

namespace
{
    bool IsFiniteWeight(float w)
    {
        return std::isfinite(w) && w > 0.0f;
    }

    Model MakeSyntheticSkinModel()
    {
        Model model;
        model.Name = "SyntheticSkin";

        model.RootNode.Name = "Root";
        model.RootNode.LocalTransform = glm::mat4(1.0f);
        ModelNode n0; n0.Name = "BoneA"; n0.LocalTransform = glm::mat4(1.0f);
        ModelNode n1; n1.Name = "BoneB"; n1.LocalTransform = glm::mat4(1.0f);
        ModelNode n2; n2.Name = "BoneC"; n2.LocalTransform = glm::mat4(1.0f);
        model.RootNode.Children.push_back(n0);
        model.RootNode.Children.push_back(n1);
        model.RootNode.Children.push_back(n2);
        BuildNodeTable(model);

        model.SkeletonData = std::make_shared<KomaEngine::Skeleton>();
        model.SkeletonData->bones.resize(3);
        model.SkeletonData->bones[0].name = "BoneA";
        model.SkeletonData->bones[0].modelNodeIndex = 1;
        model.SkeletonData->bones[1].name = "BoneB";
        model.SkeletonData->bones[1].modelNodeIndex = 2;
        model.SkeletonData->bones[2].name = "BoneC";
        model.SkeletonData->bones[2].modelNodeIndex = 3;
        model.SkeletonData->nameToIndex["BoneA"] = 0;
        model.SkeletonData->nameToIndex["BoneB"] = 1;
        model.SkeletonData->nameToIndex["BoneC"] = 2;

        ModelMesh mesh;
        mesh.SkinWeights.resize(5);
        // vertex 0: one influence
        mesh.SkinWeights[0].push_back({0, 1.0f});
        // vertex 1: several influences
        mesh.SkinWeights[1].push_back({0, 0.5f});
        mesh.SkinWeights[1].push_back({1, 0.3f});
        mesh.SkinWeights[1].push_back({2, 0.2f});
        // vertex 2: no influences
        // vertex 3: includes invalid weights that must be ignored
        mesh.SkinWeights[3].push_back({0, std::numeric_limits<float>::quiet_NaN()});
        mesh.SkinWeights[3].push_back({1, std::numeric_limits<float>::infinity()});
        mesh.SkinWeights[3].push_back({2, 0.0f});
        mesh.SkinWeights[3].push_back({1, -0.25f});
        mesh.SkinWeights[3].push_back({2, 0.75f}); // valid
        // vertex 4: influence to bone 2 only
        mesh.SkinWeights[4].push_back({2, 0.4f});
        mesh.SkinWeights[4].push_back({2, 0.6f});

        model.Meshes.push_back(mesh);
        return model;
    }

    std::vector<std::vector<KomaEngine::SkinVertexInfluence>> SnapshotSkinWeights(const ModelMesh& mesh)
    {
        return mesh.SkinWeights;
    }

    bool SameSkinWeights(
        const std::vector<std::vector<KomaEngine::SkinVertexInfluence>>& a,
        const std::vector<std::vector<KomaEngine::SkinVertexInfluence>>& b)
    {
        if (a.size() != b.size()) return false;
        for (std::size_t i = 0; i < a.size(); ++i)
        {
            if (a[i].size() != b[i].size()) return false;
            for (std::size_t j = 0; j < a[i].size(); ++j)
            {
                if (a[i][j].boneIndex != b[i][j].boneIndex) return false;
                const float aw = a[i][j].weight;
                const float bw = b[i][j].weight;
                if (std::isnan(aw) && std::isnan(bw)) continue;
                if (aw != bw) return false;
            }
        }
        return true;
    }
}

int main(int argc, char** argv)
{
    TestGlContext gl;
    TestChecks checks;
    const std::string path = argc > 1 ? argv[1] : "Assets/Models/Yanagi/Yanagi.fbx";

    try
    {
        checks.Section("Synthetic skin weight queries");
        Model model = MakeSyntheticSkinModel();
        BoneInspector inspector;
        inspector.Inspect(model);

        const auto before = SnapshotSkinWeights(model.Meshes[0]);

        // 1. Malla con varios vértices y diferentes influencias.
        auto stats = inspector.GetSkinWeightStats(0);
        checks.Check(stats.IsValidQuery(), "stats query valid for mesh 0");
        checks.Check(stats.Stats.TotalVertices == 5, "total vertices is 5");
        checks.Check(stats.Stats.VerticesWithInfluences == 4, "vertices with valid influences is 4");
        checks.Check(stats.Stats.VerticesWithoutInfluences == 1, "vertex without valid influences is 1");
        checks.Check(stats.Stats.TotalInfluences == 7, "total valid influences is 7");
        checks.Check(stats.Stats.MaxInfluencesPerVertex == 3, "max influences per vertex is 3");

        // 2. Vértice con una sola influencia.
        auto v0 = inspector.GetSkinInfluencesForVertex(0, 0);
        checks.Check(v0.IsValidQuery() && v0.Influences.size() == 1,
                     "vertex 0 has one valid influence");
        checks.Check(v0.Influences.size() == 1 &&
                         v0.Influences[0].SkeletonBoneIndex == 0 &&
                         v0.Influences[0].BoneName == "BoneA" &&
                         v0.Influences[0].Weight == 1.0f,
                     "vertex 0 influence matches imported data");

        // 3. Vértice con varias influencias.
        auto v1 = inspector.GetSkinInfluencesForVertex(0, 1);
        checks.Check(v1.IsValidQuery() && v1.Influences.size() == 3,
                     "vertex 1 has three valid influences");
        checks.Check(v1.Influences.size() == 3 && v1.Influences[1].BoneName == "BoneB",
                     "vertex 1 resolves bone names");

        // 4. Vértice sin influencias.
        auto v2 = inspector.GetSkinInfluencesForVertex(0, 2);
        checks.Check(v2.IsValidQuery() && !v2.HasResults(),
                     "vertex without influences is valid query with no results");

        // 5. Consulta de un hueso que no afecta a ningún vértice.
        // BoneA affects vertices 0,1; BoneB affects vertex 1 and invalids on 3; BoneC affects 3(valid),4,4
        // Create a bone with no influences by querying an unused bone index in a separate model.
        Model noHitModel = MakeSyntheticSkinModel();
        noHitModel.SkeletonData->bones.push_back({});
        noHitModel.SkeletonData->bones.back().name = "BoneD";
        noHitModel.SkeletonData->bones.back().modelNodeIndex = KomaEngine::kInvalidModelNodeIndex;
        noHitModel.SkeletonData->nameToIndex["BoneD"] = 3;
        BoneInspector noHitInspector;
        noHitInspector.Inspect(noHitModel);
        auto noHit = noHitInspector.GetSkinInfluencesForBone(0, 3);
        checks.Check(noHit.IsValidQuery() && !noHit.HasResults(),
                     "bone with no affected vertices is valid query with no results");

        // 6. Índices inválidos de malla, hueso y vértice.
        checks.Check(inspector.GetSkinInfluencesForBone(99, 0).Status == BoneInspectorSkinWeightQueryStatus::InvalidMeshIndex,
                     "invalid mesh index for bone query");
        checks.Check(inspector.GetSkinInfluencesForBone(0, 99).Status == BoneInspectorSkinWeightQueryStatus::InvalidBoneIndex,
                     "invalid bone index for bone query");
        checks.Check(inspector.GetSkinInfluencesForVertex(99, 0).Status == BoneInspectorSkinWeightQueryStatus::InvalidMeshIndex,
                     "invalid mesh index for vertex query");
        checks.Check(inspector.GetSkinInfluencesForVertex(0, 99).Status == BoneInspectorSkinWeightQueryStatus::InvalidVertexIndex,
                     "invalid vertex index for vertex query");
        checks.Check(inspector.GetSkinWeightStats(99).Status == BoneInspectorSkinWeightQueryStatus::InvalidMeshIndex,
                     "invalid mesh index for stats query");

        // 7. Pesos NaN, Inf, cero y negativos.
        auto v3 = inspector.GetSkinInfluencesForVertex(0, 3);
        checks.Check(v3.IsValidQuery() && v3.Influences.size() == 1,
                     "invalid weights NaN/Inf/zero/negative are excluded");
        checks.Check(v3.Influences.size() == 1 && v3.Influences[0].SkeletonBoneIndex == 2 && v3.Influences[0].Weight == 0.75f,
                     "only valid weight remains for vertex with invalid weights");

        // 8. Correspondencia correcta entre índices globales de Skeleton y nombres de huesos.
        auto boneC = inspector.GetSkinInfluencesForBone(0, 2);
        checks.Check(boneC.IsValidQuery() && boneC.Influences.size() == 4,
                     "BoneC influences include vertices 1,3,4,4");
        bool boneCIndicesOk = true;
        for (const auto& infl : boneC.Influences)
        {
            if (infl.SkeletonBoneIndex != 2) boneCIndicesOk = false;
            if (!(infl.VertexIndex == 1 || infl.VertexIndex == 3 || infl.VertexIndex == 4)) boneCIndicesOk = false;
        }
        checks.Check(boneCIndicesOk, "bone query returns global skeleton bone index and correct vertices");

        // 9. Verificación de que las consultas no modifican los datos originales.
        inspector.GetSkinInfluencesForBone(0, 0);
        inspector.GetSkinInfluencesForVertex(0, 1);
        inspector.GetSkinWeightStats(0);
        const auto after = SnapshotSkinWeights(model.Meshes[0]);
        checks.Check(SameSkinWeights(before, after), "queries do not modify SkinWeights");

        // 10. Estadísticas coherentes con los datos consultados.
        std::size_t countedInfluences = 0;
        std::size_t countedVerticesWith = 0;
        std::size_t maxInf = 0;
        for (std::size_t vi = 0; vi < model.Meshes[0].SkinWeights.size(); ++vi)
        {
            auto q = inspector.GetSkinInfluencesForVertex(0, vi);
            checks.Check(q.IsValidQuery(), "vertex query valid during stats cross-check");
            if (!q.Influences.empty())
            {
                ++countedVerticesWith;
                countedInfluences += q.Influences.size();
                maxInf = std::max(maxInf, q.Influences.size());
            }
        }
        checks.Check(countedInfluences == stats.Stats.TotalInfluences, "stats total influences matches per-vertex queries");
        checks.Check(countedVerticesWith == stats.Stats.VerticesWithInfluences, "stats vertices-with-influences matches");
        checks.Check(maxInf == stats.Stats.MaxInfluencesPerVertex, "stats max influences matches");

        checks.Section("Yanagi skin weight validation");
        Model yanagi = LoadYanagi(path);
        BoneInspector yanagiInspector;
        yanagiInspector.Inspect(yanagi);

        checks.Check(yanagi.SkeletonData != nullptr, "Yanagi has skeleton");
        std::size_t skinnedMeshCount = 0;
        for (std::size_t meshIndex = 0; meshIndex < yanagi.Meshes.size(); ++meshIndex)
        {
            const ModelMesh& mesh = yanagi.Meshes[meshIndex];
            if (mesh.SkinWeights.empty()) continue;
            ++skinnedMeshCount;

            const auto beforeMesh = SnapshotSkinWeights(mesh);
            auto meshStats = yanagiInspector.GetSkinWeightStats(meshIndex);
            checks.Check(meshStats.IsValidQuery(), "Yanagi mesh " + std::to_string(meshIndex) + " stats query valid");

            const std::size_t vertexCount = mesh.SkinWeights.size();
            checks.Check(meshStats.Stats.TotalVertices == vertexCount,
                         "Yanagi mesh " + std::to_string(meshIndex) + " total vertices matches SkinWeights size");

            std::size_t expectedValidInfluences = 0;
            std::size_t expectedVerticesWith = 0;
            std::size_t expectedMax = 0;
            for (std::size_t vi = 0; vi < mesh.SkinWeights.size(); ++vi)
            {
                std::size_t validCount = 0;
                for (const auto& infl : mesh.SkinWeights[vi])
                {
                    if (IsFiniteWeight(infl.weight) &&
                        infl.boneIndex < yanagi.SkeletonData->bones.size())
                        ++validCount;
                }
                if (validCount > 0)
                {
                    ++expectedVerticesWith;
                    expectedValidInfluences += validCount;
                    expectedMax = std::max(expectedMax, validCount);
                }

                // Sample-check a few vertices per mesh against original data
                if (vi % 97 == 0 || vi == mesh.SkinWeights.size() - 1)
                {
                    auto vq = yanagiInspector.GetSkinInfluencesForVertex(meshIndex, vi);
                    checks.Check(vq.IsValidQuery(), "Yanagi vertex query valid mesh=" + std::to_string(meshIndex) + " v=" + std::to_string(vi));
                    std::size_t qi = 0;
                    for (const auto& infl : mesh.SkinWeights[vi])
                    {
                        if (!IsFiniteWeight(infl.weight) || infl.boneIndex >= yanagi.SkeletonData->bones.size())
                            continue;
                        if (qi >= vq.Influences.size())
                        {
                            checks.Check(false, "Yanagi vertex query missing influence");
                            break;
                        }
                        checks.Check(vq.Influences[qi].SkeletonBoneIndex == infl.boneIndex,
                                     "Yanagi vertex influence bone index matches");
                        checks.Check(vq.Influences[qi].Weight == infl.weight,
                                     "Yanagi vertex influence weight matches exactly");
                        checks.Check(vq.Influences[qi].BoneName == yanagi.SkeletonData->bones[infl.boneIndex].name,
                                     "Yanagi vertex influence bone name matches skeleton");
                        ++qi;
                    }
                    checks.Check(qi == vq.Influences.size(),
                                 "Yanagi vertex query has no extra influences");
                }
            }

            checks.Check(meshStats.Stats.VerticesWithInfluences == expectedVerticesWith,
                         "Yanagi mesh " + std::to_string(meshIndex) + " vertices-with-influences matches");
            checks.Check(meshStats.Stats.VerticesWithoutInfluences == vertexCount - expectedVerticesWith,
                         "Yanagi mesh " + std::to_string(meshIndex) + " vertices-without-influences matches");
            checks.Check(meshStats.Stats.TotalInfluences == expectedValidInfluences,
                         "Yanagi mesh " + std::to_string(meshIndex) + " total influences matches");
            checks.Check(meshStats.Stats.MaxInfluencesPerVertex == expectedMax,
                         "Yanagi mesh " + std::to_string(meshIndex) + " max influences matches");

            // Bone query samples: check a few actual bones referenced by this mesh
            std::size_t boneSamples = 0;
            for (std::size_t bi = 0; bi < mesh.BoneBindings.size() && boneSamples < 3; ++bi)
            {
                const std::size_t skelBone = mesh.BoneBindings[bi].skeletonBoneIndex;
                if (skelBone >= yanagi.SkeletonData->bones.size()) continue;
                auto bq = yanagiInspector.GetSkinInfluencesForBone(meshIndex, skelBone);
                checks.Check(bq.IsValidQuery(), "Yanagi bone query valid mesh=" + std::to_string(meshIndex) + " bone=" + std::to_string(skelBone));

                // Verify against original
                std::size_t expected = 0;
                for (std::size_t vi = 0; vi < mesh.SkinWeights.size(); ++vi)
                {
                    for (const auto& infl : mesh.SkinWeights[vi])
                    {
                        if (infl.boneIndex == skelBone && IsFiniteWeight(infl.weight) && skelBone < yanagi.SkeletonData->bones.size())
                        {
                            checks.Check(expected < bq.Influences.size(), "bone query has expected influence");
                            if (expected < bq.Influences.size())
                            {
                                checks.Check(bq.Influences[expected].VertexIndex == vi, "bone query vertex index matches");
                                checks.Check(bq.Influences[expected].SkeletonBoneIndex == skelBone, "bone query bone index matches");
                                checks.Check(bq.Influences[expected].Weight == infl.weight, "bone query weight matches exactly");
                            }
                            ++expected;
                        }
                    }
                }
                checks.Check(bq.Influences.size() == expected, "bone query result count matches original scan");
                ++boneSamples;
            }

            const auto afterMesh = SnapshotSkinWeights(mesh);
            checks.Check(SameSkinWeights(beforeMesh, afterMesh),
                         "Yanagi mesh " + std::to_string(meshIndex) + " SkinWeights unchanged after queries");
        }

        checks.Check(skinnedMeshCount == 28, "Yanagi has 28 meshes with SkinWeights (found " + std::to_string(skinnedMeshCount) + ")");

        // Bone/vertex samples across different meshes
        checks.Section("Yanagi sample queries");
        bool foundBoneWithNoHit = false;
        for (std::size_t skelBone = 0; skelBone < yanagi.SkeletonData->bones.size() && !foundBoneWithNoHit; ++skelBone)
        {
            // find a skinned mesh where this bone is not in BoneBindings? Or just query: some bones may not affect a mesh.
            for (std::size_t meshIndex = 0; meshIndex < yanagi.Meshes.size(); ++meshIndex)
            {
                if (yanagi.Meshes[meshIndex].SkinWeights.empty()) continue;
                auto q = yanagiInspector.GetSkinInfluencesForBone(meshIndex, skelBone);
                if (q.IsValidQuery() && !q.HasResults())
                {
                    foundBoneWithNoHit = true;
                    checks.Check(true, "found valid Yanagi bone query with no results (mesh=" + std::to_string(meshIndex) + ", bone=" + yanagi.SkeletonData->bones[skelBone].name + ")");
                    break;
                }
            }
        }
        checks.Check(foundBoneWithNoHit, "at least one Yanagi bone has no influence in some skinned mesh");

        // Invalid queries on Yanagi
        checks.Check(yanagiInspector.GetSkinInfluencesForBone(yanagi.Meshes.size(), 0).Status == BoneInspectorSkinWeightQueryStatus::InvalidMeshIndex,
                     "Yanagi invalid mesh index");
        checks.Check(yanagiInspector.GetSkinInfluencesForVertex(0, 999999).Status == BoneInspectorSkinWeightQueryStatus::InvalidVertexIndex,
                     "Yanagi invalid vertex index");
        checks.Check(yanagiInspector.GetSkinInfluencesForBone(0, yanagi.SkeletonData->bones.size()).Status == BoneInspectorSkinWeightQueryStatus::InvalidBoneIndex,
                     "Yanagi invalid bone index");
    }
    catch (const std::exception& error)
    {
        checks.Check(false, std::string("exception: ") + error.what());
    }

    std::cout << "bone_inspector_skin_weights_test: " << (checks.Failures == 0 ? "PASS" : "FAIL")
              << " checks=" << checks.Checks << " failures=" << checks.Failures << "\n";
    return checks.Failures == 0 ? 0 : 1;
}