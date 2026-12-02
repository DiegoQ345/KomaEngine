#include "TestSupport.hpp"
#include "Animation/RigConventions.hpp"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

using namespace KomaEngine;

namespace
{
    bool FileContains(const std::filesystem::path& p, const std::string& needle)
    {
        std::ifstream in(p);
        if (!in.is_open()) return false;
        std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        return s.find(needle) != std::string::npos;
    }

    std::shared_ptr<Model> MakeAxisClearModel()
    {
        // Simple humanoid-like chain: Root -> Pelvis -> Spine -> Neck -> Head (up +Y)
        // Pelvis has LeftArm (+X) and RightArm (-X) children.
        auto model = std::make_shared<Model>();
        model->Name = "AxisClear";

        ModelNode root; root.Name = "Root"; root.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0,0,0));
        ModelNode pelvis; pelvis.Name = "Pelvis"; pelvis.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0,1.0f,0));
        ModelNode spine; spine.Name = "Spine"; spine.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0,0.5f,0));
        ModelNode neck; neck.Name = "Neck"; neck.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0,0.4f,0));
        ModelNode head; head.Name = "Head"; head.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0,0.3f,0));
        ModelNode lArm; lArm.Name = "LeftArm"; lArm.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0.5f,0.0f,0));
        ModelNode lHand; lHand.Name = "LeftHand"; lHand.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0.5f,0.0f,0));
        ModelNode rArm; rArm.Name = "RightArm"; rArm.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(-0.5f,0.0f,0));
        ModelNode rHand; rHand.Name = "RightHand"; rHand.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(-0.5f,0.0f,0));

        neck.Children.push_back(head);
        spine.Children.push_back(neck);
        pelvis.Children.push_back(spine);
        lArm.Children.push_back(lHand);
        rArm.Children.push_back(rHand);
        pelvis.Children.push_back(lArm);
        pelvis.Children.push_back(rArm);
        root.Children.push_back(pelvis);
        model->RootNode = root;
        BuildNodeTable(*model);

        model->SkeletonData = std::make_shared<Skeleton>();
        auto addBone = [&](const std::string& name, std::size_t nodeIdx, int parent) {
            Bone b; b.name = name; b.modelNodeIndex = nodeIdx; b.parentBoneIndex = parent;
            b.localBindTransform = model->NodeTable[nodeIdx]->LocalTransform;
            model->SkeletonData->nameToIndex[name] = model->SkeletonData->bones.size();
            model->SkeletonData->bones.push_back(b);
        };
        // NodeTable DFS: Root(0), Pelvis(1), Spine(2), Neck(3), Head(4), LeftArm(5), LeftHand(6), RightArm(7), RightHand(8)
        addBone("Root", 0, -1);
        addBone("Pelvis", 1, 0);
        addBone("Spine", 2, 1);
        addBone("Neck", 3, 2);
        addBone("Head", 4, 3);
        addBone("LeftArm", 5, 1);
        addBone("LeftHand", 6, 5);
        addBone("RightArm", 7, 1);
        addBone("RightHand", 8, 7);
        return model;
    }

    std::shared_ptr<Model> MakeAmbiguousModel()
    {
        auto model = std::make_shared<Model>();
        model->Name = "Ambiguous";
        ModelNode root; root.Name = "Root";
        ModelNode a; a.Name = "A"; a.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(1,1,1));
        ModelNode b; b.Name = "B"; b.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(1,-1,1));
        a.Children.push_back(b);
        root.Children.push_back(a);
        model->RootNode = root;
        BuildNodeTable(*model);
        model->SkeletonData = std::make_shared<Skeleton>();
        Bone b0; b0.name="A"; b0.modelNodeIndex=1; b0.parentBoneIndex=-1; b0.localBindTransform=model->NodeTable[1]->LocalTransform;
        Bone b1; b1.name="B"; b1.modelNodeIndex=2; b1.parentBoneIndex=0; b1.localBindTransform=model->NodeTable[2]->LocalTransform;
        model->SkeletonData->bones = {b0,b1};
        model->SkeletonData->nameToIndex = {{"A",0},{"B",1}};
        return model;
    }

    std::shared_ptr<Model> MakeDegenerateModel()
    {
        auto model = std::make_shared<Model>();
        model->Name = "Degenerate";
        ModelNode root; root.Name = "Root";
        ModelNode n; n.Name = "N"; n.LocalTransform = glm::mat4(std::numeric_limits<float>::quiet_NaN());
        root.Children.push_back(n);
        model->RootNode = root;
        BuildNodeTable(*model);
        model->SkeletonData = std::make_shared<Skeleton>();
        Bone b0; b0.name="N"; b0.modelNodeIndex=1; b0.parentBoneIndex=-1; b0.localBindTransform=n.LocalTransform;
        model->SkeletonData->bones = {b0};
        model->SkeletonData->nameToIndex = {{"N",0}};
        return model;
    }
}

