#pragma once

#include "Assets/Import/ModelImporter.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

struct BoneInspectorNodeInfo
{
    std::size_t NodeIndex = KomaEngine::kInvalidModelNodeIndex;
    std::string NodeName;
    std::size_t Depth = 0;
    std::size_t ParentNodeIndex = KomaEngine::kInvalidModelNodeIndex;
    std::vector<std::size_t> ChildNodeIndices;
    bool IsBone = false;
    std::size_t BoneIndex = KomaEngine::kInvalidModelNodeIndex;
    int ParentBoneIndex = -1;
    glm::mat4 LocalTransform{1.0f};
    glm::mat4 GlobalTransform{1.0f};
    glm::mat4 BindLocalTransform{1.0f};
    bool HasLocalTransform = false;
    bool HasGlobalTransform = false;
    bool HasBindLocalTransform = false;
    bool BindLocalMatchesNodeLocal = false;
};

struct BoneInspectorBindingInfo
{
    std::size_t MeshIndex = 0;
    std::size_t SkeletonBoneIndex = KomaEngine::kInvalidModelNodeIndex;
    std::size_t BindingIndexInMesh = 0;
    glm::mat4 InverseBindMatrix{1.0f};
    bool HasInverseBindMatrix = false;
};

enum class BoneInspectorBindingQueryStatus
{
    Valid,
    InvalidMeshIndex,
    InvalidBoneIndex
};

struct BoneInspectorBindingQueryResult
{
    BoneInspectorBindingQueryStatus Status = BoneInspectorBindingQueryStatus::Valid;
    std::vector<BoneInspectorBindingInfo> Bindings;

    bool IsValidQuery() const { return Status == BoneInspectorBindingQueryStatus::Valid; }
    bool HasBindings() const { return !Bindings.empty(); }
};

struct BoneInspectorSelectedBoneAxes
{
    glm::vec3 Origin{0.0f};
    glm::vec3 XAxis{1.0f, 0.0f, 0.0f};
    glm::vec3 YAxis{0.0f, 1.0f, 0.0f};
    glm::vec3 ZAxis{0.0f, 0.0f, 1.0f};
    float Length = 0.0f;
    bool Valid = false;
};

enum class BoneInspectorSkinWeightQueryStatus
{
    Valid,
    InvalidMeshIndex,
    InvalidBoneIndex,
    InvalidVertexIndex
};

struct BoneInspectorSkinBoneInfluence
{
    std::size_t VertexIndex = 0;
    std::size_t SkeletonBoneIndex = KomaEngine::kInvalidModelNodeIndex;
    float Weight = 0.0f;
};

struct BoneInspectorSkinVertexInfluence
{
    std::size_t SkeletonBoneIndex = KomaEngine::kInvalidModelNodeIndex;
    std::string BoneName;
    float Weight = 0.0f;
};

struct BoneInspectorSkinWeightStats
{
    std::size_t TotalVertices = 0;
    std::size_t VerticesWithInfluences = 0;
    std::size_t VerticesWithoutInfluences = 0;
    std::size_t TotalInfluences = 0;
    std::size_t MaxInfluencesPerVertex = 0;
};

struct BoneInspectorSkinBoneQueryResult
{
    BoneInspectorSkinWeightQueryStatus Status = BoneInspectorSkinWeightQueryStatus::Valid;
    std::vector<BoneInspectorSkinBoneInfluence> Influences;

    bool IsValidQuery() const { return Status == BoneInspectorSkinWeightQueryStatus::Valid; }
    bool HasResults() const { return !Influences.empty(); }
};

struct BoneInspectorSkinVertexQueryResult
{
    BoneInspectorSkinWeightQueryStatus Status = BoneInspectorSkinWeightQueryStatus::Valid;
    std::vector<BoneInspectorSkinVertexInfluence> Influences;

    bool IsValidQuery() const { return Status == BoneInspectorSkinWeightQueryStatus::Valid; }
    bool HasResults() const { return !Influences.empty(); }
};

struct BoneInspectorSkinStatsQueryResult
{
    BoneInspectorSkinWeightQueryStatus Status = BoneInspectorSkinWeightQueryStatus::Valid;
    BoneInspectorSkinWeightStats Stats;

    bool IsValidQuery() const { return Status == BoneInspectorSkinWeightQueryStatus::Valid; }
};

struct BoneInspectorChildConnection
{
    std::size_t ChildBoneIndex = KomaEngine::kInvalidModelNodeIndex;
    glm::vec3 From{0.0f};
    glm::vec3 To{0.0f};
};

