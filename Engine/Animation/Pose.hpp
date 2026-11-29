#pragma once

#include "Assets/Skeleton.hpp"

#include <glm/mat4x4.hpp>

#include <cmath>
#include <cstddef>
#include <vector>

class Pose
{
public:
    bool CaptureBindPose(const KomaEngine::Skeleton& skeleton)
    {
        std::vector<glm::mat4> transforms;
        transforms.reserve(skeleton.bones.size());
        for (const KomaEngine::Bone& bone : skeleton.bones)
        {
            if (!IsFiniteMatrix(bone.localBindTransform))
                return false;
            transforms.push_back(bone.localBindTransform);
        }
        m_Skeleton = &skeleton;
        m_LocalTransforms = std::move(transforms);
        return true;
    }

    bool CaptureFromNodeTransforms(
        const KomaEngine::Skeleton& skeleton,
        const std::vector<glm::mat4>& nodeTransforms
    )
    {
        std::vector<glm::mat4> transforms;
        transforms.reserve(skeleton.bones.size());
        for (const KomaEngine::Bone& bone : skeleton.bones)
        {
            if (!IsValidNodeIndex(bone.modelNodeIndex, nodeTransforms.size()))
                return false;
            const glm::mat4& transform = nodeTransforms[bone.modelNodeIndex];
            if (!IsFiniteMatrix(transform))
                return false;
            transforms.push_back(transform);
        }
        m_Skeleton = &skeleton;
        m_LocalTransforms = std::move(transforms);
        return true;
    }

    std::size_t GetBoneCount() const { return m_LocalTransforms.size(); }

    bool HasSkeleton() const { return m_Skeleton != nullptr; }

    bool HasBone(std::size_t boneIndex) const
    {
        return HasSkeleton() && boneIndex < m_LocalTransforms.size();
    }

    const glm::mat4* GetLocalTransform(std::size_t boneIndex) const
    {
        return HasBone(boneIndex) ? &m_LocalTransforms[boneIndex] : nullptr;
    }

    bool GetLocalTransform(std::size_t boneIndex, glm::mat4& out) const
    {
        const glm::mat4* transform = GetLocalTransform(boneIndex);
        if (transform == nullptr)
            return false;
        out = *transform;
        return true;
    }

    bool SetLocalTransform(std::size_t boneIndex, const glm::mat4& transform)
    {
        if (!HasBone(boneIndex) || !IsFiniteMatrix(transform))
            return false;
        m_LocalTransforms[boneIndex] = transform;
        return true;
    }

    bool ApplyTo(std::vector<glm::mat4>& nodeTransforms) const
    {
        if (!HasSkeleton())
            return false;

        for (const KomaEngine::Bone& bone : m_Skeleton->bones)
        {
            if (!IsValidNodeIndex(bone.modelNodeIndex, nodeTransforms.size()))
                return false;
        }

        std::vector<glm::mat4> updated = nodeTransforms;
        for (std::size_t boneIndex = 0; boneIndex < m_LocalTransforms.size(); ++boneIndex)
        {
            const std::size_t nodeIndex = m_Skeleton->bones[boneIndex].modelNodeIndex;
            updated[nodeIndex] = m_LocalTransforms[boneIndex];
        }
        nodeTransforms = std::move(updated);
        return true;
    }

private:
    static bool IsFiniteMatrix(const glm::mat4& value)
    {
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                if (!std::isfinite(value[c][r])) return false;
        return true;
    }

    static bool IsValidNodeIndex(std::size_t index, std::size_t count)
    {
        return index != KomaEngine::kInvalidModelNodeIndex && index < count;
    }

    const KomaEngine::Skeleton* m_Skeleton = nullptr;
    std::vector<glm::mat4> m_LocalTransforms;
};
