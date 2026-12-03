#include "Pure/TestSupport.hpp"

#include "Animation/RigConventions.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Assets/Skeleton.hpp"

#include <glm/mat4x4.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace
{
    void BuildNodeTable(Model& model)
    {
        model.NodeTable.clear();
        std::function<void(const ModelNode&)> visit = [&](const ModelNode& node) {
            model.NodeTable.push_back(std::make_shared<ModelNode>(node));
            for (const ModelNode& child : node.Children)
                visit(child);
        };
        visit(model.RootNode);
    }

    std::size_t AddBone(Model& model, const std::string& name, const std::string& nodeName, int parentBoneIndex)
    {
        // Find node index by name in NodeTable
        std::size_t nodeIndex = KomaEngine::kInvalidModelNodeIndex;
        for (std::size_t i = 0; i < model.NodeTable.size(); ++i)
        {
            if (model.NodeTable[i] && model.NodeTable[i]->Name == nodeName)
            {
                nodeIndex = i;
                break;
            }
        }

        KomaEngine::Bone bone;
        bone.name = name;
        bone.modelNodeIndex = nodeIndex;
        bone.parentBoneIndex = parentBoneIndex;
        if (nodeIndex < model.NodeTable.size() && model.NodeTable[nodeIndex])
            bone.localBindTransform = model.NodeTable[nodeIndex]->LocalTransform;

        const std::size_t idx = model.SkeletonData->bones.size();
        model.SkeletonData->nameToIndex[name] = idx;
        model.SkeletonData->bones.push_back(bone);
        return idx;
    }

    Model MakeSimpleRigModel()
    {
        Model model;
        model.Name = "PureRigTestModel";

        ModelNode root; root.Name = "Root"; root.LocalTransform = glm::mat4(1.0f);
        ModelNode hips; hips.Name = "Hips"; hips.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0, 1, 0));
        ModelNode spine; spine.Name = "Spine"; spine.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0, 0.3f, 0));
        ModelNode head; head.Name = "Head"; head.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0, 0.3f, 0));
        ModelNode lArm; lArm.Name = "LeftArm"; lArm.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0.2f, 0.2f, 0));
        ModelNode rArm; rArm.Name = "RightArm"; rArm.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(-0.2f, 0.2f, 0));
        ModelNode lLeg; lLeg.Name = "LeftLeg"; lLeg.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0.1f, -0.5f, 0));
        ModelNode rLeg; rLeg.Name = "RightLeg"; rLeg.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(-0.1f, -0.5f, 0));

        spine.Children.push_back(head);
        spine.Children.push_back(lArm);
        spine.Children.push_back(rArm);
        hips.Children.push_back(spine);
        hips.Children.push_back(lLeg);
        hips.Children.push_back(rLeg);
        root.Children.push_back(hips);
        model.RootNode = root;
        BuildNodeTable(model);

        model.SkeletonData = std::make_shared<KomaEngine::Skeleton>();
        AddBone(model, "Hips", "Hips", -1);
        AddBone(model, "Spine", "Spine", 0);
        AddBone(model, "Head", "Head", 1);
        AddBone(model, "LeftArm", "LeftArm", 1);
        AddBone(model, "RightArm", "RightArm", 1);
        AddBone(model, "LeftLeg", "LeftLeg", 0);
        AddBone(model, "RightLeg", "RightLeg", 0);

        return model;
    }
}

namespace PureTest
{
    void RunRigTests(Checks& checks)
    {
        checks.Section("Rig - RigConventionAnalyzer");

        Model model = MakeSimpleRigModel();
        checks.Check(model.SkeletonData != nullptr, "rig: skeleton exists");
        checks.Check(model.SkeletonData->bones.size() == 7, "rig: 7 bones created");
        checks.Check(model.NodeTable.size() == 8, "rig: 8 nodes in NodeTable");

        KomaEngine::RigConventionAnalyzer analyzer;
        const KomaEngine::RigConventions rc = analyzer.Analyze(model, "pure_rig_test_model");

        checks.Check(rc.Hierarchy.BoneCount == 7, "rig: analyzer reports 7 bones");
        checks.Check(rc.Hierarchy.NodeCount == 8, "rig: analyzer reports 8 nodes");
        checks.Check(rc.Hierarchy.RootBoneCount >= 1, "rig: at least one root bone detected");
        checks.Check(rc.Hierarchy.MaxDepth >= 1, "rig: hierarchy depth >= 1");

        const std::string report = analyzer.BuildReportText(rc);
        checks.Check(!report.empty(), "rig: report text is not empty");
        checks.Check(report.find("KomaEngine Rig Conventions Report") != std::string::npos,
                     "rig: report contains header");
        checks.Check(report.find("Bones: 7") != std::string::npos, "rig: report contains bone count");
        checks.Check(report.find("Nodes: 8") != std::string::npos, "rig: report contains node count");

        // Pure logic sanity: bone parent relationships remain as authored.
        const auto& bones = model.SkeletonData->bones;
        checks.Check(bones[0].name == "Hips" && bones[0].parentBoneIndex == -1, "rig: Hips is root bone");
        checks.Check(bones[1].name == "Spine" && bones[1].parentBoneIndex == 0, "rig: Spine parent is Hips");
        checks.Check(bones[3].name == "LeftArm" && bones[3].parentBoneIndex == 1, "rig: LeftArm parent is Spine");
    }
}