struct BoneInspectorBoneInfo
{
    std::size_t BoneIndex = 0;
    std::string Name;
    std::size_t NodeIndex = KomaEngine::kInvalidModelNodeIndex;
    int ParentBoneIndex = -1;
    std::string ParentBoneName;
    std::size_t ImmediateParentNodeIndex = KomaEngine::kInvalidModelNodeIndex;
    int ImmediateParentBoneIndex = -1;
    std::vector<std::size_t> ChildBoneIndices;
    std::vector<std::string> ChildBoneNames;
    glm::mat4 LocalTransform{1.0f};
    glm::mat4 GlobalTransform{1.0f};
    glm::vec3 GlobalPosition{0.0f};
    glm::quat GlobalRotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 GlobalScale{1.0f};
    bool HasValidNodeIndex = false;
    bool HasValidParentIndex = false;
    bool HasFiniteTransform = false;
};

struct BoneInspectorHierarchyDiagnostics
{
    bool RootNodeCountMatchesNodeTable = false;
    bool DfsOrderMatchesNodeTable = false;
    std::size_t DfsNodeCount = 0;
    std::size_t InvalidNodeTableEntryCount = 0;
    std::size_t AmbiguousBoneNodeIndexCount = 0;
    std::size_t InvalidBoneNodeIndexCount = 0;
    std::size_t InvalidParentBoneIndexCount = 0;
    std::size_t CircularBoneParentCount = 0;
    std::size_t InconsistentParentChildCount = 0;
    std::size_t InvalidNodeTransformCount = 0;
    std::size_t InvalidNodeRelationshipCount = 0;
    std::size_t InvalidBindTransformCount = 0;
    std::size_t InvalidBoneBindingCount = 0;
    std::size_t NonFiniteInverseBindCount = 0;
    std::vector<std::size_t> AmbiguousBoneNodeIndices;
    std::vector<std::size_t> InvalidBoneNodeIndices;
    std::vector<std::size_t> InvalidParentBoneIndices;
    std::vector<std::size_t> CircularBoneParentIndices;
    std::vector<std::size_t> InconsistentParentChildIndices;
    std::vector<std::size_t> InvalidNodeTransformIndices;
    std::vector<std::size_t> InvalidNodeRelationshipIndices;
    std::vector<std::size_t> InvalidBindTransformBoneIndices;
    std::vector<std::pair<std::size_t, std::size_t>> InvalidBoneBindingIndices;
    std::vector<std::pair<std::size_t, std::size_t>> NonFiniteInverseBindIndices;
};

struct BoneInspectorResult
{
    bool IsValid() const
    {
        return !HasErrors();
    }

    bool HasErrors() const
    {
        return !Diagnostics.RootNodeCountMatchesNodeTable ||
               !Diagnostics.DfsOrderMatchesNodeTable ||
               Diagnostics.InvalidNodeTableEntryCount > 0 ||
                Diagnostics.AmbiguousBoneNodeIndexCount > 0 ||
                Diagnostics.InvalidBoneNodeIndexCount > 0 ||
                Diagnostics.InvalidParentBoneIndexCount > 0 ||
                Diagnostics.CircularBoneParentCount > 0 ||
                Diagnostics.InconsistentParentChildCount > 0 ||
                Diagnostics.InvalidNodeTransformCount > 0 ||
                Diagnostics.InvalidNodeRelationshipCount > 0 ||
                Diagnostics.InvalidBindTransformCount > 0 ||
                Diagnostics.InvalidBoneBindingCount > 0 ||
                Diagnostics.NonFiniteInverseBindCount > 0 ||

                InvalidNodeIndexCount > 0 ||
                InvalidParentIndexCount > 0 ||
                InvalidTransformCount > 0;
    }

    bool HasSkeleton = false;
    std::size_t BoneCount = 0;
    std::size_t NodeCount = 0;
    std::size_t IntermediateNodeCount = 0;
    std::size_t InvalidNodeIndexCount = 0;
    std::size_t InvalidParentIndexCount = 0;
    std::size_t InvalidTransformCount = 0;
    std::vector<glm::mat4> GlobalNodeMatrices;
    std::vector<BoneInspectorNodeInfo> Nodes;
    std::vector<BoneInspectorBoneInfo> Bones;
    std::vector<BoneInspectorBindingInfo> InverseBindBindings;
    BoneInspectorHierarchyDiagnostics Diagnostics;
};

