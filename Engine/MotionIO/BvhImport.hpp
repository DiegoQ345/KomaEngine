#pragma once

#include "BvhTypes.hpp"
#include "MotionIOTypes.hpp"
#include "MotionNormalization.hpp"
#include "Animation/MotionClip.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace KomaEngine::MotionIO
{
    struct BvhImportOptions
    {
        /// Explicit BVH node name -> SemanticRoleKey mapping. No automatic inference.
        std::map<std::string, Animation::MotionJointId> JointNameToId;
        /// If true, import BVH root as MotionClip.Root when root has position/rotation channels.
        bool ImportRootMotion = true;
        /// Optional post-import normalization. Not applied when absent.
        std::optional<MotionNormalizationOptions> Normalization;
    };

    struct BvhImportResult
    {
        BvhClip Source;
        Animation::MotionClip Clip;
        std::vector<std::string> UnmappedNodes; // BVH nodes with channels not represented in MotionClip
        std::vector<std::string> Warnings;
    };

    /// Converts degrees to radians.
    double BvhDegreesToRadians(double degrees);

    /// Builds a local rotation quaternion from BVH rotation channels in declared order.
    /// Angles are in degrees as stored in BVH. Composition follows channel order: M = R1(a1)*R2(a2)*R3(a3).
    glm::quat BvhEulerToQuat(const std::vector<BvhChannelType>& channels, const float* channelValues, size_t channelCount);

    /// Builds a rotation matrix from BVH rotation channels in declared order (degrees).
    glm::mat3 BvhEulerToMat3(const std::vector<BvhChannelType>& channels, const float* channelValues, size_t channelCount);

    MotionIOResult<BvhImportResult> ImportBvhClip(const BvhClip& clip, const BvhImportOptions& options = {});
    MotionIOResult<BvhImportResult> ImportBvhFile(const std::string& path, const BvhImportOptions& options = {});
}
