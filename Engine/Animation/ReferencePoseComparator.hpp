#pragma once

#include "ReferencePose.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Assets/Skeleton.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cmath>
#include <cstddef>
#include <limits>
#include <string>
#include <vector>

namespace KomaEngine
{
    struct ReferencePoseBoneDifference
    {
        std::size_t BoneIndex = 0;
        std::string BoneName;
        float AngleDegrees = 0.0f;
        bool ExceedsThreshold = false;
    };

    struct ReferencePoseComparisonResult
    {
        bool Ok = false;
        std::string Error;
        std::vector<ReferencePoseBoneDifference> BoneDifferences;
    };

    /// Independent comparison of two ReferencePose instances. Compares local bone
    /// rotations extracted from node-local transforms (Bone::modelNodeIndex).
    /// Does not modify ReferencePose, Model, or Skeleton.
    class ReferencePoseComparator
    {
    public:
        static ReferencePoseComparisonResult Compare(
            const ReferencePose& poseA,
            const ReferencePose& poseB,
            const Model& model,
            float thresholdDegrees)
        {
            ReferencePoseComparisonResult result;

            if (!std::isfinite(thresholdDegrees) || thresholdDegrees < 0.0f || thresholdDegrees > 180.0f)
            {
                result.Error = "Invalid threshold: must be finite and in [0, 180] degrees";
                return result;
            }
            if (!poseA.IsValid() || !poseB.IsValid())
            {
                result.Error = "Invalid ReferencePose";
                return result;
            }
            if (!poseA.IsCompatibleWith(model))
            {
                result.Error = "ReferencePose A is not compatible with Model";
                return result;
            }
            if (!poseB.IsCompatibleWith(model))
            {
                result.Error = "ReferencePose B is not compatible with Model";
                return result;
            }
            // Poses must be compatible with each other (same structure).
            if (poseA.GetNodeCount() != poseB.GetNodeCount())
            {
                result.Error = "ReferencePose instances are incompatible (node count mismatch)";
                return result;
            }
            if (poseA.GetOriginalNodeLocalTransforms().size() != poseA.GetNodeCount() ||
                poseB.GetOriginalNodeLocalTransforms().size() != poseB.GetNodeCount())
            {
                result.Error = "ReferencePose internal state is inconsistent";
                return result;
            }
            // Structural compatibility between poses: compare against model already ensures same structure,
            // but verify node counts match node tables and skeleton mapping is valid.
            if (!model.SkeletonData)
            {
                result.Error = "Model has no SkeletonData";
                return result;
            }

            const auto& bones = model.SkeletonData->bones;
            const auto& nodesA = poseA.GetNodeLocalTransforms();
            const auto& nodesB = poseB.GetNodeLocalTransforms();
            if (nodesA.size() != poseA.GetNodeCount() || nodesB.size() != poseB.GetNodeCount())
            {
                result.Error = "ReferencePose node transform size mismatch";
                return result;
            }

            std::vector<ReferencePoseBoneDifference> diffs;
            diffs.reserve(bones.size());

            for (std::size_t boneIndex = 0; boneIndex < bones.size(); ++boneIndex)
            {
                const Bone& bone = bones[boneIndex];
                if (bone.modelNodeIndex == kInvalidModelNodeIndex ||
                    bone.modelNodeIndex >= nodesA.size() ||
                    bone.modelNodeIndex >= nodesB.size() ||
                    bone.modelNodeIndex >= model.NodeTable.size())
                {
                    result.Error = "Invalid bone modelNodeIndex for bone '" + bone.name + "'";
                    result.BoneDifferences.clear();
                    return result;
                }

                glm::vec3 tA, sA, tB, sB;
                glm::quat qA, qB;
                if (!ReferencePose::DecomposeLocalTransformTRS(nodesA[bone.modelNodeIndex], tA, qA, sA))
                {
                    result.Error = "Cannot decompose TRS for pose A bone '" + bone.name + "'";
                    result.BoneDifferences.clear();
                    return result;
                }
                if (!ReferencePose::DecomposeLocalTransformTRS(nodesB[bone.modelNodeIndex], tB, qB, sB))
                {
                    result.Error = "Cannot decompose TRS for pose B bone '" + bone.name + "'";
                    result.BoneDifferences.clear();
                    return result;
                }

                if (!IsFiniteQuat(qA) || !IsFiniteQuat(qB))
                {
                    result.Error = "Non-finite quaternion for bone '" + bone.name + "'";
                    result.BoneDifferences.clear();
                    return result;
                }

                const float lenA = glm::length(qA);
                const float lenB = glm::length(qB);
                if (!std::isfinite(lenA) || !std::isfinite(lenB) || lenA <= 1e-8f || lenB <= 1e-8f)
                {
                    result.Error = "Non-normalizable quaternion for bone '" + bone.name + "'";
                    result.BoneDifferences.clear();
                    return result;
                }

                qA = glm::normalize(qA);
                qB = glm::normalize(qB);
                float dot = glm::abs(glm::dot(qA, qB));
                if (!std::isfinite(dot))
                {
                    result.Error = "Non-finite quaternion dot for bone '" + bone.name + "'";
                    result.BoneDifferences.clear();
                    return result;
                }
                dot = glm::clamp(dot, 0.0f, 1.0f);
                const float angleRad = 2.0f * std::acos(dot);
                const float angleDeg = angleRad * (180.0f / 3.14159265358979323846f);
                if (!std::isfinite(angleDeg))
                {
                    result.Error = "Non-finite angle for bone '" + bone.name + "'";
                    result.BoneDifferences.clear();
                    return result;
                }

                ReferencePoseBoneDifference diff;
                diff.BoneIndex = boneIndex;
                diff.BoneName = bone.name;
                diff.AngleDegrees = angleDeg;
                diff.ExceedsThreshold = angleDeg > thresholdDegrees;
                diffs.push_back(std::move(diff));
            }

            result.Ok = true;
            result.BoneDifferences = std::move(diffs);
            return result;
        }

    private:
        static bool IsFiniteQuat(const glm::quat& q)
        {
            return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z);
        }
    };
}