class BoneInspector
{
public:
    BoneInspectorResult Inspect(const Model& model)
    {
        BoneInspectorResult result;
        m_Model = &model;
        m_MeshCount = model.Meshes.size();
        result.NodeCount = model.NodeTable.size();
        result.GlobalNodeMatrices.assign(model.NodeTable.size(), glm::mat4(1.0f));
        BuildNodeHierarchy(model, result.Nodes, result.GlobalNodeMatrices, result.Diagnostics);
        result.Diagnostics.DfsNodeCount = result.Nodes.size();
        result.IntermediateNodeCount = CountIntermediateNodes(result.Nodes);

        if (!model.SkeletonData)
        {
            m_Result = std::move(result);
            if (m_SelectedBoneIndex >= m_Result.Bones.size())
                m_SelectedBoneIndex = KomaEngine::kInvalidModelNodeIndex;
            return m_Result;
        }

        result.HasSkeleton = true;
        result.BoneCount = model.SkeletonData->bones.size();
        result.Bones.reserve(result.BoneCount);

        std::unordered_map<std::size_t, std::size_t> nodeToBone;
        std::unordered_map<std::size_t, std::size_t> boneToNode;
        std::unordered_set<std::size_t> ambiguousNodes;
        for (std::size_t bi = 0; bi < result.BoneCount; ++bi)
        {
            const KomaEngine::Bone& bone = model.SkeletonData->bones[bi];
            if (!IsValidNodeIndex(model, bone.modelNodeIndex) || bone.modelNodeIndex >= result.Nodes.size())
            {
                result.Diagnostics.InvalidBoneNodeIndexCount++;
                result.Diagnostics.InvalidBoneNodeIndices.push_back(bi);
                continue;
            }
            boneToNode[bi] = bone.modelNodeIndex;
            const auto it = nodeToBone.find(bone.modelNodeIndex);
            if (it != nodeToBone.end())
            {
                ambiguousNodes.insert(bone.modelNodeIndex);
            }
            else
            {
                nodeToBone[bone.modelNodeIndex] = bi;
                result.Nodes[bone.modelNodeIndex].IsBone = true;
                result.Nodes[bone.modelNodeIndex].BoneIndex = bi;
                result.Nodes[bone.modelNodeIndex].ParentBoneIndex = bone.parentBoneIndex;
                const BoneInspectorNodeInfo& nodeInfo = result.Nodes[bone.modelNodeIndex];
                if (IsFiniteMatrix(bone.localBindTransform))
                {
                    result.Nodes[bone.modelNodeIndex].BindLocalTransform = bone.localBindTransform;
                    result.Nodes[bone.modelNodeIndex].HasBindLocalTransform = true;
                    result.Nodes[bone.modelNodeIndex].BindLocalMatchesNodeLocal =
                        nodeInfo.HasLocalTransform &&
                        MatricesNearlyEqual(bone.localBindTransform, nodeInfo.LocalTransform);
                }
                else
                {
                    result.Diagnostics.InvalidBindTransformCount++;
                    result.Diagnostics.InvalidBindTransformBoneIndices.push_back(bi);
                }
            }

            if (bone.parentBoneIndex < 0)
                continue;
            const auto parentBi = static_cast<std::size_t>(bone.parentBoneIndex);
            if (parentBi >= result.BoneCount)
            {
                result.Diagnostics.InvalidParentBoneIndexCount++;
                result.Diagnostics.InvalidParentBoneIndices.push_back(bi);
                continue;
            }
            const auto parentNodeIt = boneToNode.find(parentBi);
            if (parentNodeIt == boneToNode.end() ||
                !IsAncestorNode(result.Nodes, bone.modelNodeIndex, parentNodeIt->second))
            {
                result.Diagnostics.InconsistentParentChildCount++;
                result.Diagnostics.InconsistentParentChildIndices.push_back(bi);
            }
            if (HasCircularBoneParent(*model.SkeletonData, bi))
            {
                result.Diagnostics.CircularBoneParentCount++;
                result.Diagnostics.CircularBoneParentIndices.push_back(bi);
            }
        }

        result.Diagnostics.AmbiguousBoneNodeIndices.assign(ambiguousNodes.begin(), ambiguousNodes.end());
        result.Diagnostics.AmbiguousBoneNodeIndexCount = ambiguousNodes.size();
        for (const std::size_t bi : result.Diagnostics.AmbiguousBoneNodeIndices)
        {
            result.Nodes[bi].IsBone = true;
            result.Nodes[bi].BoneIndex = KomaEngine::kInvalidModelNodeIndex;
            result.Nodes[bi].BindLocalTransform = glm::mat4(1.0f);
            result.Nodes[bi].HasBindLocalTransform = false;
            result.Nodes[bi].BindLocalMatchesNodeLocal = false;
        }

        for (std::size_t bi = 0; bi < result.BoneCount; ++bi)
        {
            const KomaEngine::Bone& bone = model.SkeletonData->bones[bi];
            BoneInspectorBoneInfo info;
            info.BoneIndex = bi;
            info.Name = bone.name;
            info.NodeIndex = bone.modelNodeIndex;
            info.ParentBoneIndex = bone.parentBoneIndex;
            info.HasValidNodeIndex = IsValidNodeIndex(model, bone.modelNodeIndex) && bone.modelNodeIndex < result.GlobalNodeMatrices.size();
            info.HasValidParentIndex = bone.parentBoneIndex < 0 || static_cast<std::size_t>(bone.parentBoneIndex) < result.BoneCount;
            if (info.HasValidParentIndex && bone.parentBoneIndex >= 0)
                info.ParentBoneName = model.SkeletonData->bones[static_cast<std::size_t>(bone.parentBoneIndex)].name;
            if (!info.HasValidParentIndex)
                result.InvalidParentIndexCount++;

            if (info.HasValidNodeIndex && bone.modelNodeIndex < result.Nodes.size())
            {
                const std::size_t parentNode = result.Nodes[bone.modelNodeIndex].ParentNodeIndex;
                if (parentNode < result.Nodes.size())
                {
                    info.ImmediateParentNodeIndex = parentNode;
                    const auto nodeBone = nodeToBone.find(parentNode);
                    if (nodeBone != nodeToBone.end() && !ambiguousNodes.count(parentNode))
                        info.ImmediateParentBoneIndex = static_cast<int>(nodeBone->second);
                }
                info.LocalTransform = model.NodeTable[bone.modelNodeIndex]->LocalTransform;
                info.GlobalTransform = result.GlobalNodeMatrices[bone.modelNodeIndex];
            }
            else
            {
                result.InvalidNodeIndexCount++;
                info.LocalTransform = bone.localBindTransform;
                info.GlobalTransform = glm::mat4(1.0f);
            }

            info.HasFiniteTransform = IsFiniteMatrix(info.LocalTransform) && IsFiniteMatrix(info.GlobalTransform);
            if (!info.HasFiniteTransform)
            {
                result.InvalidTransformCount++;
                info.LocalTransform = glm::mat4(1.0f);
                info.GlobalTransform = glm::mat4(1.0f);
            }

            const glm::vec3 columnX(info.GlobalTransform[0][0], info.GlobalTransform[0][1], info.GlobalTransform[0][2]);
            const glm::vec3 columnY(info.GlobalTransform[1][0], info.GlobalTransform[1][1], info.GlobalTransform[1][2]);
            const glm::vec3 columnZ(info.GlobalTransform[2][0], info.GlobalTransform[2][1], info.GlobalTransform[2][2]);
            const float scaleX = glm::length(columnX);
            const float scaleY = glm::length(columnY);
            const float scaleZ = glm::length(columnZ);
            if (scaleX > 1e-8f && scaleY > 1e-8f && scaleZ > 1e-8f)
            {
                const glm::mat3 basis(columnX / scaleX, columnY / scaleY, columnZ / scaleZ);
                info.GlobalScale = glm::vec3(scaleX, scaleY, scaleZ);
                info.GlobalRotation = glm::normalize(glm::quat(basis));
            }
            info.GlobalPosition = glm::vec3(info.GlobalTransform[3]);
            result.Bones.push_back(std::move(info));
        }

        for (std::size_t bi = 0; bi < result.Bones.size(); ++bi)
        {
            const int parent = result.Bones[bi].ParentBoneIndex;
            if (parent >= 0 && static_cast<std::size_t>(parent) < result.Bones.size())
            {
                result.Bones[static_cast<std::size_t>(parent)].ChildBoneIndices.push_back(bi);
                result.Bones[static_cast<std::size_t>(parent)].ChildBoneNames.push_back(result.Bones[bi].Name);
            }
        }

        for (std::size_t meshIndex = 0; meshIndex < model.Meshes.size(); ++meshIndex)
        {
            const ModelMesh& mesh = model.Meshes[meshIndex];
            for (std::size_t bindingIndex = 0; bindingIndex < mesh.BoneBindings.size(); ++bindingIndex)
            {
                const KomaEngine::BoneBinding& binding = mesh.BoneBindings[bindingIndex];
                if (binding.skeletonBoneIndex >= result.BoneCount)
                {
                    result.Diagnostics.InvalidBoneBindingCount++;
                    result.Diagnostics.InvalidBoneBindingIndices.emplace_back(meshIndex, binding.skeletonBoneIndex);
                    continue;
                }

                BoneInspectorBindingInfo info;
                info.MeshIndex = meshIndex;
                info.SkeletonBoneIndex = binding.skeletonBoneIndex;
                info.BindingIndexInMesh = bindingIndex;
                info.InverseBindMatrix = binding.inverseBindMatrix;
                info.HasInverseBindMatrix = IsFiniteMatrix(binding.inverseBindMatrix);
                if (!info.HasInverseBindMatrix)
                {
                    result.Diagnostics.NonFiniteInverseBindCount++;
                    result.Diagnostics.NonFiniteInverseBindIndices.emplace_back(meshIndex, binding.skeletonBoneIndex);
                }
                result.InverseBindBindings.push_back(std::move(info));
            }
        }

        result.IntermediateNodeCount = CountIntermediateNodes(result.Nodes);
        m_Result = std::move(result);
        if (m_SelectedBoneIndex >= m_Result.Bones.size())
            m_SelectedBoneIndex = KomaEngine::kInvalidModelNodeIndex;
        return m_Result;
    }

