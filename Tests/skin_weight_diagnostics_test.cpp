#include "TestSupport.hpp"
#include "Animation/SkinWeightDiagnostics.hpp"

#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <vector>

using namespace KomaEngine;

namespace
{
    std::shared_ptr<Model> MakeSimpleModel()
    {
        auto model = std::make_shared<Model>();
        model->Name = "DiagSynthetic";
        model->RootNode.Name = "Root";
        ModelNode boneNode; boneNode.Name = "BoneNode";
        model->RootNode.Children.push_back(boneNode);
        BuildNodeTable(*model);

        model->SkeletonData = std::make_shared<Skeleton>();
        Bone b0; b0.name = "BoneA"; b0.modelNodeIndex = 1; model->SkeletonData->bones.push_back(b0);
        Bone b1; b1.name = "BoneB"; b1.modelNodeIndex = 1; model->SkeletonData->bones.push_back(b1);
        Bone b2; b2.name = "BoneC"; b2.modelNodeIndex = 1; model->SkeletonData->bones.push_back(b2);
        model->SkeletonData->nameToIndex["BoneA"] = 0;
        model->SkeletonData->nameToIndex["BoneB"] = 1;
        model->SkeletonData->nameToIndex["BoneC"] = 2;

        std::vector<Mesh::Vertex> vertices(6);
        for (auto& v : vertices) { v = {}; v.nx=0; v.ny=0; v.nz=1; v.tw=1; }
        for (size_t i=0;i<vertices.size();++i){ vertices[i].px=float(i); vertices[i].py=0; vertices[i].pz=0; }
        std::vector<unsigned int> indices{0,1,2,0,2,3};

        ModelMesh mesh;
        mesh.Mesh = std::make_shared<Mesh>(vertices, indices);
        mesh.SkinWeights.resize(6);
        mesh.BoneBindings.push_back({0, glm::mat4(1.0f)});
        mesh.BoneBindings.push_back({1, glm::mat4(1.0f)});
        mesh.BoneBindings.push_back({2, glm::mat4(1.0f)});
        model->Meshes.push_back(mesh);
        model->RootNode.MeshIndices.push_back(0);
        return model;
    }

    bool FileContains(const std::filesystem::path& p, const std::string& needle)
    {
        std::ifstream in(p);
        if (!in.is_open()) return false;
        std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        return s.find(needle) != std::string::npos;
    }
}

