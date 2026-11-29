#pragma once

#include "Assets/Import/ModelImporter.hpp"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

struct BoneInspectorBoneInfo
{
    std::size_t BoneIndex = 0;
    std::string Name;
    std::size_t NodeIndex = KomaEngine::kInvalidModelNodeIndex;
    int ParentBoneIndex = -1;
    std::vector<std::size_t> ChildBoneIndices;
    glm::mat4 LocalTransform{1.0f};
    glm::mat4 GlobalTransform{1.0f};
    glm::vec3 GlobalPosition{0.0f};
    glm::quat GlobalRotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 GlobalScale{1.0f};
    bool HasValidNodeIndex = false;
    bool HasValidParentIndex = false;
    bool HasFiniteTransform = false;
};

struct BoneInspectorResult
{
    bool HasSkeleton = false;
    std::size_t BoneCount = 0;
    std::size_t NodeCount = 0;
    std::size_t InvalidNodeIndexCount = 0;
    std::size_t InvalidParentIndexCount = 0;
    std::size_t InvalidTransformCount = 0;
    std::vector<glm::mat4> GlobalNodeMatrices;
    std::vector<BoneInspectorBoneInfo> Bones;
};

class BoneInspector
{
public:
    BoneInspectorResult Inspect(const Model& model) const
    {
        BoneInspectorResult result;
        result.NodeCount = model.NodeTable.size();
        result.GlobalNodeMatrices.assign(model.NodeTable.size(), glm::mat4(1.0f));
        BuildGlobalNodeMatrices(model, result.GlobalNodeMatrices);

        if (!model.SkeletonData)
            return result;

        result.HasSkeleton = true;
        result.BoneCount = model.SkeletonData->bones.size();
        result.Bones.reserve(result.BoneCount);

        for (std::size_t bi = 0; bi < result.BoneCount; ++bi)
        {
            const KomaEngine::Bone& bone = model.SkeletonData->bones[bi];
            BoneInspectorBoneInfo info;
            info.BoneIndex = bi;
            info.Name = bone.name;
            info.NodeIndex = bone.modelNodeIndex;
            info.ParentBoneIndex = bone.parentBoneIndex;

            info.HasValidNodeIndex = IsValidNodeIndex(model, bone.modelNodeIndex);
            info.HasValidParentIndex = bone.parentBoneIndex < 0 || static_cast<std::size_t>(bone.parentBoneIndex) < result.BoneCount;
            if (!info.HasValidParentIndex)
                result.InvalidParentIndexCount++;

            if (info.HasValidNodeIndex)
            {
                const ModelNode& node = *model.NodeTable[bone.modelNodeIndex];
                info.LocalTransform = node.LocalTransform;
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
                const glm::mat3 basis(
                    columnX / scaleX,
                    columnY / scaleY,
                    columnZ / scaleZ
                );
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
                result.Bones[static_cast<std::size_t>(parent)].ChildBoneIndices.push_back(bi);
        }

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

    static bool IsValidNodeIndex(const Model& model, std::size_t index)
    {
        return index != KomaEngine::kInvalidModelNodeIndex &&
               index < model.NodeTable.size() &&
               model.NodeTable[index] != nullptr;
    }

    static void BuildGlobalNodeMatrices(const Model& model, std::vector<glm::mat4>& out)
    {
        std::size_t index = 0;
        std::function<void(const ModelNode&, const glm::mat4&)> visit = [&](const ModelNode& node, const glm::mat4& parentGlobal) {
            const glm::mat4 global = parentGlobal * node.LocalTransform;
            if (index < out.size())
            {
                out[index] = global;
                index++;
            }
            for (const ModelNode& child : node.Children)
                visit(child, global);
        };
        visit(model.RootNode, glm::mat4(1.0f));
    }
};