    bool SelectBone(std::size_t boneIndex)
    {
        if (boneIndex >= m_Result.Bones.size())
            return false;
        m_SelectedBoneIndex = boneIndex;
        return true;
    }

    bool SelectBoneByName(const std::string& name)
    {
        for (std::size_t bi = 0; bi < m_Result.Bones.size(); ++bi)
        {
            if (m_Result.Bones[bi].Name == name)
            {
                m_SelectedBoneIndex = bi;
                return true;
            }
        }
        return false;
    }

    bool CycleSelection(int direction)
    {
        if (m_Result.Bones.empty())
            return false;
        if (m_SelectedBoneIndex >= m_Result.Bones.size())
        {
            m_SelectedBoneIndex = direction < 0 ? m_Result.Bones.size() - 1 : 0;
            return true;
        }
        const long long current = static_cast<long long>(m_SelectedBoneIndex);
        const long long count = static_cast<long long>(m_Result.Bones.size());
        const long long next = (current + (direction < 0 ? -1 : 1) + count) % count;
        m_SelectedBoneIndex = static_cast<std::size_t>(next);
        return true;
    }

    void ClearSelection()
    {
        m_SelectedBoneIndex = KomaEngine::kInvalidModelNodeIndex;
    }

    const BoneInspectorBoneInfo* GetSelectedBone() const
    {
        return HasSelection() ? &m_Result.Bones[m_SelectedBoneIndex] : nullptr;
    }