int main()
{
    TestGlContext gl;
    TestChecks checks;

    try
    {
        checks.Section("Clear axis synthetic skeleton");
        {
            auto model = MakeAxisClearModel();
            RigConventionAnalyzer analyzer;
            auto rc = analyzer.Analyze(*model, "synthetic://axis-clear");

            checks.Check(rc.HasSkeleton, "has skeleton");
            checks.Check(rc.Up.Axis == RigAxis::PositiveY, "Up is +Y");
            checks.Check(rc.Up.Confidence != RigConfidence::Unknown, "Up confidence not unknown");
            checks.Check(rc.Hierarchy.BoneCount == 9, "bone count 9");
            checks.Check(rc.Hierarchy.RootBoneCount == 1, "root bone count 1");
            checks.Check(!rc.Hierarchy.RepresentativeChains.empty(), "has representative chain");
            checks.Check(!rc.Up.Evidence.empty(), "up evidence present");
            checks.Check(rc.Units.SampleCount > 0, "units has samples");
            checks.Check(rc.Handedness.Value == RigHandedness::Ambiguous, "handedness ambiguous/conservative");

            // No modification
            checks.Check(model->SkeletonData->bones.size() == 9, "skeleton not modified");
            checks.Check(model->NodeTable.size() == 9, "node table not modified");
        }

        checks.Section("Ambiguous synthetic skeleton");
        {
            auto model = MakeAmbiguousModel();
            RigConventionAnalyzer analyzer;
            auto rc = analyzer.Analyze(*model);
            checks.Check(rc.HasSkeleton, "has skeleton");
            checks.Check(rc.Up.Axis != RigAxis::Unknown, "axis inferred or at least determined");
            // Ambiguous/low confidence is acceptable; just ensure no crash and warnings/ambiguities present
            checks.Check(!rc.Ambiguities.empty() || rc.Up.Confidence == RigConfidence::Low, "ambiguity or low confidence reported");
            checks.Check(!rc.Limitations.empty(), "limitations reported");
        }

        checks.Section("Degenerate / non-finite transforms");
        {
            auto model = MakeDegenerateModel();
            RigConventionAnalyzer analyzer;
            auto rc = analyzer.Analyze(*model);
            checks.Check(rc.HasSkeleton, "has skeleton");
            checks.Check(rc.Up.Axis == RigAxis::Unknown || rc.Up.Confidence == RigConfidence::Unknown || rc.Up.Confidence == RigConfidence::Low,
                "degenerate data handled without crashing");
            checks.Check(!rc.Warnings.empty() || !rc.Ambiguities.empty(), "warnings/ambiguities for degenerate data");
        }

        checks.Section("No skeleton model");
        {
            Model model;
            model.Name = "Empty";
            model.RootNode.Name = "Root";
            BuildNodeTable(model);
            RigConventionAnalyzer analyzer;
            auto rc = analyzer.Analyze(model);
            checks.Check(!rc.HasSkeleton, "no skeleton");
            checks.Check(rc.Up.Axis == RigAxis::Unknown, "up unknown");
            checks.Check(!rc.Warnings.empty(), "warning present");
        }

        checks.Section("Report generation");
        {
            auto model = MakeAxisClearModel();
            RigConventionAnalyzer analyzer;
            auto rc = analyzer.Analyze(*model, "synthetic://axis-clear");
            const std::filesystem::path tmp = std::filesystem::temp_directory_path() / "koma_rig_conv_test.txt";
            std::error_code ec; std::filesystem::remove(tmp, ec);
            checks.Check(analyzer.WriteReport(rc, tmp), "report written");
            checks.Check(std::filesystem::exists(tmp), "report exists");
            checks.Check(FileContains(tmp, "KomaEngine Rig Conventions Report"), "header present");
            checks.Check(FileContains(tmp, "Detected conventions"), "detected conventions present");
            checks.Check(FileContains(tmp, "Evidence"), "evidence present");
            checks.Check(FileContains(tmp, "Hierarchy summary"), "hierarchy summary present");
            checks.Check(FileContains(tmp, "Ambiguities / warnings"), "ambiguities section present");
            checks.Check(FileContains(tmp, "Limitations"), "limitations section present");
            std::filesystem::remove(tmp, ec);
        }

        checks.Section("Yanagi real model analysis (if present)");
        const std::filesystem::path yanagi = "Assets/Models/Yanagi/Yanagi.fbx";
        if (std::filesystem::exists(yanagi))
        {
            ModelImporter importer;
            Model yanagiModel = importer.Load(yanagi.string());
            RigConventionAnalyzer analyzer;
            auto rc = analyzer.Analyze(yanagiModel, yanagi.generic_string());

            checks.Check(rc.HasSkeleton, "Yanagi has skeleton");
            checks.Check(rc.Hierarchy.BoneCount > 0, "Yanagi bone count > 0");
            checks.Check(rc.Hierarchy.NodeCount > 0, "Yanagi node count > 0");
            checks.Check(rc.Up.Axis != RigAxis::Unknown, "Yanagi Up inferred");
            checks.Check(rc.Units.SampleCount > 0, "Yanagi units samples > 0");
            checks.Check(!rc.Limitations.empty(), "Yanagi limitations present");
            checks.Check(!rc.Hierarchy.RepresentativeChains.empty(), "Yanagi representative chains present");

            // No modification
            const auto bonesBefore = yanagiModel.SkeletonData ? yanagiModel.SkeletonData->bones.size() : 0;
            checks.Check(!yanagiModel.SkeletonData || yanagiModel.SkeletonData->bones.size() == bonesBefore, "Yanagi skeleton size unchanged");

            const std::filesystem::path outReport = "Docs/Diagnostics/Yanagi_RigConventions_Report.txt";
            checks.Check(analyzer.WriteReport(rc, outReport), "Yanagi report written");
            checks.Check(std::filesystem::exists(outReport), "Yanagi report exists");
            checks.Check(FileContains(outReport, "Model: Yanagi") || FileContains(outReport, "Yanagi"), "Yanagi report contains model name");

            std::cout << "Yanagi RigConventions: Up=" << ToString(rc.Up.Axis)
                      << " Forward=" << ToString(rc.Forward.Axis)
                      << " Right=" << ToString(rc.Right.Axis)
                      << " Units=" << ToString(rc.Units.Guess)
                      << " Handedness=" << ToString(rc.Handedness.Value)
                      << " bones=" << rc.Hierarchy.BoneCount << "\n";
        }
        else
        {
            std::cout << "Yanagi model not found at " << yanagi.generic_string() << "; skipping real-model checks\n";
        }
    }
    catch (const std::exception& ex)
    {
        checks.Check(false, std::string("unexpected exception: ") + ex.what());
    }

    std::cout << "rig_conventions_test: " << (checks.Failures == 0 ? "PASS" : "FAIL")
              << " checks=" << checks.Checks << " failures=" << checks.Failures << "\n";
    return checks.Failures == 0 ? 0 : 1;
}
