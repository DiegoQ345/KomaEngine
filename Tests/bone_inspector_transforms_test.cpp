#include "TestSupport.hpp"

#include <limits>
#include <map>

namespace
{
    Model MakeOrderModel()
    {
        Model model;
        model.Name = "Order";

        ModelNode root;
        root.Name = "Root";
        root.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(1.0f, 2.0f, 3.0f));
        ModelNode intermediate;
        intermediate.Name = "Intermediate";
        intermediate.LocalTransform = glm::scale(glm::mat4(1.0f), glm::vec3(2.0f, 3.0f, 4.0f));
        ModelNode bone;
        bone.Name = "Arm";
        bone.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0.5f, 0.0f, 0.0f));
        ModelNode sibling;
        sibling.Name = "Sibling";
        sibling.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 7.0f, 0.0f));
        intermediate.Children.push_back(bone);
        root.Children.push_back(intermediate);
        root.Children.push_back(sibling);
        model.RootNode = root;
        BuildNodeTable(model);

        model.SkeletonData = std::make_shared<KomaEngine::Skeleton>();
        KomaEngine::Bone skeletonBone;
        skeletonBone.name = "Arm";
        skeletonBone.modelNodeIndex = 2;
        skeletonBone.parentBoneIndex = -1;
        skeletonBone.localBindTransform = bone.LocalTransform;
        model.SkeletonData->bones.push_back(skeletonBone);
        model.SkeletonData->nameToIndex["Arm"] = 0;
        KomaEngine::Bone unboundBone;
        unboundBone.name = "Sibling";
        unboundBone.modelNodeIndex = 3;
        unboundBone.parentBoneIndex = -1;
        unboundBone.localBindTransform = sibling.LocalTransform;
        model.SkeletonData->bones.push_back(unboundBone);
        model.SkeletonData->nameToIndex["Sibling"] = 1;

        ModelMesh first;
        KomaEngine::BoneBinding binding;
        binding.skeletonBoneIndex = 0;
        binding.inverseBindMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(10.0f, 0.0f, 0.0f));
        first.BoneBindings.push_back(binding);
        ModelMesh second;
        binding.inverseBindMatrix = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 20.0f, 0.0f));
        second.BoneBindings.push_back(binding);
        model.Meshes.push_back(first);
        model.Meshes.push_back(second);
        return model;
    }

    std::size_t FindNodeByName(const BoneInspectorResult& result, const std::string& name)
    {
        for (const auto& node : result.Nodes)
            if (node.NodeName == name)
                return node.NodeIndex;
        return KomaEngine::kInvalidModelNodeIndex;
    }

    void DumpYanagi(const Model& model, const BoneInspectorResult& result)
    {
        std::cout << "nodes=" << result.Nodes.size()
                  << " bones=" << result.Bones.size()
                  << " meshes=" << model.Meshes.size()
                  << " valid=" << result.IsValid() << "\n";
        std::cout << "=== NODES ===\n";
        for (const auto& node : result.Nodes)
        {
            std::cout << node.NodeIndex << " | " << node.NodeName
                      << " | parent=" << node.ParentNodeIndex
                      << " | depth=" << node.Depth
                      << " | children=" << node.ChildNodeIndices.size()
                      << " | bone=" << node.IsBone << ":" << node.BoneIndex
                      << " | bind=" << node.HasBindLocalTransform
                      << " | match=" << node.BindLocalMatchesNodeLocal << "\n";
        }
        std::map<std::size_t, std::vector<std::size_t>> boneMeshes;
        for (const auto& binding : result.InverseBindBindings)
            boneMeshes[binding.SkeletonBoneIndex].push_back(binding.MeshIndex);
        std::cout << "=== MULTI-MESH BONES ===\n";
        for (const auto& entry : boneMeshes)
        {
            if (entry.second.size() < 2) continue;
            std::cout << "bone=" << entry.first
                      << " name='" << model.SkeletonData->bones[entry.first].name
                      << "' meshes=";
            for (std::size_t mesh : entry.second) std::cout << mesh << ",";
            std::cout << "\n";
        }
    }

    std::vector<BoneInspectorBindingInfo> FilterBindings(
        const std::vector<BoneInspectorBindingInfo>& source,
        std::size_t meshIndex,
        std::size_t boneIndex,
        bool filterMesh,
        bool filterBone)
    {
        std::vector<BoneInspectorBindingInfo> result;
        for (const auto& binding : source)
        {
            if (filterMesh && binding.MeshIndex != meshIndex) continue;
            if (filterBone && binding.SkeletonBoneIndex != boneIndex) continue;
            result.push_back(binding);
        }
        return result;
    }

    void CheckYanagiNode(
        TestChecks& checks,
        const Model& model,
        const BoneInspectorResult& result,
        const std::unordered_map<std::size_t, glm::mat4>& reference,
        const std::string& label,
        const std::string& name,
        std::size_t expectedIndex,
        std::size_t expectedParent,
        std::size_t expectedChildCount,
        bool expectedBone)
    {
        const std::size_t ni = FindNodeByName(result, name);
        checks.Check(ni == expectedIndex, label + ": node index and name");
        if (ni == KomaEngine::kInvalidModelNodeIndex || ni >= result.Nodes.size())
            return;
        const BoneInspectorNodeInfo& node = result.Nodes[ni];
        const bool importedDataMatches = ni < model.NodeTable.size() && model.NodeTable[ni] != nullptr &&
                                         model.NodeTable[ni]->Name == name;
        checks.Check(importedDataMatches &&
                         NearlyEqual(node.LocalTransform, model.NodeTable[ni]->LocalTransform),
                     label + ": local transform equals imported ModelNode");
        checks.Check(node.HasLocalTransform && node.HasGlobalTransform &&
                         NearlyEqual(node.GlobalTransform, reference.at(ni)),
                     label + ": global transform equals independent DFS reference");
        checks.Check(node.ParentNodeIndex == expectedParent,
                     label + ": immediate parent index");
        checks.Check(node.ChildNodeIndices.size() == expectedChildCount,
                     label + ": child count");
        checks.Check(node.IsBone == expectedBone,
                     label + ": bone flag");
        if (expectedBone)
        {
            checks.Check(node.BoneIndex != KomaEngine::kInvalidModelNodeIndex &&
                             node.HasBindLocalTransform &&
                             NearlyEqual(node.BindLocalTransform,
                                         model.SkeletonData->bones[node.BoneIndex].localBindTransform),
                         label + ": bind local equals Bone::localBindTransform");
        }
        else
        {
            checks.Check(!node.HasBindLocalTransform,
                         label + ": no bind local transform");
        }
    }

    void CheckFiveYanagiNodes(
        TestChecks& checks,
        const Model& model,
        const BoneInspectorResult& result)
    {
        checks.Section("Five real Yanagi nodes");
        const auto reference = ReferenceGlobals(model);
        CheckYanagiNode(checks, model, result, reference, "arm bone",
                        "Bip001 R UpperArm", 57, 56, 3, true);
        CheckYanagiNode(checks, model, result, reference, "leg bone",
                        "Bip001 L Thigh", 221, 11, 3, true);
        CheckYanagiNode(checks, model, result, reference, "root node",
                        "RootNode", 0, KomaEngine::kInvalidModelNodeIndex, 25, false);
        CheckYanagiNode(checks, model, result, reference, "intermediate node",
                        "Avatar_Female_Size03_Yanagi", 9, 0, 1, false);
        CheckYanagiNode(checks, model, result, reference, "auxiliary bone",
                        "Skn_L_Calf_Shake", 234, 233, 0, true);
    }

    void CheckYanagiMultiMeshBone(
        TestChecks& checks,
        const Model& model,
        const BoneInspector& inspector,
        const BoneInspectorResult& result)
    {
        checks.Section("One Yanagi bone bound in two meshes");
        const std::size_t boneIndex = 47;
        checks.Check(model.SkeletonData->bones[boneIndex].name == "Bip001 R UpperArm",
                     "selected bone is Bip001 R UpperArm");
        const auto query = inspector.GetBindingsForSkeletonBone(boneIndex);
        checks.Check(query.IsValidQuery() && query.HasBindings(),
                     "bone query is valid and returns bindings");
        checks.Check(query.Bindings.size() >= 2,
                     "bone has bindings in at least two meshes");
        std::size_t foundMeshes = 0;
        for (std::size_t meshIndex = 0; meshIndex < 2; ++meshIndex)
        {
            bool found = false;
            for (const auto& binding : query.Bindings)
            {
                if (binding.MeshIndex != meshIndex) continue;
                found = true;
                foundMeshes++;
                checks.Check(binding.SkeletonBoneIndex == boneIndex,
                             "mesh " + std::to_string(meshIndex) + " binding identifies the same global bone");
                const auto& source = model.Meshes[meshIndex].BoneBindings[binding.BindingIndexInMesh];
                checks.Check(source.skeletonBoneIndex == boneIndex &&
                                 NearlyEqual(source.inverseBindMatrix, binding.InverseBindMatrix),
                             "mesh " + std::to_string(meshIndex) + " inverse bind equals its original BoneBinding");
                glm::mat4 matrix(1.0f);
                checks.Check(inspector.GetInverseBindMatrix(meshIndex, boneIndex, matrix) &&
                                 NearlyEqual(matrix, source.inverseBindMatrix),
                             "mesh " + std::to_string(meshIndex) + " matrix query matches the original");
            }
            checks.Check(found, "bone has a binding in mesh " + std::to_string(meshIndex));
        }
        checks.Check(foundMeshes == 2, "two meshes were inspected for the same bone");
        checks.Check(result.Diagnostics.InvalidBoneBindingCount == 0,
                     "multi-mesh bindings are structurally valid");
    }

    void CheckYanagiTransforms(
        TestChecks& checks,
        const Model& model,
        const BoneInspector& inspector,
        const BoneInspectorResult& result)
    {
        const std::unordered_map<std::size_t, glm::mat4> reference = ReferenceGlobals(model);

        checks.Section("Yanagi local and global transforms for every node");
        bool localsMatch = true;
        bool globalsMatch = true;
        bool matrixListMatches = true;
        bool flagsMatch = true;
        for (std::size_t ni = 0; ni < result.Nodes.size(); ++ni)
        {
            const BoneInspectorNodeInfo& node = result.Nodes[ni];
            if (!node.HasLocalTransform || !node.HasGlobalTransform) flagsMatch = false;
            if (ni >= model.NodeTable.size() || !model.NodeTable[ni]) continue;
            if (!NearlyEqual(node.LocalTransform, model.NodeTable[ni]->LocalTransform)) localsMatch = false;
            const auto it = reference.find(ni);
            if (it == reference.end() || !NearlyEqual(node.GlobalTransform, it->second)) globalsMatch = false;
            if (ni >= result.GlobalNodeMatrices.size() ||
                !NearlyEqual(result.GlobalNodeMatrices[ni], node.GlobalTransform))
                matrixListMatches = false;
        }
        checks.Check(flagsMatch, "all Yanagi nodes have local and global transforms available");
        checks.Check(localsMatch, "node local transforms equal imported ModelNode transforms");
        checks.Check(globalsMatch, "node global transforms match an independent DFS accumulation");
        checks.Check(matrixListMatches, "GlobalNodeMatrices matches node global transforms");

        checks.Section("Yanagi bind local transforms");
        bool boneBindsMatch = true;
        bool bindsEqualLocal = true;
        bool intermediateHasNoBind = true;
        for (std::size_t ni = 0; ni < result.Nodes.size(); ++ni)
        {
            const BoneInspectorNodeInfo& node = result.Nodes[ni];
            if (node.IsBone && node.BoneIndex != KomaEngine::kInvalidModelNodeIndex)
            {
                const auto& bone = model.SkeletonData->bones[node.BoneIndex];
                if (!node.HasBindLocalTransform || !NearlyEqual(node.BindLocalTransform, bone.localBindTransform))
                    boneBindsMatch = false;
                if (!node.BindLocalMatchesNodeLocal) bindsEqualLocal = false;
            }
            else if (node.HasBindLocalTransform)
            {
                intermediateHasNoBind = false;
            }
        }
        checks.Check(boneBindsMatch, "bone bind local transforms equal Bone::localBindTransform");
        checks.Check(bindsEqualLocal, "imported bone bind transforms equal node local transforms");
        checks.Check(intermediateHasNoBind, "nodes without a bone report no bind local transform");

        checks.Section("Yanagi inverse bind table");
        std::size_t expected = 0;
        for (std::size_t mi = 0; mi < model.Meshes.size(); ++mi)
            expected += model.Meshes[mi].BoneBindings.size();
        checks.Check(result.InverseBindBindings.size() == expected,
                     "inverse bind table has one entry per BoneBinding");
        bool tableMatches = true;
        for (const auto& binding : result.InverseBindBindings)
        {
            if (binding.MeshIndex >= model.Meshes.size()) { tableMatches = false; continue; }
            const auto& source = model.Meshes[binding.MeshIndex].BoneBindings[binding.BindingIndexInMesh];
            if (source.skeletonBoneIndex != binding.SkeletonBoneIndex ||
                !NearlyEqual(source.inverseBindMatrix, binding.InverseBindMatrix) ||
                !binding.HasInverseBindMatrix)
                tableMatches = false;
        }
        checks.Check(tableMatches, "each inverse bind entry references its original mesh binding");
        checks.Check(result.Diagnostics.InvalidBoneBindingCount == 0,
                     "no invalid bone bindings in Yanagi");
        checks.Check(result.Diagnostics.NonFiniteInverseBindCount == 0,
                     "no non-finite inverse bind matrices in Yanagi");

        checks.Section("Yanagi inverse bind queries");
        bool meshQueriesMatch = true;
        bool boneQueriesMatch = true;
        bool pairQueriesMatch = true;
        for (std::size_t mi = 0; mi < model.Meshes.size(); ++mi)
        {
            const auto query = inspector.GetBindingsForMesh(mi);
            const auto expectedBindings = FilterBindings(result.InverseBindBindings, mi, 0, true, false);
            if (!query.IsValidQuery() || query.Bindings.size() != expectedBindings.size())
                meshQueriesMatch = false;
            for (std::size_t i = 0; i < query.Bindings.size() && i < expectedBindings.size(); ++i)
                if (query.Bindings[i].SkeletonBoneIndex != expectedBindings[i].SkeletonBoneIndex ||
                    !NearlyEqual(query.Bindings[i].InverseBindMatrix, expectedBindings[i].InverseBindMatrix))
                    meshQueriesMatch = false;
        }
        for (std::size_t bi = 0; bi < result.BoneCount; ++bi)
        {
            const auto query = inspector.GetBindingsForSkeletonBone(bi);
            const auto expectedBindings = FilterBindings(result.InverseBindBindings, 0, bi, false, true);
            if (!query.IsValidQuery() || query.Bindings.size() != expectedBindings.size())
                boneQueriesMatch = false;
            for (std::size_t i = 0; i < query.Bindings.size() && i < expectedBindings.size(); ++i)
                if (query.Bindings[i].MeshIndex != expectedBindings[i].MeshIndex ||
                    !NearlyEqual(query.Bindings[i].InverseBindMatrix, expectedBindings[i].InverseBindMatrix))
                    boneQueriesMatch = false;
        }
        for (const auto& source : result.InverseBindBindings)
        {
            const auto query = inspector.GetBindingsForMeshAndBone(source.MeshIndex, source.SkeletonBoneIndex);
            if (!query.IsValidQuery()) pairQueriesMatch = false;
            bool found = false;
            for (const auto& binding : query.Bindings)
                if (binding.BindingIndexInMesh == source.BindingIndexInMesh &&
                    NearlyEqual(binding.InverseBindMatrix, source.InverseBindMatrix))
                    found = true;
            if (!found) pairQueriesMatch = false;
            glm::mat4 matrix(1.0f);
            if (!inspector.GetInverseBindMatrix(source.MeshIndex, source.SkeletonBoneIndex, matrix) ||
                !NearlyEqual(matrix, source.InverseBindMatrix))
                pairQueriesMatch = false;
        }
        checks.Check(meshQueriesMatch, "mesh queries return exactly that mesh's bindings");
        checks.Check(boneQueriesMatch, "bone queries return exactly that bone's bindings");
        checks.Check(pairQueriesMatch, "mesh plus bone queries return the matching binding");
    }
}