    std::size_t GetSelectedBoneIndex() const { return m_SelectedBoneIndex; }

    bool HasSelection() const
    {
        return m_SelectedBoneIndex < m_Result.Bones.size();
    }

    const BoneInspectorResult& GetResult() const { return m_Result; }

    const std::vector<BoneInspectorNodeInfo>& GetNodes() const { return m_Result.Nodes; }

    std::size_t GetNodeCount() const { return m_Result.Nodes.size(); }

    const BoneInspectorNodeInfo* GetNode(std::size_t nodeIndex) const
    {
        return nodeIndex < m_Result.Nodes.size() ? &m_Result.Nodes[nodeIndex] : nullptr;
    }

    bool GetNode(std::size_t nodeIndex, BoneInspectorNodeInfo& out) const
    {
        const BoneInspectorNodeInfo* node = GetNode(nodeIndex);
        if (node == nullptr)
            return false;
        out = *node;
        return true;
    }

    BoneInspectorBindingQueryResult GetBindingsForMesh(std::size_t meshIndex) const
    {
        BoneInspectorBindingQueryResult result;
        if (meshIndex >= m_MeshCount)
        {
            result.Status = BoneInspectorBindingQueryStatus::InvalidMeshIndex;
            return result;
        }
        for (const BoneInspectorBindingInfo& binding : m_Result.InverseBindBindings)
            if (binding.MeshIndex == meshIndex)
                result.Bindings.push_back(binding);
        return result;
    }

    BoneInspectorBindingQueryResult GetBindingsForSkeletonBone(std::size_t skeletonBoneIndex) const
    {
        BoneInspectorBindingQueryResult result;
        if (!m_Result.HasSkeleton || skeletonBoneIndex >= m_Result.BoneCount)
        {
            result.Status = BoneInspectorBindingQueryStatus::InvalidBoneIndex;
            return result;
        }
        for (const BoneInspectorBindingInfo& binding : m_Result.InverseBindBindings)
            if (binding.SkeletonBoneIndex == skeletonBoneIndex)
                result.Bindings.push_back(binding);
        return result;
    }

    BoneInspectorBindingQueryResult GetBindingsForMeshAndBone(
        std::size_t meshIndex,
        std::size_t skeletonBoneIndex) const
    {
        BoneInspectorBindingQueryResult result;
        if (meshIndex >= m_MeshCount)
        {
            result.Status = BoneInspectorBindingQueryStatus::InvalidMeshIndex;
            return result;
        }
        if (!m_Result.HasSkeleton || skeletonBoneIndex >= m_Result.BoneCount)
        {
            result.Status = BoneInspectorBindingQueryStatus::InvalidBoneIndex;
            return result;
        }
        for (const BoneInspectorBindingInfo& binding : m_Result.InverseBindBindings)
            if (binding.MeshIndex == meshIndex && binding.SkeletonBoneIndex == skeletonBoneIndex)
                result.Bindings.push_back(binding);
        return result;
    }

    bool GetInverseBindMatrix(
        std::size_t meshIndex,
        std::size_t skeletonBoneIndex,
        glm::mat4& out) const
    {
        const BoneInspectorBindingQueryResult query = GetBindingsForMeshAndBone(meshIndex, skeletonBoneIndex);
        if (!query.IsValidQuery())
            return false;
        for (const BoneInspectorBindingInfo& binding : query.Bindings)
        {
            if (!binding.HasInverseBindMatrix)
                continue;
            out = binding.InverseBindMatrix;
            return true;
        }
        return false;
    }

