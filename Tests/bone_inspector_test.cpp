#include "TestSupport.hpp"

int main(int argc, char** argv)
{
    TestGlContext gl;
    TestChecks checks;
    const std::string path = argc > 1 ? argv[1] : "Assets/Models/Yanagi/Yanagi.fbx";

    try
    {
        Model model = LoadYanagi(path);
        BoneInspector inspector;
        const BoneInspectorResult result = inspector.Inspect(model);

        checks.Section("08-114 result compatibility");
        checks.Check(inspector.GetResult().Bones.size() == result.Bones.size(),
                     "GetResult exposes inspected bones");
        checks.Check(result.HasSkeleton, "Yanagi has a skeleton");
        checks.Check(result.BoneCount == model.SkeletonData->bones.size(),
                     "BoneCount matches skeleton bone count");
        checks.Check(result.NodeCount == model.NodeTable.size(),
                     "NodeCount matches NodeTable size");
        bool namesMatch = true;
        bool nodeFlagsMatch = true;
        for (std::size_t bi = 0; bi < result.Bones.size(); ++bi)
        {
            if (result.Bones[bi].Name != model.SkeletonData->bones[bi].name) namesMatch = false;
            if (result.Bones[bi].HasValidNodeIndex !=
                (model.SkeletonData->bones[bi].modelNodeIndex < model.NodeTable.size()))
                nodeFlagsMatch = false;
        }
        checks.Check(namesMatch, "bone names match imported skeleton");
        checks.Check(nodeFlagsMatch, "bone node validity flags match imported indices");
        checks.Check(result.IsValid() == !result.HasErrors(),
                     "IsValid is the negation of HasErrors");

        checks.Section("Selection API");
        checks.Check(inspector.SelectBone(0), "SelectBone accepts an existing index");
        checks.Check(inspector.HasSelection(), "HasSelection true after valid selection");
        checks.Check(inspector.GetSelectedBone() != nullptr &&
                         inspector.GetSelectedBone()->BoneIndex == 0,
                     "GetSelectedBone returns the selected bone");
        checks.Check(inspector.GetSelectedBoneIndex() == 0,
                     "GetSelectedBoneIndex returns the selected index");
        checks.Check(!inspector.SelectBone(result.BoneCount),
                     "SelectBone rejects an out-of-range index");
        checks.Check(inspector.GetSelectedBoneIndex() == 0,
                     "failed selection leaves the previous selection unchanged");
        checks.Check(inspector.SelectBoneByName(result.Bones[1].Name),
                     "SelectBoneByName finds a bone");
        checks.Check(inspector.GetSelectedBoneIndex() == 1,
                     "SelectBoneByName selects the matching index");
        checks.Check(!inspector.SelectBoneByName("__no_such_bone__"),
                     "SelectBoneByName rejects an unknown name");
        checks.Check(inspector.CycleSelection(1), "CycleSelection forward succeeds");
        checks.Check(inspector.GetSelectedBoneIndex() == 2,
                     "CycleSelection moves to the next bone");
        checks.Check(inspector.CycleSelection(-1), "CycleSelection backward succeeds");
        checks.Check(inspector.GetSelectedBoneIndex() == 1,
                     "CycleSelection moves to the previous bone");
        inspector.ClearSelection();
        checks.Check(!inspector.HasSelection(), "ClearSelection clears selection");
        checks.Check(inspector.GetSelectedBone() == nullptr,
                     "GetSelectedBone returns null when nothing is selected");
        checks.Check(inspector.CycleSelection(-1), "CycleSelection works without a selection");
        checks.Check(inspector.GetSelectedBoneIndex() == result.BoneCount - 1,
                     "backward cycle from no selection starts at the last bone");

        checks.Section("Node query API");
        const BoneInspectorNodeInfo* node = inspector.GetNode(0);
        checks.Check(node != nullptr && node->NodeIndex == 0, "GetNode returns the root node");
        BoneInspectorNodeInfo copied;
        checks.Check(inspector.GetNode(0, copied) && copied.NodeIndex == 0,
                     "GetNode output overload copies the node");
        checks.Check(!inspector.GetNode(inspector.GetNodeCount()),
                     "GetNode rejects an out-of-range index");
        checks.Check(!inspector.GetNode(inspector.GetNodeCount(), copied),
                     "GetNode output overload rejects an out-of-range index");

        checks.Section("Repeated inspection");
        inspector.SelectBone(0);
        const BoneInspectorResult again = inspector.Inspect(model);
        checks.Check(again.Bones.size() == result.Bones.size(),
                     "repeated Inspect keeps the same bone count");
        checks.Check(inspector.HasSelection() && inspector.GetSelectedBoneIndex() == 0,
                     "repeated Inspect keeps a valid selection");
        inspector.SelectBone(result.BoneCount - 1);

        Model staticModel;
        staticModel.Name = "Static";
        staticModel.Meshes.push_back(ModelMesh{});
        staticModel.RootNode.Name = "StaticRoot";
        staticModel.RootNode.LocalTransform = glm::mat4(1.0f);
        BuildNodeTable(staticModel);
        const BoneInspectorResult staticResult = inspector.Inspect(staticModel);
        checks.Check(!inspector.HasSelection(), "model change clears an invalid selection");
        checks.Check(!staticResult.HasSkeleton && staticResult.Bones.empty(),
                     "static model has no skeleton or bones");
        checks.Check(staticResult.IsValid(), "static model inspection is valid");
        checks.Check(!inspector.SelectBone(0), "selection fails without bones");
        checks.Check(!inspector.SelectBoneByName("Arm"), "name selection fails without bones");
        checks.Check(!inspector.CycleSelection(1), "cycle fails without bones");
        checks.Check(inspector.GetBindingsForMesh(0).IsValidQuery() &&
                         !inspector.GetBindingsForMesh(0).HasBindings(),
                     "static model mesh query is valid but empty");
        checks.Check(!inspector.GetBindingsForSkeletonBone(0).IsValidQuery(),
                     "static model bone query is invalid");
    }
    catch (const std::exception& error)
    {
        checks.Check(false, std::string("exception: ") + error.what());
    }

    std::cout << "bone_inspector_test: " << (checks.Failures == 0 ? "PASS" : "FAIL")
              << " checks=" << checks.Checks << " failures=" << checks.Failures << "\n";
    return checks.Failures == 0 ? 0 : 1;
}