int main(int argc, char** argv)
{
    TestGlContext gl;
    TestChecks checks;
    std::string path = "Assets/Models/Yanagi/Yanagi.fbx";
    bool dump = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--dump") dump = true;
        else path = arg;
    }

    try
    {
        Model model = LoadYanagi(path);
        BoneInspector inspector;
        const BoneInspectorResult result = inspector.Inspect(model);
        if (dump)
        {
            DumpYanagi(model, result);
            return 0;
        }

        CheckYanagiTransforms(checks, model, inspector, result);
        CheckFiveYanagiNodes(checks, model, result);
        CheckYanagiMultiMeshBone(checks, model, inspector, result);

        checks.Section("Multiplication order and intermediate nodes");
        Model order = MakeOrderModel();
        BoneInspector orderInspector;
        const BoneInspectorResult orderResult = orderInspector.Inspect(order);
        const glm::mat4 rootLocal = order.RootNode.LocalTransform;
        const glm::mat4 intermediateLocal = order.RootNode.Children[0].LocalTransform;
        const glm::mat4 boneLocal = order.RootNode.Children[0].Children[0].LocalTransform;
        const glm::mat4 expectedBoneGlobal = rootLocal * intermediateLocal * boneLocal;
        const glm::mat4 reversedOrder = boneLocal * intermediateLocal * rootLocal;
        const BoneInspectorNodeInfo& boneNode = orderResult.Nodes[2];
        checks.Check(!NearlyEqual(expectedBoneGlobal, reversedOrder),
                     "reference matrices distinguish the two multiplication orders");
        checks.Check(boneNode.HasLocalTransform && boneNode.HasGlobalTransform,
                     "synthetic bone node has local and global transforms");
        checks.Check(NearlyEqual(boneNode.LocalTransform, boneLocal),
                     "synthetic bone local transform is the ModelNode transform");
        checks.Check(NearlyEqual(boneNode.GlobalTransform, expectedBoneGlobal),
                     "global transform is parent global times local through all ancestors");
        checks.Check(!NearlyEqual(boneNode.GlobalTransform, reversedOrder),
                     "global transform does not use the reversed multiplication order");
        checks.Check(!orderResult.Nodes[1].IsBone && orderResult.Nodes[1].HasGlobalTransform &&
                         NearlyEqual(orderResult.Nodes[1].GlobalTransform, rootLocal * intermediateLocal),
                     "intermediate node has a global transform and no bind");
        checks.Check(!orderResult.Nodes[1].HasBindLocalTransform,
                     "intermediate node reports no bind local transform");
        checks.Check(orderResult.Nodes[0].ParentNodeIndex == KomaEngine::kInvalidModelNodeIndex &&
                         NearlyEqual(orderResult.Nodes[0].GlobalTransform, rootLocal),
                     "root global transform uses its own local transform");

        checks.Section("Inverse bind per mesh");
        const auto boneBindings = orderInspector.GetBindingsForSkeletonBone(0);
        checks.Check(boneBindings.IsValidQuery() && boneBindings.Bindings.size() == 2,
                     "one bone has bindings in two meshes");
        checks.Check(boneBindings.Bindings.size() == 2 &&
                         boneBindings.Bindings[0].MeshIndex != boneBindings.Bindings[1].MeshIndex,
                     "both bindings identify their own mesh");
        checks.Check(boneBindings.Bindings.size() == 2 &&
                         boneBindings.Bindings[0].SkeletonBoneIndex == 0 &&
                         boneBindings.Bindings[1].SkeletonBoneIndex == 0,
                     "both bindings identify the same global skeleton bone");
        glm::mat4 inverse0(1.0f);
        glm::mat4 inverse1(1.0f);
        checks.Check(orderInspector.GetInverseBindMatrix(0, 0, inverse0) &&
                         NearlyEqual(inverse0, order.Meshes[0].BoneBindings[0].inverseBindMatrix),
                     "mesh 0 inverse bind equals its original BoneBinding");
        checks.Check(orderInspector.GetInverseBindMatrix(1, 0, inverse1) &&
                         NearlyEqual(inverse1, order.Meshes[1].BoneBindings[0].inverseBindMatrix),
                     "mesh 1 inverse bind equals its original BoneBinding");
        checks.Check(!NearlyEqual(inverse0, inverse1),
                     "different meshes keep different inverse bind matrices");
        const auto missing = orderInspector.GetBindingsForMeshAndBone(1, 1);
        glm::mat4 absent(1.0f);
        checks.Check(missing.IsValidQuery() && !missing.HasBindings(),
                     "a bone without a binding in a mesh yields a valid empty query");
        checks.Check(!orderInspector.GetInverseBindMatrix(1, 1, absent),
                     "no inverse bind matrix exists for an unbound bone");

        checks.Section("Out-of-range queries");
        checks.Check(orderInspector.GetBindingsForMesh(2).Status ==
                         BoneInspectorBindingQueryStatus::InvalidMeshIndex,
                     "mesh index equal to mesh count is invalid");
        checks.Check(orderInspector.GetBindingsForSkeletonBone(2).Status ==
                         BoneInspectorBindingQueryStatus::InvalidBoneIndex,
                     "bone index equal to bone count is invalid");
        checks.Check(orderInspector.GetBindingsForMeshAndBone(2, 0).Status ==
                         BoneInspectorBindingQueryStatus::InvalidMeshIndex,
                     "pair query rejects an invalid mesh index first");
        checks.Check(orderInspector.GetBindingsForMeshAndBone(0, 2).Status ==
                         BoneInspectorBindingQueryStatus::InvalidBoneIndex,
                     "pair query rejects an invalid bone index");
        checks.Check(!orderInspector.GetInverseBindMatrix(2, 0, absent),
                     "matrix query rejects an invalid mesh index");

        checks.Section("Non-finite transforms");
        Model broken = MakeOrderModel();
        broken.RootNode.LocalTransform[0][0] = std::numeric_limits<float>::infinity();
        BuildNodeTable(broken);
        BoneInspector brokenInspector;
        const BoneInspectorResult brokenResult = brokenInspector.Inspect(broken);
        checks.Check(!brokenResult.Nodes[0].HasLocalTransform &&
                         !brokenResult.Nodes[0].HasGlobalTransform,
                     "non-finite node transforms are flagged as unavailable");
        checks.Check(brokenResult.Diagnostics.InvalidNodeTransformCount >= 1,
                     "non-finite node transforms are diagnosed");
        checks.Check(brokenResult.HasErrors() && !brokenResult.IsValid(),
                     "non-finite node transforms produce an invalid result");
        checks.Check(brokenResult.Nodes[2].HasLocalTransform &&
                         !brokenResult.Nodes[2].HasGlobalTransform,
                     "descendant local transform stays available but global does not");

        checks.Section("Bind local distinct from node local");
        Model altered = MakeOrderModel();
        altered.SkeletonData->bones[0].localBindTransform =
            glm::translate(glm::mat4(1.0f), glm::vec3(9.0f, 8.0f, 7.0f));
        BoneInspector alteredInspector;
        const BoneInspectorResult alteredResult = alteredInspector.Inspect(altered);
        checks.Check(alteredResult.Nodes[2].HasBindLocalTransform &&
                         NearlyEqual(alteredResult.Nodes[2].BindLocalTransform,
                                     altered.SkeletonData->bones[0].localBindTransform),
                     "bind local is read from Bone::localBindTransform");
        checks.Check(!NearlyEqual(alteredResult.Nodes[2].BindLocalTransform,
                                  alteredResult.Nodes[2].LocalTransform) &&
                         !alteredResult.Nodes[2].BindLocalMatchesNodeLocal,
                     "bind local is not replaced by the node local transform");
        checks.Check(NearlyEqual(alteredResult.Nodes[2].LocalTransform,
                                 altered.NodeTable[2]->LocalTransform),
                     "node local transform remains unchanged");

        checks.Section("Structural diagnostics");
        Model badBinding = MakeOrderModel();
        badBinding.Meshes[0].BoneBindings[0].skeletonBoneIndex = 99;
        BoneInspector badBindingInspector;
        const BoneInspectorResult badBindingResult = badBindingInspector.Inspect(badBinding);
        checks.Check(badBindingResult.Diagnostics.InvalidBoneBindingCount == 1 &&
                         badBindingResult.Diagnostics.InvalidBoneBindingIndices.size() == 1,
                     "binding referencing an invalid skeleton bone is diagnosed");
        checks.Check(badBindingResult.InverseBindBindings.size() == 1 &&
                         !badBindingInspector.GetBindingsForMesh(0).HasBindings(),
                     "invalid binding is excluded from query results");
        checks.Check(badBindingResult.HasErrors() && !badBindingResult.IsValid(),
                     "invalid binding produces an invalid result");

        Model nonFiniteBinding = MakeOrderModel();
        nonFiniteBinding.Meshes[1].BoneBindings[0].inverseBindMatrix[0][0] =
            std::numeric_limits<float>::quiet_NaN();
        BoneInspector nonFiniteBindingInspector;
        const BoneInspectorResult nonFiniteBindingResult = nonFiniteBindingInspector.Inspect(nonFiniteBinding);
        checks.Check(nonFiniteBindingResult.Diagnostics.NonFiniteInverseBindCount == 1,
                     "non-finite inverse bind is diagnosed");
        glm::mat4 skipped(1.0f);
        checks.Check(!nonFiniteBindingResult.InverseBindBindings.empty() &&
                         !nonFiniteBindingResult.InverseBindBindings.back().HasInverseBindMatrix &&
                         !nonFiniteBindingInspector.GetInverseBindMatrix(1, 0, skipped),
                     "non-finite inverse bind is flagged as unavailable");

        Model ambiguous = MakeOrderModel();
        ambiguous.SkeletonData->bones[1].modelNodeIndex = 2;
        BoneInspector ambiguousInspector;
        const BoneInspectorResult ambiguousResult = ambiguousInspector.Inspect(ambiguous);
        checks.Check(ambiguousResult.Diagnostics.AmbiguousBoneNodeIndexCount == 1 &&
                         ambiguousResult.Nodes[2].BoneIndex == KomaEngine::kInvalidModelNodeIndex &&
                         !ambiguousResult.Nodes[2].HasBindLocalTransform,
                     "two bones on one node are diagnosed and leave no ambiguous bind");

        Model inconsistent = MakeOrderModel();
        inconsistent.NodeTable[1] = nullptr;
        BoneInspector inconsistentInspector;
        const BoneInspectorResult inconsistentResult = inconsistentInspector.Inspect(inconsistent);
        checks.Check(inconsistentResult.Diagnostics.InvalidNodeTableEntryCount > 0 &&
                         !inconsistentResult.Diagnostics.DfsOrderMatchesNodeTable &&
                         !inconsistentResult.IsValid(),
                     "RootNode/NodeTable inconsistency is diagnosed");

        checks.Section("Original data is not modified");
        std::vector<glm::mat4> originalNodeLocals;
        std::vector<std::string> originalNames;
        for (const auto& node : model.NodeTable)
        {
            originalNames.push_back(node->Name);
            originalNodeLocals.push_back(node->LocalTransform);
        }
        std::vector<glm::mat4> originalBinds;
        for (const auto& bone : model.SkeletonData->bones)
            originalBinds.push_back(bone.localBindTransform);
        std::vector<glm::mat4> originalInverseBinds;
        for (const auto& mesh : model.Meshes)
            for (const auto& binding : mesh.BoneBindings)
                originalInverseBinds.push_back(binding.inverseBindMatrix);

        const BoneInspectorResult repeat = inspector.Inspect(model);
        inspector.GetBindingsForSkeletonBone(0);
        bool originalsIntact = originalNames.size() == model.NodeTable.size() &&
                               originalNodeLocals.size() == model.NodeTable.size() &&
                               originalBinds.size() == model.SkeletonData->bones.size();
        for (std::size_t i = 0; i < originalNames.size() && originalsIntact; ++i)
            if (originalNames[i] != model.NodeTable[i]->Name ||
                !NearlyEqual(originalNodeLocals[i], model.NodeTable[i]->LocalTransform))
                originalsIntact = false;
        for (std::size_t i = 0; i < originalBinds.size() && originalsIntact; ++i)
            if (!NearlyEqual(originalBinds[i], model.SkeletonData->bones[i].localBindTransform))
                originalsIntact = false;
        std::size_t inverseIndex = 0;
        for (const auto& mesh : model.Meshes)
            for (const auto& binding : mesh.BoneBindings)
            {
                if (inverseIndex >= originalInverseBinds.size() ||
                    !NearlyEqual(originalInverseBinds[inverseIndex], binding.inverseBindMatrix))
                    originalsIntact = false;
                inverseIndex++;
            }
        checks.Check(originalsIntact, "inspection and queries leave original model data untouched");
        checks.Check(repeat.Nodes.size() == result.Nodes.size() &&
                         repeat.InverseBindBindings.size() == result.InverseBindBindings.size(),
                     "repeated Inspect returns the same hierarchy and binding counts");
        checks.Check(inspector.SelectBone(result.BoneCount - 1) && inspector.GetSelectedBone() != nullptr,
                     "selection API still works after repeated inspection");
        const BoneInspectorResult afterOrder = inspector.Inspect(order);
        checks.Check(afterOrder.BoneCount == 2 && !inspector.HasSelection(),
                     "inspecting another model resets an invalid selection");
        const BoneInspectorResult backToYanagi = inspector.Inspect(model);
        checks.Check(backToYanagi.BoneCount == result.BoneCount &&
                         backToYanagi.Nodes.size() == result.Nodes.size(),
                     "switching models twice restores the original inspection shape");
    }
    catch (const std::exception& error)
    {
        checks.Check(false, std::string("exception: ") + error.what());
    }

    std::cout << "bone_inspector_transforms_test: " << (checks.Failures == 0 ? "PASS" : "FAIL")
              << " checks=" << checks.Checks << " failures=" << checks.Failures << "\n";
    return checks.Failures == 0 ? 0 : 1;
}