    bool GetSelectedBoneAxes(BoneInspectorSelectedBoneAxes& out, float length = 0.06f) const
    {
        out = {};
        if (!std::isfinite(length) || length <= 0.0f)
            return false;

        const BoneInspectorBoneInfo* selected = GetSelectedBone();
        if (selected == nullptr || !selected->HasValidNodeIndex || !selected->HasFiniteTransform)
            return false;

        const glm::mat4& global = selected->GlobalTransform;
        if (!IsFiniteMatrix(global))
            return false;

        const glm::vec3 origin = glm::vec3(global[3]);
        if (!IsFiniteVec3(origin))
            return false;

        const glm::vec3 x = glm::vec3(global[0]);
        const glm::vec3 y = glm::vec3(global[1]);
        const glm::vec3 z = glm::vec3(global[2]);
        const float xLen = glm::length(x);
        const float yLen = glm::length(y);
        const float zLen = glm::length(z);
        if (!std::isfinite(xLen) || !std::isfinite(yLen) || !std::isfinite(zLen) ||
            xLen <= 1e-8f || yLen <= 1e-8f || zLen <= 1e-8f)
        {
            return false;
        }

        const glm::vec3 xDir = x / xLen;
        const glm::vec3 yDir = y / yLen;
        const glm::vec3 zDir = z / zLen;
        if (!IsFiniteVec3(xDir) || !IsFiniteVec3(yDir) || !IsFiniteVec3(zDir))
            return false;

        out.Origin = origin;
        out.XAxis = xDir;
        out.YAxis = yDir;
        out.ZAxis = zDir;
        out.Length = length;
        out.Valid = true;
        return true;
    }

    void GetSelectedBoneChildConnections(std::vector<BoneInspectorChildConnection>& out) const
    {
        out.clear();
        const BoneInspectorBoneInfo* selected = GetSelectedBone();
        if (selected == nullptr || !selected->HasValidNodeIndex || !selected->HasFiniteTransform)
            return;

        const glm::mat4& global = selected->GlobalTransform;
        if (!IsFiniteMatrix(global))
            return;

        const glm::vec3 from = glm::vec3(global[3]);
        if (!IsFiniteVec3(from))
            return;

        for (const std::size_t childIndex : selected->ChildBoneIndices)
        {
            if (childIndex >= m_Result.Bones.size())
                continue;

            const BoneInspectorBoneInfo& child = m_Result.Bones[childIndex];
            if (!child.HasValidNodeIndex || !child.HasFiniteTransform)
                continue;

            const glm::mat4& childGlobal = child.GlobalTransform;
            if (!IsFiniteMatrix(childGlobal))
                continue;

            const glm::vec3 to = glm::vec3(childGlobal[3]);
            if (!IsFiniteVec3(to))
                continue;

            const glm::vec3 delta = to - from;
            const float dist2 = glm::dot(delta, delta);
            if (!std::isfinite(dist2) || dist2 <= 1e-12f)
                continue;

            BoneInspectorChildConnection connection;
            connection.ChildBoneIndex = childIndex;
            connection.From = from;
            connection.To = to;
            out.push_back(connection);
        }
    }

    BoneInspectorSkinBoneQueryResult GetSkinInfluencesForBone(
        std::size_t meshIndex,
        std::size_t skeletonBoneIndex) const
    {
        BoneInspectorSkinBoneQueryResult result;
        if (!HasValidMeshIndex(meshIndex))
        {
            result.Status = BoneInspectorSkinWeightQueryStatus::InvalidMeshIndex;
            return result;
        }
        if (!HasValidSkeletonBoneIndex(skeletonBoneIndex))
        {
            result.Status = BoneInspectorSkinWeightQueryStatus::InvalidBoneIndex;
            return result;
        }

        const ModelMesh& mesh = m_Model->Meshes[meshIndex];
        const std::size_t vertexCount = GetMeshVertexCount(mesh);
        const std::size_t skinCount = mesh.SkinWeights.size();
        const std::size_t count = std::min(vertexCount, skinCount);
        for (std::size_t vertexIndex = 0; vertexIndex < count; ++vertexIndex)
        {
            const auto& influences = mesh.SkinWeights[vertexIndex];
            for (const KomaEngine::SkinVertexInfluence& influence : influences)
            {
                if (influence.boneIndex != skeletonBoneIndex)
                    continue;
                if (!IsValidSkinWeight(influence.weight))
                    continue;
                if (!HasValidSkeletonBoneIndex(influence.boneIndex))
                    continue;
                BoneInspectorSkinBoneInfluence out;
                out.VertexIndex = vertexIndex;
                out.SkeletonBoneIndex = influence.boneIndex;
                out.Weight = influence.weight;
                result.Influences.push_back(out);
            }
        }
        return result;
    }

