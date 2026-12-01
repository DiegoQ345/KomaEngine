#include "TestSupport.hpp"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <limits>
#include <string>
#include <vector>

namespace
{
    bool NearlyEqualVec3(const glm::vec3& a, const glm::vec3& b, float eps = 1e-4f)
    {
        return std::fabs(a.x - b.x) <= eps &&
               std::fabs(a.y - b.y) <= eps &&
               std::fabs(a.z - b.z) <= eps;
    }

    bool NearlyEqualFloat(float a, float b, float eps = 1e-5f)
    {
        return std::fabs(a - b) <= eps;
    }

    Model MakeAxesModel()
    {
        Model model;
        model.Name = "AxesModel";

        ModelNode root;
        root.Name = "Root";
        root.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 2.0f, 3.0f));

        ModelNode intermediate;
        intermediate.Name = "Intermediate";
        intermediate.LocalTransform =
            glm::rotate(glm::mat4(1.0f), glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f)) *
            glm::scale(glm::mat4(1.0f), glm::vec3(2.0f, 1.0f, 0.5f));

        ModelNode arm;
        arm.Name = "Arm";
        arm.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 1.0f, 0.0f));

        ModelNode childA;
        childA.Name = "ChildA";
        childA.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 0.0f, 0.0f));

        ModelNode childB;
        childB.Name = "ChildB";
        childB.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 2.0f));

        arm.Children.push_back(childA);
        arm.Children.push_back(childB);
        intermediate.Children.push_back(arm);
        root.Children.push_back(intermediate);
        model.RootNode = root;
        BuildNodeTable(model);

        model.SkeletonData = std::make_shared<KomaEngine::Skeleton>();
        KomaEngine::Bone armBone;
        armBone.name = "Arm";
        armBone.modelNodeIndex = 2;
        armBone.parentBoneIndex = -1;
        armBone.localBindTransform = arm.LocalTransform;
        model.SkeletonData->bones.push_back(armBone);

        KomaEngine::Bone childABone;
        childABone.name = "ChildA";
        childABone.modelNodeIndex = 3;
        childABone.parentBoneIndex = 0;
        childABone.localBindTransform = childA.LocalTransform;
        model.SkeletonData->bones.push_back(childABone);

        KomaEngine::Bone childBBone;
        childBBone.name = "ChildB";
        childBBone.modelNodeIndex = 4;
        childBBone.parentBoneIndex = 0;
        childBBone.localBindTransform = childB.LocalTransform;
        model.SkeletonData->bones.push_back(childBBone);

        model.SkeletonData->nameToIndex["Arm"] = 0;
        model.SkeletonData->nameToIndex["ChildA"] = 1;
        model.SkeletonData->nameToIndex["ChildB"] = 2;
        return model;
    }

    Model MakeLeafModel()
    {
        Model model;
        model.Name = "Leaf";
        model.RootNode.Name = "Root";
        model.RootNode.LocalTransform = glm::mat4(1.0f);
        ModelNode leaf;
        leaf.Name = "LeafBone";
        leaf.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 3.0f, 0.0f));
        model.RootNode.Children.push_back(leaf);
        BuildNodeTable(model);

        model.SkeletonData = std::make_shared<KomaEngine::Skeleton>();
        KomaEngine::Bone bone;
        bone.name = "LeafBone";
        bone.modelNodeIndex = 1;
        bone.parentBoneIndex = -1;
        bone.localBindTransform = leaf.LocalTransform;
        model.SkeletonData->bones.push_back(bone);
        model.SkeletonData->nameToIndex["LeafBone"] = 0;
        return model;
    }
}

