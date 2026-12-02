#include "TestSupport.hpp"
#include "Animation/ReferencePose.hpp"
#include "Assets/Animation.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Assets/Skeleton.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <vector>

using namespace KomaEngine;

namespace
{
    // ----------------------------- Deterministic FNV-1a 64 -----------------------------
    struct Fnv1a64
    {
        uint64_t Value = 1469598103934665603ull;
        void AppendBytes(const void* data, std::size_t size)
        {
            const auto* bytes = static_cast<const unsigned char*>(data);
            for (std::size_t i = 0; i < size; ++i)
            {
                Value ^= static_cast<uint64_t>(bytes[i]);
                Value *= 1099511628211ull;
            }
        }
    };

    void HashU64(Fnv1a64& h, uint64_t v)
    {
        unsigned char b[8];
        for (int i = 0; i < 8; ++i)
            b[i] = static_cast<unsigned char>((v >> (i * 8)) & 0xFFu);
        h.AppendBytes(b, sizeof(b));
    }

    void HashU32(Fnv1a64& h, uint32_t v)
    {
        unsigned char b[4];
        for (int i = 0; i < 4; ++i)
            b[i] = static_cast<unsigned char>((v >> (i * 8)) & 0xFFu);
        h.AppendBytes(b, sizeof(b));
    }

    bool IsFiniteFloat(float v) { return std::isfinite(v); }

    bool HashFloat(Fnv1a64& h, float v)
    {
        if (!IsFiniteFloat(v))
            return false;
        uint32_t bits = 0;
        static_assert(sizeof(float) == sizeof(uint32_t));
        std::memcpy(&bits, &v, sizeof(uint32_t));
        HashU32(h, bits);
        return true;
    }

    bool HashMat4(Fnv1a64& h, const glm::mat4& m)
    {
        // Fixed order: columns 0..3, rows 0..3
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                if (!HashFloat(h, m[c][r]))
                    return false;
        return true;
    }

    void HashString(Fnv1a64& h, const std::string& s)
    {
        HashU64(h, static_cast<uint64_t>(s.size()));
        if (!s.empty())
            h.AppendBytes(s.data(), s.size());
    }

    bool HashNodeTable(Fnv1a64& h, const Model& model)
    {
        HashU64(h, static_cast<uint64_t>(model.NodeTable.size()));
        for (const auto& node : model.NodeTable)
        {
            if (!node)
                return false;
            HashString(h, node->Name);
            if (!HashMat4(h, node->LocalTransform))
                return false;
        }
        return true;
    }

    bool HashBoneLocalBindTransforms(Fnv1a64& h, const Model& model)
    {
        const bool hasSkel = (model.SkeletonData != nullptr);
        HashU32(h, hasSkel ? 1u : 0u);
        if (!hasSkel)
            return true;
        HashU64(h, static_cast<uint64_t>(model.SkeletonData->bones.size()));
        for (const Bone& b : model.SkeletonData->bones)
        {
            HashString(h, b.name);
            HashU64(h, static_cast<uint64_t>(b.modelNodeIndex));
            HashU32(h, static_cast<uint32_t>(static_cast<int32_t>(b.parentBoneIndex)));
            if (!HashMat4(h, b.localBindTransform))
                return false;
        }
        // nameToIndex structural data
        HashU64(h, static_cast<uint64_t>(model.SkeletonData->nameToIndex.size()));
        // Serialize in deterministic order by bone name present in map? unordered_map iteration is not deterministic.
        // The prompt states "Todos los nombres y datos estructurales relevantes de los huesos, si se incluyen en el fixture".
        // To be deterministic, we serialize by bones vector order (already deterministic).
        return true;
    }

    bool HashBoneBindings(Fnv1a64& h, const Model& model)
    {
        HashU64(h, static_cast<uint64_t>(model.Meshes.size()));
        for (const ModelMesh& mesh : model.Meshes)
        {
            HashU64(h, static_cast<uint64_t>(mesh.BoneBindings.size()));
            for (const BoneBinding& bb : mesh.BoneBindings)
            {
                HashU64(h, static_cast<uint64_t>(bb.skeletonBoneIndex));
                if (!HashMat4(h, bb.inverseBindMatrix))
                    return false;
            }
        }
        return true;
    }

    bool HashRootNode(Fnv1a64& h, const ModelNode& node)
    {
        HashString(h, node.Name);
        if (!HashMat4(h, node.LocalTransform))
            return false;
        HashU64(h, static_cast<uint64_t>(node.MeshIndices.size()));
        for (std::size_t idx : node.MeshIndices)
            HashU64(h, static_cast<uint64_t>(idx));
        HashU64(h, static_cast<uint64_t>(node.Children.size()));
        for (const ModelNode& child : node.Children)
            if (!HashRootNode(h, child))
                return false;
        return true;
    }

    bool HashRootNodeHierarchy(Fnv1a64& h, const Model& model)
    {
        return HashRootNode(h, model.RootNode);
    }

    bool HashSkeletonStructural(Fnv1a64& h, const Model& model)
    {
        const bool hasSkel = (model.SkeletonData != nullptr);
        HashU32(h, hasSkel ? 1u : 0u);
        if (!hasSkel)
            return true;
        const Skeleton& skel = *model.SkeletonData;
        HashU64(h, static_cast<uint64_t>(skel.bones.size()));
        for (const Bone& b : skel.bones)
        {
            HashString(h, b.name);
            HashU64(h, static_cast<uint64_t>(b.modelNodeIndex));
            HashU32(h, static_cast<uint32_t>(static_cast<int32_t>(b.parentBoneIndex)));
            if (!HashMat4(h, b.localBindTransform))
                return false;
        }
        // nameToIndex deterministic serialization
        std::vector<std::string> keys;
        keys.reserve(skel.nameToIndex.size());
        for (const auto& kv : skel.nameToIndex)
            keys.push_back(kv.first);
        std::sort(keys.begin(), keys.end());
        HashU64(h, static_cast<uint64_t>(keys.size()));
        for (const std::string& k : keys)
        {
            HashString(h, k);
            const auto it = skel.nameToIndex.find(k);
            HashU64(h, static_cast<uint64_t>(it == skel.nameToIndex.end() ? kInvalidModelNodeIndex : it->second));
        }
        return true;
    }

    struct ModelHashes
    {
        uint64_t NodeTable = 0;
        uint64_t Bones = 0;
        uint64_t Bindings = 0;
        bool Ok = false;
    };

    ModelHashes ComputeHashes(const Model& model)
    {
        ModelHashes out;
        Fnv1a64 hn, hb, hbb;
        if (!HashNodeTable(hn, model)) return out;
        if (!HashBoneLocalBindTransforms(hb, model)) return out;
        if (!HashBoneBindings(hbb, model)) return out;
        out.NodeTable = hn.Value;
        out.Bones = hb.Value;
        out.Bindings = hbb.Value;
        out.Ok = true;
        return out;
    }