    BoneInspectorSkinVertexQueryResult GetSkinInfluencesForVertex(
        std::size_t meshIndex,
        std::size_t vertexIndex) const
    {
        BoneInspectorSkinVertexQueryResult result;
        if (!HasValidMeshIndex(meshIndex))
        {
            result.Status = BoneInspectorSkinWeightQueryStatus::InvalidMeshIndex;
            return result;
        }

        const ModelMesh& mesh = m_Model->Meshes[meshIndex];
        const std::size_t vertexCount = GetMeshVertexCount(mesh);
        if (vertexIndex >= vertexCount)
        {
            result.Status = BoneInspectorSkinWeightQueryStatus::InvalidVertexIndex;
            return result;
        }
        if (vertexIndex >= mesh.SkinWeights.size())
        {
            // Valid vertex, but no skin weight entry available.
            return result;
        }

        const auto& influences = mesh.SkinWeights[vertexIndex];
        for (const KomaEngine::SkinVertexInfluence& influence : influences)
        {
            if (!IsValidSkinWeight(influence.weight))
                continue;
            if (!HasValidSkeletonBoneIndex(influence.boneIndex))
                continue;
            BoneInspectorSkinVertexInfluence out;
            out.SkeletonBoneIndex = influence.boneIndex;
            out.Weight = influence.weight;
            out.BoneName = ResolveBoneName(influence.boneIndex);
            result.Influences.push_back(out);
        }
        return result;
    }

    BoneInspectorSkinStatsQueryResult GetSkinWeightStats(std::size_t meshIndex) const
    {
        BoneInspectorSkinStatsQueryResult result;
        if (!HasValidMeshIndex(meshIndex))
        {
            result.Status = BoneInspectorSkinWeightQueryStatus::InvalidMeshIndex;
            return result;
        }

        const ModelMesh& mesh = m_Model->Meshes[meshIndex];
        const std::size_t vertexCount = GetMeshVertexCount(mesh);
        const std::size_t skinCount = mesh.SkinWeights.size();
        const std::size_t count = std::min(vertexCount, skinCount);

        result.Stats.TotalVertices = vertexCount;
        for (std::size_t vertexIndex = 0; vertexIndex < count; ++vertexIndex)
        {
            std::size_t validInfluenceCount = 0;
            for (const KomaEngine::SkinVertexInfluence& influence : mesh.SkinWeights[vertexIndex])
            {
                if (!IsValidSkinWeight(influence.weight))
                    continue;
                if (!HasValidSkeletonBoneIndex(influence.boneIndex))
                    continue;
                ++validInfluenceCount;
            }
            if (validInfluenceCount > 0)
            {
                ++result.Stats.VerticesWithInfluences;
                result.Stats.TotalInfluences += validInfluenceCount;
                result.Stats.MaxInfluencesPerVertex = std::max(
                    result.Stats.MaxInfluencesPerVertex, validInfluenceCount);
            }
        }

        // Vertices outside SkinWeights range, or with no valid influences, count as without influences.
        result.Stats.VerticesWithoutInfluences =
            result.Stats.TotalVertices >= result.Stats.VerticesWithInfluences
                ? result.Stats.TotalVertices - result.Stats.VerticesWithInfluences
                : 0;
        return result;
    }

private:
    static bool IsFiniteMatrix(const glm::mat4& value)
    {
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                if (!std::isfinite(value[c][r])) return false;
        return true;
    }

    static bool IsFiniteVec3(const glm::vec3& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    }

    static bool IsValidSkinWeight(float weight)
    {
        return std::isfinite(weight) && weight > 0.0f;
    }

    bool HasValidMeshIndex(std::size_t meshIndex) const
    {
        return m_Model != nullptr && meshIndex < m_Model->Meshes.size();
    }

    bool HasValidSkeletonBoneIndex(std::size_t skeletonBoneIndex) const
    {
        return m_Model != nullptr &&
               m_Model->SkeletonData &&
               skeletonBoneIndex < m_Model->SkeletonData->bones.size();
    }

    std::size_t GetMeshVertexCount(const ModelMesh& mesh) const
    {
        if (!mesh.SkinWeights.empty())
            return mesh.SkinWeights.size();
        if (mesh.Mesh)
            return mesh.Mesh->GetPositions().size();
        return 0;
    }

    std::string ResolveBoneName(std::size_t skeletonBoneIndex) const
    {
        if (!HasValidSkeletonBoneIndex(skeletonBoneIndex))
            return {};
        return m_Model->SkeletonData->bones[skeletonBoneIndex].name;
    }

    static bool MatricesNearlyEqual(const glm::mat4& a, const glm::mat4& b, float eps = 1e-5f)
    {
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                if (std::fabs(a[c][r] - b[c][r]) > eps) return false;
        return true;
    }

    static std::size_t CountIntermediateNodes(const std::vector<BoneInspectorNodeInfo>& nodes)
    {
        std::size_t count = 0;
        for (const BoneInspectorNodeInfo& node : nodes)
            if (!node.IsBone) count++;
        return count;
    }