int main(int argc, char** argv)
{
    TestGlContext gl;
    TestChecks checks;
    const std::string path = argc > 1 ? argv[1] : "Assets/Models/Yanagi/Yanagi.fbx";

    try
    {
        checks.Section("Selection and API");
        Model model = MakeAxesModel();
        BoneInspector inspector;
        inspector.Inspect(model);
        checks.Check(inspector.SelectBone(0), "SelectBone accepts a valid index");
        checks.Check(inspector.SelectBoneByName("ChildA"), "SelectBoneByName accepts a valid name");
        checks.Check(inspector.GetSelectedBone() != nullptr && inspector.GetSelectedBone()->Name == "ChildA",
                     "selection by name returns the expected bone");
        checks.Check(inspector.SelectBone(0), "SelectBone selects Arm again");
        checks.Check(!inspector.SelectBone(99), "SelectBone rejects out-of-range index");
        checks.Check(!inspector.SelectBoneByName("Missing"), "SelectBoneByName rejects unknown name");

        checks.Section("No selection");
        inspector.ClearSelection();
        BoneInspectorSelectedBoneAxes noSelAxes;
        checks.Check(!inspector.GetSelectedBoneAxes(noSelAxes, 0.1f),
                     "GetSelectedBoneAxes fails without selection");
        checks.Check(!noSelAxes.Valid, "axes result is invalid without selection");
        std::vector<BoneInspectorChildConnection> noSelConnections;
        inspector.GetSelectedBoneChildConnections(noSelConnections);
        checks.Check(noSelConnections.empty(), "child connections are empty without selection");

        checks.Section("Axis orientation and global origin with intermediate nodes");
        checks.Check(inspector.SelectBoneByName("Arm"), "select Arm bone");
        BoneInspectorSelectedBoneAxes axes;
        const float axisLength = 0.25f;
        checks.Check(inspector.GetSelectedBoneAxes(axes, axisLength), "GetSelectedBoneAxes succeeds for valid bone");
        checks.Check(axes.Valid, "axes result is valid");

        const glm::mat4 rootLocal = model.RootNode.LocalTransform;
        const glm::mat4 intermediateLocal = model.RootNode.Children[0].LocalTransform;
        const glm::mat4 armLocal = model.RootNode.Children[0].Children[0].LocalTransform;
        const glm::mat4 expectedGlobal = rootLocal * intermediateLocal * armLocal;
        const glm::vec3 expectedOrigin = glm::vec3(expectedGlobal[3]);
        const glm::vec3 expectedX = glm::normalize(glm::vec3(expectedGlobal[0]));
        const glm::vec3 expectedY = glm::normalize(glm::vec3(expectedGlobal[1]));
        const glm::vec3 expectedZ = glm::normalize(glm::vec3(expectedGlobal[2]));

        checks.Check(NearlyEqualVec3(axes.Origin, expectedOrigin), "origin matches global transform position");
        checks.Check(NearlyEqualVec3(axes.XAxis, expectedX), "X axis matches normalized global X column");
        checks.Check(NearlyEqualVec3(axes.YAxis, expectedY), "Y axis matches normalized global Y column");
        checks.Check(NearlyEqualVec3(axes.ZAxis, expectedZ), "Z axis matches normalized global Z column");
        checks.Check(NearlyEqualFloat(axes.Length, axisLength), "axis length is the configured value");

        checks.Section("Axis direction normalization");
        checks.Check(NearlyEqualFloat(glm::length(axes.XAxis), 1.0f), "X axis is normalized");
        checks.Check(NearlyEqualFloat(glm::length(axes.YAxis), 1.0f), "Y axis is normalized");
        checks.Check(NearlyEqualFloat(glm::length(axes.ZAxis), 1.0f), "Z axis is normalized");
        const glm::vec3 scaledX = glm::vec3(expectedGlobal[0]);
        checks.Check(glm::length(scaledX) > 1.5f, "source X axis has scale before normalization");
        checks.Check(NearlyEqualFloat(glm::length(axes.XAxis * axes.Length), axisLength),
                     "configured length is applied after normalization");

        checks.Section("Configurable length validation");
        BoneInspectorSelectedBoneAxes invalidLength;
        checks.Check(!inspector.GetSelectedBoneAxes(invalidLength, 0.0f), "zero length is rejected");
        checks.Check(!inspector.GetSelectedBoneAxes(invalidLength, -1.0f), "negative length is rejected");
        checks.Check(!inspector.GetSelectedBoneAxes(invalidLength, std::numeric_limits<float>::infinity()),
                     "infinite length is rejected");
        checks.Check(!inspector.GetSelectedBoneAxes(invalidLength, std::numeric_limits<float>::quiet_NaN()),
                     "NaN length is rejected");
        checks.Check(inspector.GetSelectedBoneAxes(invalidLength, 0.01f), "small positive length is accepted");
        checks.Check(NearlyEqualFloat(invalidLength.Length, 0.01f), "accepted length is stored");

        checks.Section("Child connections");
        std::vector<BoneInspectorChildConnection> connections;
        inspector.GetSelectedBoneChildConnections(connections);
        checks.Check(connections.size() == 2, "Arm has two child connections");

        const glm::mat4 childAG = expectedGlobal * model.RootNode.Children[0].Children[0].Children[0].LocalTransform;
        const glm::mat4 childBG = expectedGlobal * model.RootNode.Children[0].Children[0].Children[1].LocalTransform;
        bool foundA = false;
        bool foundB = false;
        for (const BoneInspectorChildConnection& c : connections)
        {
            checks.Check(NearlyEqualVec3(c.From, expectedOrigin), "child connection starts at selected bone origin");
            if (c.ChildBoneIndex == 1 &&
                NearlyEqualVec3(c.To, glm::vec3(childAG[3])))
                foundA = true;
            if (c.ChildBoneIndex == 2 &&
                NearlyEqualVec3(c.To, glm::vec3(childBG[3])))
                foundB = true;
        }
        checks.Check(foundA, "connection to ChildA reaches correct global position");
        checks.Check(foundB, "connection to ChildB reaches correct global position");

        checks.Section("Bone without children");
        checks.Check(inspector.SelectBoneByName("ChildA"), "select ChildA");
        std::vector<BoneInspectorChildConnection> leafConnections;
        inspector.GetSelectedBoneChildConnections(leafConnections);
        checks.Check(leafConnections.empty(), "bone without children produces no connections");
        BoneInspectorSelectedBoneAxes childAxes;
        checks.Check(inspector.GetSelectedBoneAxes(childAxes, 0.1f), "bone without children still has valid axes");

        checks.Section("Change selected bone");
        checks.Check(inspector.SelectBoneByName("ChildB"), "select ChildB");
        BoneInspectorSelectedBoneAxes childBAxes;
        checks.Check(inspector.GetSelectedBoneAxes(childBAxes, 0.1f), "axes computed for ChildB");
        const glm::mat4 childBGlobalExpected = expectedGlobal * model.RootNode.Children[0].Children[0].Children[1].LocalTransform;
        checks.Check(NearlyEqualVec3(childBAxes.Origin, glm::vec3(childBGlobalExpected[3])),
                     "changing selection updates axis origin");

        checks.Section("Invalid and non-finite transforms");
        Model broken = MakeAxesModel();
        broken.RootNode.Children[0].Children[0].LocalTransform[1][1] = std::numeric_limits<float>::infinity();
        BuildNodeTable(broken);
        BoneInspector brokenInspector;
        brokenInspector.Inspect(broken);
        brokenInspector.SelectBoneByName("Arm");
        BoneInspectorSelectedBoneAxes brokenAxes;
        checks.Check(!brokenInspector.GetSelectedBoneAxes(brokenAxes, 0.1f),
                     "non-finite global transform rejects axes");
        std::vector<BoneInspectorChildConnection> brokenConnections;
        brokenInspector.GetSelectedBoneChildConnections(brokenConnections);
        checks.Check(brokenConnections.empty(), "non-finite selected transform rejects child connections");

        checks.Section("Degenerate direction");
        Model degenerate = MakeAxesModel();
        degenerate.RootNode.Children[0].Children[0].LocalTransform =
            glm::scale(glm::mat4(1.0f), glm::vec3(0.0f, 1.0f, 1.0f));
        BuildNodeTable(degenerate);
        BoneInspector degInspector;
        degInspector.Inspect(degenerate);
        degInspector.SelectBoneByName("Arm");
        BoneInspectorSelectedBoneAxes degAxes;
        checks.Check(!degInspector.GetSelectedBoneAxes(degAxes, 0.1f),
                     "degenerate axis direction is rejected");

        checks.Section("Change inspected model");
        BoneInspector changeInspector;
        changeInspector.Inspect(model);
        checks.Check(changeInspector.SelectBoneByName("Arm"), "select Arm in first model");
        Model leaf = MakeLeafModel();
        changeInspector.Inspect(leaf);
        checks.Check(!changeInspector.HasSelection() || changeInspector.GetSelectedBone() == nullptr ||
                         changeInspector.GetSelectedBone()->Name != "Arm",
                     "selection is not left pointing to stale bone after model change");
        BoneInspectorSelectedBoneAxes staleAxes;
        std::vector<BoneInspectorChildConnection> staleConnections;
        if (changeInspector.HasSelection())
        {
            checks.Check(changeInspector.GetSelectedBoneAxes(staleAxes, 0.1f) || !staleAxes.Valid,
                         "post-model-change axes query is safe");
            changeInspector.GetSelectedBoneChildConnections(staleConnections);
        }
        checks.Check(changeInspector.SelectBoneByName("LeafBone"), "can select bone in new model");
        checks.Check(changeInspector.GetSelectedBoneAxes(staleAxes, 0.05f), "axes work in new model");

        checks.Section("Existing functionality preserved");
        Model yanagi = LoadYanagi(path);
        BoneInspector yanagiInspector;
        const BoneInspectorResult yanagiResult = yanagiInspector.Inspect(yanagi);
        checks.Check(yanagiResult.HasSkeleton, "Yanagi still has skeleton");
        checks.Check(yanagiInspector.SelectBoneByName("Bip001 R UpperArm"), "can select Yanagi arm bone by name");
        BoneInspectorSelectedBoneAxes yanagiAxes;
        checks.Check(yanagiInspector.GetSelectedBoneAxes(yanagiAxes, 0.06f), "Yanagi arm bone axes are valid");
        std::vector<BoneInspectorChildConnection> yanagiConnections;
        yanagiInspector.GetSelectedBoneChildConnections(yanagiConnections);
        checks.Check(!yanagiConnections.empty(), "Yanagi arm bone has child connections");
        checks.Check(yanagiInspector.SelectBoneByName("Bip001 L Thigh"), "can select Yanagi leg bone by name");
        checks.Check(yanagiInspector.GetSelectedBoneAxes(yanagiAxes, 0.06f), "Yanagi leg bone axes are valid");
        yanagiInspector.GetSelectedBoneChildConnections(yanagiConnections);
        checks.Check(!yanagiConnections.empty(), "Yanagi leg bone has child connections");
    }
    catch (const std::exception& error)
    {
        checks.Check(false, std::string("exception: ") + error.what());
    }

    std::cout << "bone_inspector_axes_test: " << (checks.Failures == 0 ? "PASS" : "FAIL")
              << " checks=" << checks.Checks << " failures=" << checks.Failures << "\n";
    return checks.Failures == 0 ? 0 : 1;
}