    bool SameHashes(const ModelHashes& a, const ModelHashes& b)
    {
        return a.Ok && b.Ok && a.NodeTable == b.NodeTable && a.Bones == b.Bones && a.Bindings == b.Bindings;
    }

    // ----------------------------- Synthetic model helpers -----------------------------
    glm::mat4 TRS(const glm::vec3& t, const glm::quat& r, const glm::vec3& s)
    {
        return glm::translate(glm::mat4(1.0f), t) * glm::mat4_cast(glm::normalize(r)) * glm::scale(glm::mat4(1.0f), s);
    }

    std::shared_ptr<Model> MakeSimpleModel()
    {
        auto model = std::make_shared<Model>();
        model->Name = "Simple";
        ModelNode root; root.Name = "Root"; root.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0,0,0));
        ModelNode pelvis; pelvis.Name = "Pelvis"; pelvis.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0,1,0));
        ModelNode spine; spine.Name = "Spine"; spine.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0,0.5f,0));
        ModelNode head; head.Name = "Head"; head.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0,0.25f,0));
        ModelNode arm; arm.Name = "Arm"; arm.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(1,0,0));
        spine.Children.push_back(head);
        pelvis.Children.push_back(spine);
        pelvis.Children.push_back(arm);
        root.Children.push_back(pelvis);
        model->RootNode = root;
        BuildNodeTable(*model);

        model->SkeletonData = std::make_shared<Skeleton>();
        auto addBone = [&](const std::string& name, std::size_t nodeIdx, int parent, const glm::mat4& bind) {
            Bone b; b.name = name; b.modelNodeIndex = nodeIdx; b.parentBoneIndex = parent; b.localBindTransform = bind;
            model->SkeletonData->nameToIndex[name] = model->SkeletonData->bones.size();
            model->SkeletonData->bones.push_back(b);
        };
        // DFS: Root(0), Pelvis(1), Spine(2), Head(3), Arm(4)
        addBone("Root", 0, -1, model->NodeTable[0]->LocalTransform);
        addBone("Pelvis", 1, 0, model->NodeTable[1]->LocalTransform);
        addBone("Spine", 2, 1, model->NodeTable[2]->LocalTransform);
        addBone("Head", 3, 2, model->NodeTable[3]->LocalTransform);
        addBone("Arm", 4, 1, model->NodeTable[4]->LocalTransform);

        // Mesh with bone bindings
        ModelMesh mesh;
        mesh.MaterialIndex = 0;
        BoneBinding bb0; bb0.skeletonBoneIndex = 1; bb0.inverseBindMatrix = glm::inverse(glm::translate(glm::mat4(1.0f), glm::vec3(0,1,0)));
        BoneBinding bb1; bb1.skeletonBoneIndex = 2; bb1.inverseBindMatrix = glm::inverse(glm::translate(glm::mat4(1.0f), glm::vec3(0,1.5f,0)));
        mesh.BoneBindings = {bb0, bb1};
        mesh.SkinWeights.resize(2); // minimal
        model->Meshes.push_back(mesh);

        return model;
    }

    std::shared_ptr<Model> MakeClipModel()
    {
        auto model = std::make_shared<Model>();
        model->Name = "ClipModel";
        ModelNode root; root.Name = "Root"; root.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0, 0, 0));
        ModelNode pelvis; pelvis.Name = "Pelvis"; pelvis.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(0, 1, 0));
        ModelNode spine; spine.Name = "Spine";
        spine.LocalTransform = TRS(glm::vec3(0, 0.5f, 0), glm::angleAxis(glm::radians(10.0f), glm::vec3(0, 1, 0)), glm::vec3(1.0f, 1.0f, 1.0f));
        ModelNode head; head.Name = "Head"; head.LocalTransform = TRS(glm::vec3(0, 0.25f, 0), glm::quat(1, 0, 0, 0), glm::vec3(1, 1, 1));
        ModelNode arm; arm.Name = "Arm"; arm.LocalTransform = glm::translate(glm::mat4(1.0f), glm::vec3(1, 0, 0));
        spine.Children.push_back(head);
        pelvis.Children.push_back(spine);
        pelvis.Children.push_back(arm);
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
        addBone("Root", 0, -1);
        addBone("Pelvis", 1, 0);
        addBone("Spine", 2, 1);
        addBone("Head", 3, 2);
        addBone("Arm", 4, 1);

        ModelMesh mesh;
        BoneBinding bb0; bb0.skeletonBoneIndex = 1; bb0.inverseBindMatrix = glm::inverse(glm::translate(glm::mat4(1.0f), glm::vec3(0, 1, 0)));
        BoneBinding bb1; bb1.skeletonBoneIndex = 2; bb1.inverseBindMatrix = glm::inverse(glm::translate(glm::mat4(1.0f), glm::vec3(0, 1.5f, 0)));
        mesh.BoneBindings = {bb0, bb1};
        mesh.SkinWeights.resize(2);
        model->Meshes.push_back(mesh);
        return model;
    }

    void MutateModelTransforms(Model& model)
    {
        for (auto& node : model.NodeTable)
        {
            if (node)
                node->LocalTransform = glm::translate(node->LocalTransform, glm::vec3(3.0f, 4.0f, 5.0f));
        }
        std::function<void(ModelNode&)> visit = [&](ModelNode& n) {
            n.LocalTransform = glm::translate(n.LocalTransform, glm::vec3(3.0f, 4.0f, 5.0f));
            for (auto& c : n.Children) visit(c);
        };
        visit(model.RootNode);
        if (model.SkeletonData)
        {
            for (auto& b : model.SkeletonData->bones)
                b.localBindTransform = glm::translate(b.localBindTransform, glm::vec3(7.0f, 0.0f, 0.0f));
        }
        for (auto& mesh : model.Meshes)
        {
            for (auto& bb : mesh.BoneBindings)
                bb.inverseBindMatrix = glm::translate(bb.inverseBindMatrix, glm::vec3(1.0f, 2.0f, 3.0f));
        }
    }

    bool CheckHashesUnchanged(TestChecks& checks, const ModelHashes& before, const Model& model, const std::string& label)
    {
        const ModelHashes after = ComputeHashes(model);
        checks.Check(after.Ok, label + ": hashes computed after");
        checks.Check(SameHashes(before, after), label + ": NodeTable/Bone/Binding hashes unchanged");
        return SameHashes(before, after);
    }
}