    static bool IsAncestorNode(
        const std::vector<BoneInspectorNodeInfo>& nodes,
        std::size_t nodeIndex,
        std::size_t ancestorIndex
    )
    {
        if (ancestorIndex == KomaEngine::kInvalidModelNodeIndex || ancestorIndex >= nodes.size())
            return false;
        std::size_t current = nodeIndex;
        std::size_t guard = 0;
        while (current < nodes.size() && guard++ <= nodes.size())
        {
            current = nodes[current].ParentNodeIndex;
            if (current == ancestorIndex)
                return true;
            if (current == KomaEngine::kInvalidModelNodeIndex)
                break;
        }
        return false;
    }

    static bool HasCircularBoneParent(const KomaEngine::Skeleton& skeleton, std::size_t boneIndex)
    {
        std::unordered_set<std::size_t> visited;
        std::size_t current = boneIndex;
        while (current < skeleton.bones.size() && visited.insert(current).second)
        {
            const int parent = skeleton.bones[current].parentBoneIndex;
            if (parent < 0)
                return false;
            current = static_cast<std::size_t>(parent);
            if (current >= skeleton.bones.size())
                return false;
        }
        return true;
    }

    static bool IsValidNodeIndex(const Model& model, std::size_t index)
    {
        return index != KomaEngine::kInvalidModelNodeIndex &&
               index < model.NodeTable.size() &&
               model.NodeTable[index] != nullptr;
    }

    static void BuildNodeHierarchy(
        const Model& model,
        std::vector<BoneInspectorNodeInfo>& nodes,
        std::vector<glm::mat4>& globalMatrices,
        BoneInspectorHierarchyDiagnostics& diagnostics
    )
    {
        nodes.clear();
        nodes.reserve(model.NodeTable.size());
        bool orderMatches = model.NodeTable.size() == CountModelNodes(model.RootNode);

        std::function<std::size_t(const ModelNode&, std::size_t, std::size_t, const glm::mat4&)> visit =
            [&](const ModelNode& node, std::size_t depth, std::size_t parentIndex, const glm::mat4& parentGlobal) -> std::size_t {
                const std::size_t current = nodes.size();
                BoneInspectorNodeInfo info;
                info.NodeIndex = current;
                info.NodeName = node.Name;
                info.Depth = depth;
                info.ParentNodeIndex = parentIndex;
                info.LocalTransform = node.LocalTransform;
                info.HasLocalTransform = IsFiniteMatrix(node.LocalTransform);

                const glm::mat4 global = parentGlobal * node.LocalTransform;
                info.GlobalTransform = global;
                info.HasGlobalTransform = IsFiniteMatrix(global);
                if (!info.HasLocalTransform || !info.HasGlobalTransform)
                {
                    diagnostics.InvalidNodeTransformCount++;
                    diagnostics.InvalidNodeTransformIndices.push_back(current);
                    info.LocalTransform = glm::mat4(1.0f);
                    info.GlobalTransform = glm::mat4(1.0f);
                }
                nodes.push_back(info);

                if (current < globalMatrices.size())
                    globalMatrices[current] = global;
                if (current >= model.NodeTable.size())
                {
                    orderMatches = false;
                }
                else if (model.NodeTable[current] == nullptr)
                {
                    diagnostics.InvalidNodeTableEntryCount++;
                    orderMatches = false;
                }
                else if (model.NodeTable[current]->Name != node.Name ||
                         !MatricesNearlyEqual(model.NodeTable[current]->LocalTransform, node.LocalTransform))
                {
                    orderMatches = false;
                }

                for (const ModelNode& child : node.Children)
                {
                    const std::size_t childIndex = visit(child, depth + 1, current, global);
                    if (current < nodes.size())
                        nodes[current].ChildNodeIndices.push_back(childIndex);
                }
                return current;
            };

        visit(model.RootNode, 0, KomaEngine::kInvalidModelNodeIndex, glm::mat4(1.0f));
        for (std::size_t i = 0; i < nodes.size(); ++i)
        {
            const std::size_t parent = nodes[i].ParentNodeIndex;
            if (parent == KomaEngine::kInvalidModelNodeIndex)
                continue;
            if (parent >= nodes.size() ||
                std::find(nodes[parent].ChildNodeIndices.begin(),
                          nodes[parent].ChildNodeIndices.end(), i) == nodes[parent].ChildNodeIndices.end())
            {
                diagnostics.InvalidNodeRelationshipCount++;
                diagnostics.InvalidNodeRelationshipIndices.push_back(i);
            }
        }
        diagnostics.DfsOrderMatchesNodeTable = orderMatches;
        diagnostics.RootNodeCountMatchesNodeTable = model.NodeTable.size() == nodes.size();
    }

    static std::size_t CountModelNodes(const ModelNode& node)
    {
        std::size_t count = 1;
        for (const ModelNode& child : node.Children)
            count += CountModelNodes(child);
        return count;
    }

    BoneInspectorResult m_Result;
    std::size_t m_SelectedBoneIndex = KomaEngine::kInvalidModelNodeIndex;
    std::size_t m_MeshCount = 0;
    const Model* m_Model = nullptr;
};