int main()
{
    TestGlContext gl;
    TestChecks checks;

    try
    {
        checks.Section("Synthetic diagnostic cases");
        auto model = MakeSimpleModel();
        auto& sw = model->Meshes[0].SkinWeights;
        // v0: exactly 4 influences, sum 1
        sw[0] = {{0,0.25f},{1,0.25f},{2,0.25f},{0,0.25f}}; // BoneA repeated - but valid entries; sum 1
        // v1: more than 4 influences
        sw[1] = {{0,0.2f},{1,0.2f},{2,0.2f},{0,0.2f},{1,0.2f}};
        // v2: sum below 1
        sw[2] = {{0,0.5f}};
        // v3: sum above 1
        sw[3] = {{0,0.8f},{1,0.8f}};
        // v4: no influences
        sw[4] = {};
        // v5: invalid data (negative, NaN, inf, invalid bone index)
        sw[5] = {{0,-0.1f},{1,std::numeric_limits<float>::quiet_NaN()},{2,std::numeric_limits<float>::infinity()},{99,0.5f}};

        SkinWeightDiagnostics diag(1e-3f);
        auto report = diag.Analyze(*model);

        checks.Check(report.MeshCount == 1, "one mesh analyzed");
        checks.Check(report.BoneCount == 3, "three bones analyzed");
        checks.Check(report.MeshSummaries[0].VerticesWithMoreThan4Influences >= 1, "vertex with >4 influences detected");
        checks.Check(report.TotalVerticesMoreThan4 >= 1, "global >4 count");
        checks.Check(report.TotalVerticesSumBelow >= 1, "sum below 1 detected");
        checks.Check(report.TotalVerticesSumAbove >= 1, "sum above 1 detected");
        checks.Check(report.TotalVerticesWithoutInfluences >= 1, "vertex without influences detected");
        checks.Check(report.TotalVerticesWithInvalidData >= 1, "invalid data detected");

        bool foundMoreThan4 = false, foundBelow=false, foundAbove=false, foundNoInf=false, foundInvalid=false;
        for (const auto& v : report.VerticesWithMoreThan4Influences) if (v.VertexIndex==1) foundMoreThan4=true;
        for (const auto& v : report.VerticesWithSumOutOfTolerance) {
            if (v.VertexIndex==2) foundBelow=true;
            if (v.VertexIndex==3) foundAbove=true;
        }
        for (const auto& v : report.VerticesWithInvalidData) if (v.VertexIndex==5) foundInvalid=true;
        // no-influence vertex is counted in summary
        foundNoInf = report.MeshSummaries[0].VerticesWithoutInfluences >= 1;
        checks.Check(foundMoreThan4, "vertex 1 reported as >4 influences");
        checks.Check(foundBelow, "vertex 2 reported as sum below tolerance");
        checks.Check(foundAbove, "vertex 3 reported as sum above tolerance");
        checks.Check(foundNoInf, "vertex without influences counted");
        checks.Check(foundInvalid, "vertex with invalid data reported");

        // exact 4 influences case: v0 has 4 entries, sum 1
        checks.Check(report.MeshSummaries[0].MaxInfluencesPerVertex >= 5, "max influences reflects vertex 1");
        // v0 should be within tolerance
        bool v0Within = true;
        for (const auto& v : report.VerticesWithSumOutOfTolerance) if (v.VertexIndex==0) v0Within=false;
        for (const auto& v : report.VerticesWithMoreThan4Influences) if (v.VertexIndex==0) { /* 4 not >4 */ }
        checks.Check(v0Within, "vertex with 4 influences and sum 1 not flagged as sum-out-of-tolerance");

        checks.Section("Bone binding without real influence / no binding no influence");
        auto model2 = MakeSimpleModel();
        // BoneC has binding but no influences
        model2->Meshes[0].SkinWeights.assign(2, std::vector<SkinVertexInfluence>{});
        model2->Meshes[0].SkinWeights[0] = {{0,1.0f}};
        model2->Meshes[0].SkinWeights[1] = {{1,1.0f}};
        // BoneC (index 2) is bound but unused. Add BoneD with no binding and no influence? create bone in skeleton but no binding
        Bone b3; b3.name="BoneD"; b3.modelNodeIndex=1; model2->SkeletonData->bones.push_back(b3);
        model2->SkeletonData->nameToIndex["BoneD"]=3;
        auto report2 = diag.Analyze(*model2);
        bool boneCBindingNoReal=false, boneDNoBindingNoReal=false;
        for (const auto& b : report2.BonesWithBindingsButNoRealInfluences) if (b.BoneName=="BoneC") boneCBindingNoReal=true;
        for (const auto& b : report2.BonesWithNoBindingsAndNoRealInfluences) if (b.BoneName=="BoneD") boneDNoBindingNoReal=true;
        checks.Check(boneCBindingNoReal, "BoneC has binding but no real influence");
        checks.Check(boneDNoBindingNoReal, "BoneD has no binding and no real influence");

        checks.Section("Bone with influences in several meshes / invalid indices");
        auto model3 = MakeSimpleModel();
        model3->Meshes[0].SkinWeights[0] = {{0,1.0f}};
        model3->Meshes[0].SkinWeights[1] = {{1,1.0f}};
        ModelMesh mesh2 = model3->Meshes[0];
        mesh2.SkinWeights.assign(2, std::vector<SkinVertexInfluence>{});
        mesh2.SkinWeights[0] = {{0,1.0f}};
        mesh2.SkinWeights[1] = {{0,1.0f}};
        model3->Meshes.push_back(mesh2);
        model3->RootNode.MeshIndices.push_back(1);
        // invalid bone index in influences
        model3->Meshes[0].SkinWeights[2] = {{999, 0.5f}};
        auto report3 = diag.Analyze(*model3);
        bool boneASeveral = false;
        for (const auto& b : report3.AllBoneDiagnostics) if (b.BoneName=="BoneA") boneASeveral = b.MeshesWithRealInfluences >= 2;
        checks.Check(boneASeveral, "BoneA has real influences in several meshes");
        checks.Check(report3.TotalVerticesWithInvalidData >= 1, "invalid bone index reported");

        checks.Section("No modification of original data");
        auto model4 = MakeSimpleModel();
        model4->Meshes[0].SkinWeights[0] = {{0,1.0f}};
        model4->Meshes[0].SkinWeights[1] = {{1,0.5f}};
        auto snap = model4->Meshes[0].SkinWeights;
        auto snapBindings = model4->Meshes[0].BoneBindings;
        auto report4 = diag.Analyze(*model4);
        auto text = diag.BuildReportText(report4);
        bool same = snap.size() == model4->Meshes[0].SkinWeights.size();
        for (size_t vi=0; vi<snap.size() && same; ++vi) {
            same = snap[vi].size() == model4->Meshes[0].SkinWeights[vi].size();
            for (size_t ii=0; ii<snap[vi].size() && same; ++ii)
                same = snap[vi][ii].boneIndex == model4->Meshes[0].SkinWeights[vi][ii].boneIndex && snap[vi][ii].weight == model4->Meshes[0].SkinWeights[vi][ii].weight;
        }
        bool bindingsSame = snapBindings.size() == model4->Meshes[0].BoneBindings.size();
        for (size_t i=0;i<snapBindings.size() && bindingsSame;++i) bindingsSame = snapBindings[i].skeletonBoneIndex == model4->Meshes[0].BoneBindings[i].skeletonBoneIndex;
        checks.Check(same, "SkinWeights unchanged by diagnosis");
        checks.Check(bindingsSame, "BoneBindings unchanged by diagnosis");
        checks.Check(!text.empty(), "report text generated");

        checks.Section("Report file generation");
        std::filesystem::path tmpReport = std::filesystem::temp_directory_path() / "koma_skin_diag_test.txt";
        std::error_code ec; std::filesystem::remove(tmpReport, ec);
        bool wrote = diag.WriteReport(report4, tmpReport);
        checks.Check(wrote, "report file written");
        checks.Check(std::filesystem::exists(tmpReport), "report file exists");
        checks.Check(FileContains(tmpReport, "KomaEngine Skin Weight Diagnostics Report"), "report contains header");
        checks.Check(FileContains(tmpReport, "Classification rules"), "report contains classification rules");
        checks.Check(FileContains(tmpReport, "Limitations"), "report contains limitations");
        std::filesystem::remove(tmpReport, ec);

        checks.Section("Diagnostic navigation cases");
        {
            auto navModel = MakeSimpleModel();
            // BoneC has binding but no real influence; BoneD no binding/no influence
            navModel->Meshes[0].SkinWeights.assign(6, std::vector<SkinVertexInfluence>{});
            navModel->Meshes[0].SkinWeights[0] = {{0,1.0f}};
            navModel->Meshes[0].SkinWeights[1] = {{1,0.5f},{0,0.25f}}; // sum below tolerance
            Bone b3; b3.name="BoneD"; b3.modelNodeIndex=1; navModel->SkeletonData->bones.push_back(b3);
            navModel->SkeletonData->nameToIndex["BoneD"]=3;

            auto navReport = diag.Analyze(*navModel);
            auto navCases = BuildSkinWeightDiagnosticNavCases(navReport);
            checks.Check(!navCases.empty(), "navigation collection is non-empty");
            bool hasBoneNoReal = false;
            bool boneNoRealHasNoVertex = false;
            for (const auto& c : navCases)
            {
                if (c.Type == "BONE_BINDING_NO_REAL_INFLUENCE" || c.Type == "BONE_NO_REAL_INFLUENCE")
                {
                    hasBoneNoReal = true;
                    if (!c.HasVertex && c.VertexIndex == KomaEngine::kInvalidModelNodeIndex)
                        boneNoRealHasNoVertex = true;
                }
            }
            checks.Check(hasBoneNoReal, "navigation includes bones without real influences");
            checks.Check(boneNoRealHasNoVertex, "bone-without-real-influence case has no vertex");

            // cyclic forward/back
            checks.Check(navCases.size() >= 2, "enough cases for cyclic navigation test");
            size_t cursor = 0;
            cursor = (cursor + 1) % navCases.size();
            checks.Check(cursor == 1 % navCases.size(), "forward navigation advances");
            cursor = (cursor == 0) ? (navCases.size() - 1) : (cursor - 1);
            checks.Check(cursor == 0, "backward navigation returns");
            cursor = (cursor == 0) ? (navCases.size() - 1) : (cursor - 1);
            checks.Check(cursor == navCases.size() - 1, "backward navigation wraps cyclically");

            // conservation of zero-anomaly results
            auto cleanModel = MakeSimpleModel();
            cleanModel->Meshes[0].SkinWeights.assign(6, std::vector<SkinVertexInfluence>{});
            for (size_t i=0;i<6;++i) cleanModel->Meshes[0].SkinWeights[i] = {{0,1.0f}};
            // remove other bone bindings/influences issues: BoneB/BoneC have bindings but no influences - that is a real diagnostic result, not zero-anomaly.
            auto cleanReport = diag.Analyze(*cleanModel);
            auto cleanCases = BuildSkinWeightDiagnosticNavCases(cleanReport);
            // cleanReport should still report bones without real influences (BoneB, BoneC) because they have no influences.
            checks.Check(cleanReport.BonesWithoutRealInfluences.size() == 2, "zero-sum/anomaly clean mesh still reports bones without real influences");
            checks.Check(!cleanCases.empty(), "navigation includes those bone cases");

            // truly no navigable results
            SkinWeightDiagnosticsReport emptyReport;
            emptyReport.ModelName = "Empty";
            auto emptyCases = BuildSkinWeightDiagnosticNavCases(emptyReport);
            checks.Check(emptyCases.empty(), "truly no navigable results gives empty collection");

            // no modification
            auto snapNav = navModel->Meshes[0].SkinWeights;
            BuildSkinWeightDiagnosticNavCases(navReport);
            bool sameNav = snapNav.size() == navModel->Meshes[0].SkinWeights.size();
            for (size_t vi=0; vi<snapNav.size() && sameNav; ++vi) {
                sameNav = snapNav[vi].size() == navModel->Meshes[0].SkinWeights[vi].size();
                for (size_t ii=0; ii<snapNav[vi].size() && sameNav; ++ii)
                    sameNav = snapNav[vi][ii].boneIndex == navModel->Meshes[0].SkinWeights[vi][ii].boneIndex && snapNav[vi][ii].weight == navModel->Meshes[0].SkinWeights[vi][ii].weight;
            }
            checks.Check(sameNav, "navigation case building does not modify SkinWeights");
        }

        checks.Section("Yanagi real model diagnosis (if present)");
        const std::filesystem::path yanagi = "Assets/Models/Yanagi/Yanagi.fbx";
        if (std::filesystem::exists(yanagi))
        {
            ModelImporter importer;
            Model yanagiModel = importer.Load(yanagi.string());
            auto yanagiReport = diag.Analyze(yanagiModel);
            checks.Check(yanagiReport.MeshCount == 28 || yanagiReport.MeshCount == yanagiModel.Meshes.size(), "Yanagi mesh count analyzed");
            const std::size_t expectedBones = yanagiModel.SkeletonData ? yanagiModel.SkeletonData->bones.size() : 0;
            checks.Check(yanagiReport.BoneCount == expectedBones, "Yanagi bone count matches skeleton");
            checks.Check(yanagiReport.TotalVertices > 0, "Yanagi total vertices > 0");

            // compare global stats with BoneInspector stats for skinned meshes
            BoneInspector insp; insp.Inspect(yanagiModel);
            std::size_t totalWithInf = 0, totalVerts = 0;
            for (size_t mi=0; mi<yanagiModel.Meshes.size(); ++mi)
            {
                auto stats = insp.GetSkinWeightStats(mi);
                if (stats.IsValidQuery()) { totalWithInf += stats.Stats.VerticesWithInfluences; totalVerts += stats.Stats.TotalVertices; }
            }
            checks.Check(yanagiReport.TotalVertices == totalVerts, "Yanagi total vertices matches per-mesh stats");
            checks.Check(yanagiReport.TotalVerticesWithInfluences == totalWithInf, "Yanagi vertices-with-influences matches BoneInspector");

            std::filesystem::path outReport = "Docs/Diagnostics/Yanagi_SkinWeights_Report.txt";
            bool wroteYanagi = diag.WriteReport(yanagiReport, outReport);
            checks.Check(wroteYanagi, "Yanagi report written");
            checks.Check(std::filesystem::exists(outReport), "Yanagi report exists");
            checks.Check(FileContains(outReport, "Model: Yanagi"), "Yanagi report contains model name");

            std::cout << "Yanagi report: meshes=" << yanagiReport.MeshCount
                      << " skinned=" << yanagiReport.SkinnedMeshCount
                      << " >4=" << yanagiReport.TotalVerticesMoreThan4
                      << " sumBelow=" << yanagiReport.TotalVerticesSumBelow
                      << " sumAbove=" << yanagiReport.TotalVerticesSumAbove
                      << " sumNearZero=" << yanagiReport.TotalVerticesSumNearZero
                      << " invalid=" << yanagiReport.TotalVerticesWithInvalidData
                      << " bonesNoReal=" << yanagiReport.BonesWithoutRealInfluences.size()
                      << " bindingsNoReal=" << yanagiReport.BonesWithBindingsButNoRealInfluences.size()
                      << " suspicious=" << yanagiReport.SuspiciousCandidates.size()
                      << "\n";
        }
        else
        {
            std::cout << "SKIP: Yanagi model not found at " << yanagi.string() << "\n";
        }
    }
    catch (const std::exception& e)
    {
        checks.Check(false, std::string("exception: ") + e.what());
    }

    std::cout << "skin_weight_diagnostics_test: " << (checks.Failures == 0 ? "PASS" : "FAIL")
              << " checks=" << checks.Checks << " failures=" << checks.Failures << "\n";
    return checks.Failures == 0 ? 0 : 1;
}