int main()
{
    TestChecks checks;

    try
    {
        checks.Section("Test 1 - Bind pose");
        {
            auto model = MakeSimpleModel();
            const ModelHashes before = ComputeHashes(*model);
            checks.Check(before.Ok, "bind: hashes before ok");

            auto poseOpt = ReferencePose::CaptureBindPose(*model);
            checks.Check(poseOpt.has_value(), "bind: capture ok");
            if (poseOpt.has_value())
            {
                const ReferencePose& pose = *poseOpt;
                checks.Check(pose.IsValid(), "bind: valid");
                checks.Check(pose.GetSource() == ReferencePoseSource::BindPose, "bind: source");
                checks.Check(pose.GetNodeCount() == model->NodeTable.size(), "bind: node count");
                checks.Check(pose.GetNodeLocalTransforms().size() == model->NodeTable.size(), "bind: transforms size");
                bool matricesMatch = true;
                for (std::size_t i = 0; i < model->NodeTable.size(); ++i)
                {
                    if (!NearlyEqual(pose.GetNodeLocalTransforms()[i], model->NodeTable[i]->LocalTransform, 1e-5f))
                        matricesMatch = false;
                }
                checks.Check(matricesMatch, "bind: matrices match NodeTable LocalTransform");
                checks.Check(pose.GetClipName().empty(), "bind: clip name empty");
                checks.Check(pose.GetCaptureTimeSeconds() == 0.0, "bind: capture time 0");
            }
            CheckHashesUnchanged(checks, before, *model, "bind");
        }

        checks.Section("Test 2 - Clip frame");
        {
            auto model = MakeClipModel();
            AnimationClip clip;
            clip.Name = "TestClip";
            clip.Duration = 60.0;
            clip.TicksPerSecond = 30.0; // 2 seconds

            AnimationTrack spineTrack;
            spineTrack.NodeIndex = 2;
            spineTrack.NodeName = "Spine";
            spineTrack.PositionKeys.push_back({0.0, glm::vec3(0.0f, 0.5f, 0.0f)});
            spineTrack.PositionKeys.push_back({30.0, glm::vec3(0.0f, 1.0f, 0.0f)}); // 1s
            // rotation missing -> should keep base
            spineTrack.ScaleKeys.push_back({0.0, glm::vec3(1.0f, 1.0f, 1.0f)});
            spineTrack.ScaleKeys.push_back({30.0, glm::vec3(2.0f, 2.0f, 2.0f)});
            clip.Tracks.push_back(spineTrack);

            AnimationTrack headTrack;
            headTrack.NodeIndex = 3;
            headTrack.NodeName = "Head";
            headTrack.RotationKeys.push_back({0.0, glm::quat(1,0,0,0)});
            headTrack.RotationKeys.push_back({30.0, glm::angleAxis(glm::radians(90.0f), glm::vec3(0,1,0))});
            // position and scale missing
            clip.Tracks.push_back(headTrack);

            const ModelHashes before = ComputeHashes(*model);
            checks.Check(before.Ok, "clip: hashes before ok");

            auto poseOpt = ReferencePose::CaptureFromClipFrame(*model, clip, 1.0); // 30 ticks
            checks.Check(poseOpt.has_value(), "clip: capture ok");
            if (poseOpt.has_value())
            {
                const ReferencePose& pose = *poseOpt;
                checks.Check(pose.IsValid(), "clip: valid");
                checks.Check(pose.GetSource() == ReferencePoseSource::ClipFrame, "clip: source");
                checks.Check(pose.GetClipName() == "TestClip", "clip: clip name metadata");
                checks.Check(std::fabs(pose.GetCaptureTimeSeconds() - 1.0) < 1e-9, "clip: capture time metadata");
                checks.Check(pose.GetNodeCount() == model->NodeTable.size(), "clip: node count");

                // Spine: position interpolated to (0,1,0), rotation base kept, scale interpolated to (2,2,2)
                const glm::mat4 spineBase = model->NodeTable[2]->LocalTransform;
                glm::vec3 baseT(spineBase[3]);
                glm::vec3 baseS(glm::length(glm::vec3(spineBase[0])), glm::length(glm::vec3(spineBase[1])), glm::length(glm::vec3(spineBase[2])));
                glm::mat3 baseRMat(glm::vec3(spineBase[0]) / baseS.x, glm::vec3(spineBase[1]) / baseS.y, glm::vec3(spineBase[2]) / baseS.z);
                glm::quat baseR = glm::normalize(glm::quat_cast(baseRMat));

                const glm::mat4 spineCaptured = pose.GetNodeLocalTransforms()[2];
                const glm::vec3 capT(spineCaptured[3]);
                const glm::vec3 capS(glm::length(glm::vec3(spineCaptured[0])), glm::length(glm::vec3(spineCaptured[1])), glm::length(glm::vec3(spineCaptured[2])));
                glm::mat3 capRMat(glm::vec3(spineCaptured[0]) / capS.x, glm::vec3(spineCaptured[1]) / capS.y, glm::vec3(spineCaptured[2]) / capS.z);
                glm::quat capR = glm::normalize(glm::quat_cast(capRMat));

                checks.Check(std::fabs(capT.x - 0.0f) < 1e-3f && std::fabs(capT.y - 1.0f) < 1e-3f && std::fabs(capT.z - 0.0f) < 1e-3f, "clip: spine position interpolated");
                checks.Check(std::fabs(capS.x - 2.0f) < 1e-3f && std::fabs(capS.y - 2.0f) < 1e-3f && std::fabs(capS.z - 2.0f) < 1e-3f, "clip: spine scale interpolated");
                float dotR = std::fabs(glm::dot(capR, baseR));
                checks.Check(dotR > 0.999f, "clip: spine rotation preserved (channel missing)");

                // Head: rotation interpolated, position/scale preserved
                const glm::mat4 headBase = model->NodeTable[3]->LocalTransform;
                glm::vec3 headBaseT(headBase[3]);
                glm::vec3 headBaseS(glm::length(glm::vec3(headBase[0])), glm::length(glm::vec3(headBase[1])), glm::length(glm::vec3(headBase[2])));
                const glm::mat4 headCaptured = pose.GetNodeLocalTransforms()[3];
                glm::vec3 headCapT(headCaptured[3]);
                glm::vec3 headCapS(glm::length(glm::vec3(headCaptured[0])), glm::length(glm::vec3(headCaptured[1])), glm::length(glm::vec3(headCaptured[2])));
                glm::mat3 headCapRMat(glm::vec3(headCaptured[0]) / headCapS.x, glm::vec3(headCaptured[1]) / headCapS.y, glm::vec3(headCaptured[2]) / headCapS.z);
                glm::quat headCapR = glm::normalize(glm::quat_cast(headCapRMat));
                glm::quat expectedHeadR = glm::normalize(glm::angleAxis(glm::radians(90.0f), glm::vec3(0,1,0)));
                checks.Check(std::fabs(headCapT.x - headBaseT.x) < 1e-3f && std::fabs(headCapT.y - headBaseT.y) < 1e-3f && std::fabs(headCapT.z - headBaseT.z) < 1e-3f, "clip: head position preserved");
                checks.Check(std::fabs(headCapS.x - headBaseS.x) < 1e-3f && std::fabs(headCapS.y - headBaseS.y) < 1e-3f && std::fabs(headCapS.z - headBaseS.z) < 1e-3f, "clip: head scale preserved");
                checks.Check(std::fabs(glm::dot(headCapR, expectedHeadR)) > 0.999f, "clip: head rotation interpolated");

                // Untouched node remains identical to bind
                checks.Check(NearlyEqual(pose.GetNodeLocalTransforms()[4], model->NodeTable[4]->LocalTransform, 1e-5f), "clip: untouched node preserved");
            }
            CheckHashesUnchanged(checks, before, *model, "clip");
        }

        checks.Section("Test 3 - Current pose");
        {
            auto model = MakeSimpleModel();
            const ModelHashes before = ComputeHashes(*model);
            checks.Check(before.Ok, "current: hashes before ok");

            std::vector<glm::mat4> current(model->NodeTable.size(), glm::mat4(1.0f));
            for (std::size_t i = 0; i < current.size(); ++i)
                current[i] = glm::translate(glm::mat4(1.0f), glm::vec3(static_cast<float>(i), 10.0f + i, -1.0f));

            auto poseOpt = ReferencePose::CaptureFromCurrentPose(*model, current);
            checks.Check(poseOpt.has_value(), "current: capture ok");
            if (poseOpt.has_value())
            {
                const ReferencePose& pose = *poseOpt;
                checks.Check(pose.IsValid(), "current: valid");
                checks.Check(pose.GetSource() == ReferencePoseSource::CurrentPose, "current: source");
                checks.Check(pose.GetNodeCount() == current.size(), "current: node count");
                bool matches = true;
                for (std::size_t i = 0; i < current.size(); ++i)
                    if (!NearlyEqual(pose.GetNodeLocalTransforms()[i], current[i], 1e-5f)) matches = false;
                checks.Check(matches, "current: stored matches buffer");
            }
            CheckHashesUnchanged(checks, before, *model, "current");
        }

        checks.Section("Test 4 - Independence");
        {
            auto model = MakeSimpleModel();
            std::vector<glm::mat4> sourceBuffer(model->NodeTable.size(), glm::mat4(1.0f));
            for (std::size_t i = 0; i < sourceBuffer.size(); ++i)
                sourceBuffer[i] = glm::translate(glm::mat4(1.0f), glm::vec3(1.0f + i, 2.0f, 3.0f));

            auto poseOpt = ReferencePose::CaptureFromCurrentPose(*model, sourceBuffer);
            checks.Check(poseOpt.has_value(), "indep: capture ok");
            if (poseOpt.has_value())
            {
                const ReferencePose pose = *poseOpt; // copy
                const std::vector<glm::mat4> captured = pose.GetNodeLocalTransforms();

                for (auto& m : sourceBuffer)
                    m = glm::translate(glm::mat4(1.0f), glm::vec3(999.0f, 999.0f, 999.0f));
                bool unchangedAfterBuffer = true;
                for (std::size_t i = 0; i < captured.size(); ++i)
                    if (!NearlyEqual(pose.GetNodeLocalTransforms()[i], captured[i], 1e-5f)) unchangedAfterBuffer = false;
                checks.Check(unchangedAfterBuffer, "indep: captured pose unchanged after mutating source buffer");

                MutateModelTransforms(*model);
                bool unchangedAfterModel = true;
                for (std::size_t i = 0; i < captured.size(); ++i)
                    if (!NearlyEqual(pose.GetNodeLocalTransforms()[i], captured[i], 1e-5f)) unchangedAfterModel = false;
                checks.Check(unchangedAfterModel, "indep: captured pose unchanged after mutating model");
                checks.Check(pose.IsValid(), "indep: still valid");
                checks.Check(pose.GetNodeLocalTransforms().data() != sourceBuffer.data(), "indep: no reference to source buffer");
            }
        }

        checks.Section("Test 5 - Compatibility");
        {
            auto model = MakeSimpleModel();
            auto poseOpt = ReferencePose::CaptureBindPose(*model);
            checks.Check(poseOpt.has_value(), "compat: capture ok");
            if (poseOpt.has_value())
            {
                const ReferencePose& pose = *poseOpt;
                checks.Check(pose.IsCompatibleWith(*model), "compat: same model");

                auto sameStructDifferentTransforms = MakeSimpleModel();
                MutateModelTransforms(*sameStructDifferentTransforms);
                // Restore structural consistency? MutateModelTransforms changed NodeTable and RootNode but same structure/names/parenting
                checks.Check(pose.IsCompatibleWith(*sameStructDifferentTransforms), "compat: same structure different transforms");

                auto differentCount = MakeSimpleModel();
                ModelNode extra; extra.Name = "Extra"; extra.LocalTransform = glm::mat4(1.0f);
                differentCount->RootNode.Children.push_back(extra);
                BuildNodeTable(*differentCount);
                checks.Check(!pose.IsCompatibleWith(*differentCount), "compat: different node count");

                auto differentNames = MakeSimpleModel();
                differentNames->RootNode.Children[0].Children[1].Name = "ArmRenamed";
                BuildNodeTable(*differentNames);
                checks.Check(!pose.IsCompatibleWith(*differentNames), "compat: different node name");

                auto differentHierarchy = MakeSimpleModel();
                // move Arm under Spine instead of Pelvis
                ModelNode movedArm = differentHierarchy->RootNode.Children[0].Children[1];
                differentHierarchy->RootNode.Children[0].Children.pop_back();
                differentHierarchy->RootNode.Children[0].Children[0].Children.push_back(movedArm);
                BuildNodeTable(*differentHierarchy);
                checks.Check(!pose.IsCompatibleWith(*differentHierarchy), "compat: different parent/child relation");
            }
        }

        checks.Section("Test 6 - Invalid inputs");
        {
            auto model = MakeSimpleModel();

            Model emptyTableModel = *model;
            emptyTableModel.NodeTable.clear();
            checks.Check(!ReferencePose::CaptureBindPose(emptyTableModel).has_value(), "invalid: empty NodeTable");

            AnimationClip clip; clip.Name = "C"; clip.Duration = 30.0; clip.TicksPerSecond = 30.0;
            AnimationTrack tr; tr.NodeIndex = 0; tr.NodeName = "Root"; tr.PositionKeys.push_back({0.0, glm::vec3(0)}); clip.Tracks.push_back(tr);
            checks.Check(!ReferencePose::CaptureFromClipFrame(*model, clip, std::numeric_limits<double>::quiet_NaN()).has_value(), "invalid: NaN time");
            checks.Check(!ReferencePose::CaptureFromClipFrame(*model, clip, std::numeric_limits<double>::infinity()).has_value(), "invalid: inf time");
            checks.Check(!ReferencePose::CaptureFromClipFrame(*model, clip, -1.0).has_value(), "invalid: negative time");

            std::vector<glm::mat4> wrongSize(model->NodeTable.size() - 1, glm::mat4(1.0f));
            checks.Check(!ReferencePose::CaptureFromCurrentPose(*model, wrongSize).has_value(), "invalid: buffer size mismatch");

            std::vector<glm::mat4> nanBuf(model->NodeTable.size(), glm::mat4(1.0f));
            nanBuf[1][0][0] = std::numeric_limits<float>::quiet_NaN();
            checks.Check(!ReferencePose::CaptureFromCurrentPose(*model, nanBuf).has_value(), "invalid: NaN matrix in buffer");
            nanBuf[1][0][0] = std::numeric_limits<float>::infinity();
            checks.Check(!ReferencePose::CaptureFromCurrentPose(*model, nanBuf).has_value(), "invalid: Inf matrix in buffer");

            AnimationClip badIndexClip = clip;
            badIndexClip.Tracks[0].NodeIndex = 999;
            checks.Check(!ReferencePose::CaptureFromClipFrame(*model, badIndexClip, 0.0).has_value(), "invalid: clip node index out of range");

            AnimationClip badNameClip = clip;
            badNameClip.Tracks[0].NodeName = "NotRoot";
            checks.Check(!ReferencePose::CaptureFromClipFrame(*model, badNameClip, 0.0).has_value(), "invalid: clip node name mismatch");

            auto incompatibleModel = MakeSimpleModel();
            incompatibleModel->RootNode.Children[0].Children[1].Name = "ArmRenamed";
            BuildNodeTable(*incompatibleModel);
            AnimationClip armClip; armClip.Name = "ArmClip"; armClip.Duration = 30.0; armClip.TicksPerSecond = 30.0;
            AnimationTrack armTrack; armTrack.NodeIndex = 4; armTrack.NodeName = "Arm"; armTrack.PositionKeys.push_back({0.0, glm::vec3(1,0,0)}); armClip.Tracks.push_back(armTrack);
            checks.Check(!ReferencePose::CaptureFromClipFrame(*incompatibleModel, armClip, 0.0).has_value(), "invalid: clip incompatible with renamed node");

            // Null node in NodeTable
            auto nullNodeModel = MakeSimpleModel();
            nullNodeModel->NodeTable[2] = nullptr;
            checks.Check(!ReferencePose::CaptureBindPose(*nullNodeModel).has_value(), "invalid: null NodeTable entry");
        }

        checks.Section("Test 7 - Provenance independence");
        {
            auto model = MakeSimpleModel();
            AnimationClip clip;
            clip.Name = "OriginalClipName";
            clip.Duration = 30.0;
            clip.TicksPerSecond = 30.0;
            AnimationTrack tr; tr.NodeIndex = 0; tr.NodeName = "Root"; tr.PositionKeys.push_back({0.0, glm::vec3(0,0,0)}); clip.Tracks.push_back(tr);

            auto bind = ReferencePose::CaptureBindPose(*model);
            auto frame = ReferencePose::CaptureFromClipFrame(*model, clip, 0.0);
            std::vector<glm::mat4> buf(model->NodeTable.size(), glm::mat4(1.0f));
            auto current = ReferencePose::CaptureFromCurrentPose(*model, buf);

            checks.Check(bind.has_value() && bind->GetSource() == ReferencePoseSource::BindPose, "provenance: bind source");
            checks.Check(frame.has_value() && frame->GetSource() == ReferencePoseSource::ClipFrame, "provenance: clip frame source");
            checks.Check(current.has_value() && current->GetSource() == ReferencePoseSource::CurrentPose, "provenance: current source");
            checks.Check(frame.has_value() && frame->GetClipName() == "OriginalClipName", "provenance: clip name captured");
            checks.Check(frame.has_value() && std::fabs(frame->GetCaptureTimeSeconds() - 0.0) < 1e-9, "provenance: clip time captured");

            // Mutate clip after capture - ReferencePose must keep metadata by value
            clip.Name = "MutatedClipName";
            clip.Tracks.clear();
            checks.Check(frame.has_value() && frame->GetClipName() == "OriginalClipName", "provenance: clip metadata independent after source mutation");
        }

        checks.Section("Integrity global - all three capture paths");
        {
            auto model = MakeSimpleModel();
            AnimationClip clip; clip.Name = "C"; clip.Duration = 30.0; clip.TicksPerSecond = 30.0;
            AnimationTrack tr; tr.NodeIndex = 1; tr.NodeName = "Pelvis"; tr.PositionKeys.push_back({0.0, glm::vec3(0,1,0)}); tr.PositionKeys.push_back({30.0, glm::vec3(0,2,0)}); clip.Tracks.push_back(tr);
            std::vector<glm::mat4> buf(model->NodeTable.size(), glm::mat4(1.0f));

            const ModelHashes beforeBind = ComputeHashes(*model);
            checks.Check(ReferencePose::CaptureBindPose(*model).has_value(), "integrity: bind capture");
            CheckHashesUnchanged(checks, beforeBind, *model, "integrity bind");

            const ModelHashes beforeClip = ComputeHashes(*model);
            checks.Check(ReferencePose::CaptureFromClipFrame(*model, clip, 0.5).has_value(), "integrity: clip capture");
            CheckHashesUnchanged(checks, beforeClip, *model, "integrity clip");

            const ModelHashes beforeCurrent = ComputeHashes(*model);
            checks.Check(ReferencePose::CaptureFromCurrentPose(*model, buf).has_value(), "integrity: current capture");
            CheckHashesUnchanged(checks, beforeCurrent, *model, "integrity current");
        }

        checks.Section("08-123 Test 1 - Manual rotation adjustment");
        {
            auto model = MakeSimpleModel();
            const ModelHashes before = ComputeHashes(*model);
            checks.Check(before.Ok, "08-123 t1: hashes before ok");
            auto poseOpt = ReferencePose::CaptureBindPose(*model);
            checks.Check(poseOpt.has_value(), "08-123 t1: capture ok");
            if (poseOpt.has_value())
            {
                ReferencePose pose = *poseOpt;
                const auto original = pose.GetOriginalNodeLocalTransforms();
                const std::size_t spineBoneIndex = 2; // Spine bone
                const std::size_t spineNodeIndex = model->SkeletonData->bones[spineBoneIndex].modelNodeIndex;
                const glm::mat4 beforeNode = pose.GetNodeLocalTransforms()[spineNodeIndex];

                glm::vec3 baseS(glm::length(glm::vec3(beforeNode[0])), glm::length(glm::vec3(beforeNode[1])), glm::length(glm::vec3(beforeNode[2])));
                glm::vec3 baseT(beforeNode[3]);

                const glm::quat newRot = glm::normalize(glm::angleAxis(glm::radians(45.0f), glm::vec3(0, 1, 0)));
                checks.Check(pose.SetBoneRotation(*model, spineBoneIndex, newRot), "08-123 t1: SetBoneRotation ok");

                const glm::mat4 afterNode = pose.GetNodeLocalTransforms()[spineNodeIndex];
                glm::vec3 afterS(glm::length(glm::vec3(afterNode[0])), glm::length(glm::vec3(afterNode[1])), glm::length(glm::vec3(afterNode[2])));
                glm::vec3 afterT(afterNode[3]);
                glm::mat3 afterRMat(glm::vec3(afterNode[0]) / afterS.x, glm::vec3(afterNode[1]) / afterS.y, glm::vec3(afterNode[2]) / afterS.z);
                glm::quat afterR = glm::normalize(glm::quat_cast(afterRMat));

                checks.Check(std::fabs(afterT.x - baseT.x) < 1e-4f && std::fabs(afterT.y - baseT.y) < 1e-4f && std::fabs(afterT.z - baseT.z) < 1e-4f, "08-123 t1: position preserved");
                checks.Check(std::fabs(afterS.x - baseS.x) < 1e-4f && std::fabs(afterS.y - baseS.y) < 1e-4f && std::fabs(afterS.z - baseS.z) < 1e-4f, "08-123 t1: scale preserved");
                checks.Check(std::fabs(glm::dot(afterR, newRot)) > 0.999f, "08-123 t1: rotation applied");

                bool onlyTargetChanged = true;
                for (std::size_t i = 0; i < pose.GetNodeLocalTransforms().size(); ++i)
                {
                    if (i == spineNodeIndex) continue;
                    if (!NearlyEqual(pose.GetNodeLocalTransforms()[i], original[i], 1e-5f))
                        onlyTargetChanged = false;
                }
                checks.Check(onlyTargetChanged, "08-123 t1: only target node changed");

                bool originalUnchanged = true;
                for (std::size_t i = 0; i < original.size(); ++i)
                    if (!NearlyEqual(pose.GetOriginalNodeLocalTransforms()[i], original[i], 1e-6f))
                        originalUnchanged = false;
                checks.Check(originalUnchanged, "08-123 t1: original state unchanged");
            }
            CheckHashesUnchanged(checks, before, *model, "08-123 t1");
        }

        checks.Section("08-123 Test 2 - Restore");
        {
            auto model = MakeSimpleModel();
            auto poseOpt = ReferencePose::CaptureBindPose(*model);
            checks.Check(poseOpt.has_value(), "08-123 t2: capture ok");
            if (poseOpt.has_value())
            {
                ReferencePose pose = *poseOpt;
                auto original = pose.GetOriginalNodeLocalTransforms();
                Fnv1a64 hBefore;
                HashU64(hBefore, static_cast<uint64_t>(original.size()));
                for (const auto& m : original) checks.Check(HashMat4(hBefore, m), "08-123 t2: hash original matrix");
                const uint64_t hashBefore = hBefore.Value;

                checks.Check(pose.SetBoneRotation(*model, 4, glm::angleAxis(glm::radians(30.0f), glm::vec3(1,0,0))), "08-123 t2: rotation set");
                bool changed = false;
                for (std::size_t i = 0; i < original.size(); ++i)
                    if (!NearlyEqual(pose.GetNodeLocalTransforms()[i], original[i], 1e-5f)) changed = true;
                checks.Check(changed, "08-123 t2: pose changed after rotation");

                pose.RestoreOriginalPose();
                bool restored = true;
                for (std::size_t i = 0; i < original.size(); ++i)
                    if (!NearlyEqual(pose.GetNodeLocalTransforms()[i], original[i], 1e-6f)) restored = false;
                checks.Check(restored, "08-123 t2: current equals original after restore");

                Fnv1a64 hAfter;
                HashU64(hAfter, static_cast<uint64_t>(pose.GetNodeLocalTransforms().size()));
                for (const auto& m : pose.GetNodeLocalTransforms()) checks.Check(HashMat4(hAfter, m), "08-123 t2: hash restored matrix");
                checks.Check(hashBefore == hAfter.Value, "08-123 t2: hash before == after restore");
            }
        }

        checks.Section("08-123 Test 3 - Multiple adjustments");
        {
            auto model = MakeSimpleModel();
            auto poseOpt = ReferencePose::CaptureBindPose(*model);
            checks.Check(poseOpt.has_value(), "08-123 t3: capture ok");
            if (poseOpt.has_value())
            {
                ReferencePose pose = *poseOpt;
                const auto original = pose.GetOriginalNodeLocalTransforms();

                checks.Check(pose.SetBoneRotation(*model, 1, glm::angleAxis(glm::radians(20.0f), glm::vec3(0,0,1))), "08-123 t3: set bone 1");
                checks.Check(pose.SetBoneRotation(*model, 2, glm::angleAxis(glm::radians(-35.0f), glm::vec3(1,0,0))), "08-123 t3: set bone 2");
                checks.Check(pose.SetBoneRotation(*model, 4, glm::angleAxis(glm::radians(15.0f), glm::vec3(0,1,0))), "08-123 t3: set bone 4");
                checks.Check(pose.SetBoneRotation(*model, 2, glm::angleAxis(glm::radians(60.0f), glm::vec3(0,1,0))), "08-123 t3: set bone 2 again");

                pose.RestoreOriginalPose();
                bool allRestored = true;
                for (std::size_t i = 0; i < original.size(); ++i)
                    if (!NearlyEqual(pose.GetNodeLocalTransforms()[i], original[i], 1e-6f)) allRestored = false;
                checks.Check(allRestored, "08-123 t3: entire pose restored after multiple adjustments");
            }
        }

        checks.Section("08-123 Test 4 - Model integrity");
        {
            auto model = MakeSimpleModel();
            Fnv1a64 hn0, hr0, hbl0, hs0, hbb0;
            checks.Check(HashNodeTable(hn0, *model), "08-123 t4: hash node table before");
            checks.Check(HashRootNodeHierarchy(hr0, *model), "08-123 t4: hash root hierarchy before");
            checks.Check(HashBoneLocalBindTransforms(hbl0, *model), "08-123 t4: hash bone localBindTransform before");
            checks.Check(HashSkeletonStructural(hs0, *model), "08-123 t4: hash skeleton structural before");
            checks.Check(HashBoneBindings(hbb0, *model), "08-123 t4: hash bindings before");

            auto poseOpt = ReferencePose::CaptureBindPose(*model);
            checks.Check(poseOpt.has_value(), "08-123 t4: capture ok");
            if (poseOpt.has_value())
            {
                ReferencePose pose = *poseOpt;
                checks.Check(pose.SetBoneRotation(*model, 2, glm::angleAxis(glm::radians(25.0f), glm::vec3(0,0,1))), "08-123 t4: adjust");
                checks.Check(pose.SetBoneRotation(*model, 4, glm::angleAxis(glm::radians(-10.0f), glm::vec3(1,0,0))), "08-123 t4: adjust 2");
                pose.RestoreOriginalPose();
            }

            Fnv1a64 hn1, hr1, hbl1, hs1, hbb1;
            checks.Check(HashNodeTable(hn1, *model), "08-123 t4: hash node table after");
            checks.Check(HashRootNodeHierarchy(hr1, *model), "08-123 t4: hash root hierarchy after");
            checks.Check(HashBoneLocalBindTransforms(hbl1, *model), "08-123 t4: hash bone localBindTransform after");
            checks.Check(HashSkeletonStructural(hs1, *model), "08-123 t4: hash skeleton structural after");
            checks.Check(HashBoneBindings(hbb1, *model), "08-123 t4: hash bindings after");

            checks.Check(hn0.Value == hn1.Value, "08-123 t4: NodeTable hash unchanged");
            checks.Check(hr0.Value == hr1.Value, "08-123 t4: RootNode hierarchy hash unchanged");
            checks.Check(hbl0.Value == hbl1.Value, "08-123 t4: Bone localBindTransform hash unchanged");
            checks.Check(hs0.Value == hs1.Value, "08-123 t4: Skeleton structural hash unchanged");
            checks.Check(hbb0.Value == hbb1.Value, "08-123 t4: BoneBinding inverseBindMatrix hash unchanged");
        }

        checks.Section("08-123 Test 5 - Invalid inputs");
        {
            auto model = MakeSimpleModel();
            auto poseOpt = ReferencePose::CaptureBindPose(*model);
            checks.Check(poseOpt.has_value(), "08-123 t5: capture ok");
            if (poseOpt.has_value())
            {
                ReferencePose pose = *poseOpt;
                const auto snapshot = pose.GetNodeLocalTransforms();

                ReferencePose invalidPose; // default invalid
                checks.Check(!invalidPose.SetBoneRotation(*model, 0, glm::quat(1,0,0,0)), "08-123 t5: invalid pose");

                auto incompatible = MakeSimpleModel();
                incompatible->RootNode.Children[0].Children[1].Name = "ArmRenamed";
                BuildNodeTable(*incompatible);
                checks.Check(!pose.SetBoneRotation(*incompatible, 0, glm::quat(1,0,0,0)), "08-123 t5: incompatible model");

                checks.Check(!pose.SetBoneRotation(*model, 999, glm::quat(1,0,0,0)), "08-123 t5: bone index out of range");

                auto badNodeModel = MakeSimpleModel();
                badNodeModel->SkeletonData->bones[2].modelNodeIndex = 9999;
                checks.Check(!pose.SetBoneRotation(*badNodeModel, 2, glm::quat(1,0,0,0)), "08-123 t5: invalid modelNodeIndex");

                checks.Check(!pose.SetBoneRotation(*model, 2, glm::quat(std::numeric_limits<float>::quiet_NaN(), 0,0,0)), "08-123 t5: NaN quat");
                checks.Check(!pose.SetBoneRotation(*model, 2, glm::quat(std::numeric_limits<float>::infinity(), 0,0,0)), "08-123 t5: Inf quat");
                checks.Check(!pose.SetBoneRotation(*model, 2, glm::quat(0,0,0,0)), "08-123 t5: zero-length quat");

                // Non-TRS local matrix: make a shear matrix in current editable state by capturing a model whose NodeTable has shear?
                // Easier: construct a pose from current buffer containing shear and ensure SetBoneRotation fails.
                auto shearModel = MakeSimpleModel();
                std::vector<glm::mat4> shearBuf(shearModel->NodeTable.size(), glm::mat4(1.0f));
                for (size_t i=0;i<shearBuf.size();++i) shearBuf[i]=shearModel->NodeTable[i]->LocalTransform;
                shearBuf[2] = glm::mat4(1.0f);
                shearBuf[2][0][1] = 0.5f; // shear
                // CaptureFromCurrentPose accepts any finite matrix; SetBoneRotation should reject non-TRS
                auto shearPoseOpt = ReferencePose::CaptureFromCurrentPose(*shearModel, shearBuf);
                checks.Check(shearPoseOpt.has_value(), "08-123 t5: shear buffer captured as current pose");
                if (shearPoseOpt.has_value())
                {
                    ReferencePose shearPose = *shearPoseOpt;
                    auto shearSnap = shearPose.GetNodeLocalTransforms();
                    checks.Check(!shearPose.SetBoneRotation(*shearModel, 2, glm::quat(1,0,0,0)), "08-123 t5: non-TRS matrix rejected");
                    bool unchanged = true;
                    for (size_t i=0;i<shearSnap.size();++i) if (!NearlyEqual(shearPose.GetNodeLocalTransforms()[i], shearSnap[i], 1e-6f)) unchanged=false;
                    checks.Check(unchanged, "08-123 t5: non-TRS rejection keeps state unchanged");
                }

                bool unchanged = true;
                for (size_t i=0;i<snapshot.size();++i) if (!NearlyEqual(pose.GetNodeLocalTransforms()[i], snapshot[i], 1e-6f)) unchanged=false;
                checks.Check(unchanged, "08-123 t5: invalid operations did not modify editable state");
            }
        }

        checks.Section("08-123 Test 6 - Independence");
        {
            auto model = MakeSimpleModel();
            auto poseOpt = ReferencePose::CaptureBindPose(*model);
            checks.Check(poseOpt.has_value(), "08-123 t6: capture ok");
            if (poseOpt.has_value())
            {
                ReferencePose pose = *poseOpt;
                const std::size_t boneIndex = 4; // Arm
                const glm::quat rot = glm::angleAxis(glm::radians(33.0f), glm::vec3(0,0,1));
                checks.Check(pose.SetBoneRotation(*model, boneIndex, rot), "08-123 t6: adjust ok");
                const auto modified = pose.GetNodeLocalTransforms();

                MutateModelTransforms(*model);
                // destroy original source by resetting shared_ptr contents - pose should be independent
                auto originalSnapshot = pose.GetOriginalNodeLocalTransforms();
                bool stillModified = true;
                for (size_t i=0;i<modified.size();++i) if (!NearlyEqual(pose.GetNodeLocalTransforms()[i], modified[i], 1e-6f)) stillModified=false;
                checks.Check(stillModified, "08-123 t6: current pose independent after model mutation");

                pose.RestoreOriginalPose();
                bool restored = true;
                for (size_t i=0;i<originalSnapshot.size();++i) if (!NearlyEqual(pose.GetNodeLocalTransforms()[i], originalSnapshot[i], 1e-6f)) restored=false;
                checks.Check(restored, "08-123 t6: restore independent after model mutation");
            }
        }

        checks.Section("08-123 Roadmap criterion - Arm adjust and restore");
        {
            auto model = MakeSimpleModel();
            // 9. Model/Skeleton/NodeTable/RootNode/Bindings hashes before
            Fnv1a64 hn0, hr0, hbl0, hs0, hbb0;
            checks.Check(HashNodeTable(hn0, *model), "roadmap: hash NodeTable before");
            checks.Check(HashRootNodeHierarchy(hr0, *model), "roadmap: hash RootNode hierarchy before");
            checks.Check(HashBoneLocalBindTransforms(hbl0, *model), "roadmap: hash Bone::localBindTransform before");
            checks.Check(HashSkeletonStructural(hs0, *model), "roadmap: hash Skeleton structural before");
            checks.Check(HashBoneBindings(hbb0, *model), "roadmap: hash BoneBinding inverseBindMatrix before");

            // 1. Capture ReferencePose
            auto poseOpt = ReferencePose::CaptureBindPose(*model);
            checks.Check(poseOpt.has_value(), "roadmap: capture ReferencePose ok");
            if (poseOpt.has_value())
            {
                ReferencePose pose = *poseOpt;
                const auto original = pose.GetOriginalNodeLocalTransforms();

                // 2. Hash of original pose
                Fnv1a64 hPose0;
                HashU64(hPose0, static_cast<uint64_t>(original.size()));
                for (const auto& m : original) checks.Check(HashMat4(hPose0, m), "roadmap: hash original pose matrix");
                const uint64_t originalPoseHash = hPose0.Value;

                const std::size_t armBoneIndex = 4; // MakeSimpleModel: Arm
                checks.Check(model->SkeletonData && armBoneIndex < model->SkeletonData->bones.size(), "roadmap: Arm bone exists");
                const std::size_t armNodeIndex = model->SkeletonData->bones[armBoneIndex].modelNodeIndex;
                checks.Check(armNodeIndex < pose.GetNodeLocalTransforms().size(), "roadmap: Arm node index valid");
                checks.Check(model->NodeTable[armNodeIndex] && model->NodeTable[armNodeIndex]->Name == "Arm", "roadmap: Arm node is Arm");

                const glm::mat4 beforeNode = pose.GetNodeLocalTransforms()[armNodeIndex];
                const glm::vec3 beforeT(beforeNode[3]);
                const glm::vec3 beforeS(glm::length(glm::vec3(beforeNode[0])), glm::length(glm::vec3(beforeNode[1])), glm::length(glm::vec3(beforeNode[2])));

                // 3. Modify local absolute rotation of Arm
                const glm::quat armRot = glm::normalize(glm::angleAxis(glm::radians(45.0f), glm::vec3(0, 0, 1)));
                checks.Check(pose.SetBoneRotation(*model, armBoneIndex, armRot), "roadmap: SetBoneRotation Arm ok");

                // 4. Confirm corresponding node transform changed
                const glm::mat4 afterNode = pose.GetNodeLocalTransforms()[armNodeIndex];
                checks.Check(!NearlyEqual(afterNode, beforeNode, 1e-5f), "roadmap: Arm node transform changed");

                // 5. Confirm position and scale preserved
                const glm::vec3 afterT(afterNode[3]);
                const glm::vec3 afterS(glm::length(glm::vec3(afterNode[0])), glm::length(glm::vec3(afterNode[1])), glm::length(glm::vec3(afterNode[2])));
                checks.Check(std::fabs(afterT.x - beforeT.x) < 1e-4f && std::fabs(afterT.y - beforeT.y) < 1e-4f && std::fabs(afterT.z - beforeT.z) < 1e-4f, "roadmap: Arm position preserved");
                checks.Check(std::fabs(afterS.x - beforeS.x) < 1e-4f && std::fabs(afterS.y - beforeS.y) < 1e-4f && std::fabs(afterS.z - beforeS.z) < 1e-4f, "roadmap: Arm scale preserved");

                // 6. Original state of ReferencePose remains intact
                bool originalIntact = true;
                for (std::size_t i = 0; i < original.size(); ++i)
                    if (!NearlyEqual(pose.GetOriginalNodeLocalTransforms()[i], original[i], 1e-6f))
                        originalIntact = false;
                checks.Check(originalIntact, "roadmap: ReferencePose original state intact");

                // 7. Restore
                pose.RestoreOriginalPose();

                // 8. Current state returns exactly to original capture (comparison + hash)
                bool restoredExact = true;
                for (std::size_t i = 0; i < original.size(); ++i)
                    if (!NearlyEqual(pose.GetNodeLocalTransforms()[i], original[i], 1e-6f))
                        restoredExact = false;
                checks.Check(restoredExact, "roadmap: current pose exactly restored by comparison");

                Fnv1a64 hPose1;
                HashU64(hPose1, static_cast<uint64_t>(pose.GetNodeLocalTransforms().size()));
                for (const auto& m : pose.GetNodeLocalTransforms()) checks.Check(HashMat4(hPose1, m), "roadmap: hash restored pose matrix");
                checks.Check(originalPoseHash == hPose1.Value, "roadmap: original pose hash == restored pose hash");

                // 9. Model/Skeleton/NodeTable/RootNode/Bindings hashes unchanged
                Fnv1a64 hn1, hr1, hbl1, hs1, hbb1;
                checks.Check(HashNodeTable(hn1, *model), "roadmap: hash NodeTable after");
                checks.Check(HashRootNodeHierarchy(hr1, *model), "roadmap: hash RootNode hierarchy after");
                checks.Check(HashBoneLocalBindTransforms(hbl1, *model), "roadmap: hash Bone::localBindTransform after");
                checks.Check(HashSkeletonStructural(hs1, *model), "roadmap: hash Skeleton structural after");
                checks.Check(HashBoneBindings(hbb1, *model), "roadmap: hash BoneBinding inverseBindMatrix after");
                checks.Check(hn0.Value == hn1.Value, "roadmap: NodeTable hash identical");
                checks.Check(hr0.Value == hr1.Value, "roadmap: RootNode hierarchy hash identical");
                checks.Check(hbl0.Value == hbl1.Value, "roadmap: Bone::localBindTransform hash identical");
                checks.Check(hs0.Value == hs1.Value, "roadmap: Skeleton structural hash identical");
                checks.Check(hbb0.Value == hbb1.Value, "roadmap: BoneBinding inverseBindMatrix hash identical");
            }
        }
    }
    catch (const std::exception& ex)
    {
        checks.Check(false, std::string("unexpected exception: ") + ex.what());
    }

    std::cout << "reference_pose_test: " << (checks.Failures == 0 ? "PASS" : "FAIL")
              << " checks=" << checks.Checks << " failures=" << checks.Failures << "\n";
    return checks.Failures == 0 ? 0 : 1;
}