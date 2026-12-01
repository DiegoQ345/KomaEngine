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

        checks.Section("Yanagi hierarchy structure");
        checks.Check(result.Diagnostics.RootNodeCountMatchesNodeTable,
                     "RootNode node count matches NodeTable");
        checks.Check(result.Diagnostics.DfsOrderMatchesNodeTable,
                     "DFS order matches NodeTable");
        checks.Check(result.Diagnostics.DfsNodeCount == model.NodeTable.size(),
                     "DfsNodeCount equals NodeTable size");
        checks.Check(result.Nodes.size() == model.NodeTable.size(),
                     "Nodes size equals NodeTable size");
        checks.Check(result.Diagnostics.InvalidNodeTableEntryCount == 0,
                     "no null NodeTable entries");
        checks.Check(result.Diagnostics.InvalidNodeRelationshipCount == 0,
                     "no invalid parent/child relationships");

        bool namesMatch = true;
        bool indicesMatch = true;
        bool parentsMatch = true;
        bool childrenMatch = true;
        bool depthsMatch = true;
        for (std::size_t i = 0; i < result.Nodes.size(); ++i)
        {
            const BoneInspectorNodeInfo& node = result.Nodes[i];
            if (node.NodeIndex != i) indicesMatch = false;
            if (i >= model.NodeTable.size() || !model.NodeTable[i]) continue;
            if (node.NodeName != model.NodeTable[i]->Name) namesMatch = false;
            const std::size_t parent = node.ParentNodeIndex;
            if (parent != KomaEngine::kInvalidModelNodeIndex)
            {
                if (parent >= result.Nodes.size()) { parentsMatch = false; continue; }
                const auto& parentNode = result.Nodes[parent];
                if (node.Depth != parentNode.Depth + 1) depthsMatch = false;
                bool found = false;
                for (std::size_t child : parentNode.ChildNodeIndices)
                    if (child == i) found = true;
                if (!found) childrenMatch = false;
            }
            else if (node.Depth != 0)
            {
                depthsMatch = false;
            }
            for (std::size_t child : node.ChildNodeIndices)
            {
                if (child >= result.Nodes.size() || result.Nodes[child].ParentNodeIndex != i)
                    childrenMatch = false;
            }
        }
        checks.Check(indicesMatch, "every node stores its own table index");
        checks.Check(namesMatch, "node names match NodeTable entries");
        checks.Check(parentsMatch, "every non-root node has a valid parent index");
        checks.Check(childrenMatch, "parent/child links are reciprocal");
        checks.Check(depthsMatch, "depth is parent depth plus one");

        checks.Section("Yanagi bone/node mapping");
        bool boneFlagsMatch = true;
        std::size_t boneNodes = 0;
        for (std::size_t bi = 0; bi < model.SkeletonData->bones.size(); ++bi)
        {
            const auto& bone = model.SkeletonData->bones[bi];
            if (bone.modelNodeIndex >= result.Nodes.size()) continue;
            const auto& node = result.Nodes[bone.modelNodeIndex];
            if (!node.IsBone || node.BoneIndex != bi) boneFlagsMatch = false;
            boneNodes++;
        }
        checks.Check(boneFlagsMatch, "skeleton bones map to the expected nodes");
        checks.Check(boneNodes > 0, "at least one bone node was mapped");
        checks.Check(result.IntermediateNodeCount ==
                         result.Nodes.size() - boneNodes,
                     "intermediate node count counts nodes without a bone");
        checks.Check(result.IsValid(), "Yanagi inspection has no structural errors");

        checks.Section("Synthetic hierarchy with multiple children");
        Model synthetic;
        ModelNode root;
        root.Name = "Root";
        root.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 2.0f, 3.0f));
        ModelNode intermediate;
        intermediate.Name = "Intermediate";
        intermediate.LocalTransform = glm::scale(glm::mat4(1.0f), glm::vec3(2.0f));
        ModelNode arm;
        arm.Name = "Arm";
        arm.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0.5f, 0.0f, 0.0f));
        ModelNode leg;
        leg.Name = "Leg";
        leg.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(-0.5f, 0.0f, 0.0f));
        intermediate.Children.push_back(arm);
        intermediate.Children.push_back(leg);
        root.Children.push_back(intermediate);
        ModelNode second;
        second.Name = "Second";
        root.Children.push_back(second);
        synthetic.RootNode = root;
        BuildNodeTable(synthetic);
        synthetic.SkeletonData = std::make_shared<KomaEngine::Skeleton>();
        synthetic.SkeletonData->bones.resize(2);
        synthetic.SkeletonData->bones[0].name = "Arm";
        synthetic.SkeletonData->bones[0].modelNodeIndex = 2;
        synthetic.SkeletonData->bones[1].name = "Leg";
        synthetic.SkeletonData->bones[1].modelNodeIndex = 3;

        const BoneInspectorResult syntheticResult = inspector.Inspect(synthetic);
        checks.Check(syntheticResult.Nodes.size() == 5, "synthetic node count is five");
        checks.Check(syntheticResult.Nodes[0].ParentNodeIndex == KomaEngine::kInvalidModelNodeIndex,
                     "synthetic root has no parent");
        checks.Check(syntheticResult.Nodes[1].ChildNodeIndices.size() == 2,
                     "intermediate node has two children");
        checks.Check(syntheticResult.Nodes[2].ParentNodeIndex == 1 &&
                         syntheticResult.Nodes[3].ParentNodeIndex == 1,
                     "arm and leg share the intermediate parent");
        checks.Check(!syntheticResult.Nodes[1].IsBone,
                     "intermediate node has no bone");
        checks.Check(syntheticResult.IntermediateNodeCount == 3,
                     "three synthetic nodes have no bone");
        checks.Check(syntheticResult.IsValid(), "synthetic hierarchy is valid");
    }
    catch (const std::exception& error)
    {
        checks.Check(false, std::string("exception: ") + error.what());
    }

    std::cout << "bone_hierarchy_test: " << (checks.Failures == 0 ? "PASS" : "FAIL")
              << " checks=" << checks.Checks << " failures=" << checks.Failures << "\n";
    return checks.Failures == 0 ? 0 : 1;
}
