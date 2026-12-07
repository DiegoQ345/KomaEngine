#pragma once

#include "Animation/SemanticPose.hpp"
#include "Rig/SemanticRole.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace KomaEngine::Animation
{
    // 08-152: Local-rotation retargeting from a source rig to a destination rig, producing SemanticPose.
    //
    // Coordinate/space assumptions (explicit):
    // - All quaternions are local joint rotations (parent-local space), NOT global/world rotations.
    // - GLM quaternion convention: column-vector, v' = q * v * inv(q), composition q2*q1 means apply q1 then q2.
    // - SemanticPose delta convention (08-151): QposeLocal = QreferenceLocal * Qdelta
    //   => Qdelta = inverse(normalize(QreferenceLocal)) * normalize(QposeLocal).
    //
    // Core retargeting (local, per joint/role):
    //   1) Source local motion delta in source-rest local frame:
    //        Dsource = inverse(QsourceRefLocal) * QsourceLocal
    //      so QsourceLocal = QsourceRefLocal * Dsource.
    //   2) Optional local-axis/frame alignment compensation C (maps motion from source-rest local frame
    //      to target-rest local frame when both rests represent the same semantic rest pose but their
    //      local axes differ). C must be provided explicitly by caller when known.
    //        Dtarget = inverse(C) * Dsource * C       (when C is provided)
    //        Dtarget = Dsource                          (when C is identity / not provided)
    //      C is an orthonormal rotation (unit quaternion). No reflection/scale.
    //   3) Target local pose and SemanticPose delta (08-151 convention):
    //        QtargetLocal = QtargetRefLocal * Dtarget
    //        QdeltaStored = inverse(QtargetRefLocal) * QtargetLocal = Dtarget
    //
    // The stored SemanticPose delta is therefore Dtarget (relative to target ReferencePose local rotation).
    // This keeps SemanticPose independent from bone indices and from source skeleton.
    //
    // Limitations / safety:
    // - If source/target local axes differ and C is unknown, caller must NOT guess; omit role or provide C.
    // - Proxy/derived mappings carry no reliable local rotation; this retargeter operates on explicit
    //   rotation samples only. Callers should skip Proxy mappings for rotation retargeting.
    // - No global/world retargeting, no IK, no root-motion translation retargeting, no scaling retarget.

    enum class SemanticPoseRetargetStatus : std::uint8_t
    {
        Ok = 0,
        InvalidRoleKey,
        MissingSourceRotation,
        MissingSourceReference,
        MissingTargetReference,
        InvalidSourceRotation,
        InvalidSourceReference,
        InvalidTargetReference,
        InvalidAlignmentCompensation,
        NonFinite
    };

    struct SemanticPoseRetargetDiagnostic
    {
        SemanticPoseRetargetStatus Status = SemanticPoseRetargetStatus::Ok;
        Rig::SemanticRoleKey Role;
        std::string Message;
    };

    struct SemanticPoseRetargetRoleInput
    {
        Rig::SemanticRoleKey Role;
        glm::quat SourceLocalRotation{1.0f, 0.0f, 0.0f, 0.0f};
        bool HasSourceLocalRotation = false;

        // Source local reference/rest rotation (BVH rest is identity).
        glm::quat SourceReferenceLocalRotation{1.0f, 0.0f, 0.0f, 0.0f};
        bool HasSourceReferenceLocalRotation = true; // default identity (common for BVH)

        // Target local reference/rest rotation from destination ReferencePose.
        glm::quat TargetReferenceLocalRotation{1.0f, 0.0f, 0.0f, 0.0f};
        bool HasTargetReferenceLocalRotation = false;

        // Optional explicit alignment compensation C (source-rest-local-frame -> target-rest-local-frame).
        // If not provided, identity is assumed (caller asserts compatible local frames).
        glm::quat AlignmentCompensation{1.0f, 0.0f, 0.0f, 0.0f};
        bool HasAlignmentCompensation = false;
    };

    struct SemanticPoseRetargetResult
    {
        SemanticPose Pose;
        std::vector<SemanticPoseRetargetDiagnostic> Diagnostics;

        bool HasErrors() const
        {
            for (const auto& d : Diagnostics)
                if (d.Status != SemanticPoseRetargetStatus::Ok) return true;
            return false;
        }
    };

    inline bool IsFiniteQuatRetarget(const glm::quat& q)
    {
        return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z);
    }

    inline bool IsNormalizableQuatRetarget(const glm::quat& q)
    {
        if (!IsFiniteQuatRetarget(q)) return false;
        const float len = glm::length(q);
        return std::isfinite(len) && len > 1e-6f;
    }

    inline glm::quat NormalizeQuatRetarget(const glm::quat& q)
    {
        return glm::normalize(q);
    }

    // Compute Dsource = inverse(QsourceRefLocal) * QsourceLocal.
    inline bool ComputeSourceLocalDelta(
        const glm::quat& sourceLocalRotation,
        const glm::quat& sourceReferenceLocalRotation,
        glm::quat& outDelta)
    {
        if (!IsNormalizableQuatRetarget(sourceLocalRotation) || !IsNormalizableQuatRetarget(sourceReferenceLocalRotation))
            return false;
        const glm::quat qs = NormalizeQuatRetarget(sourceLocalRotation);
        const glm::quat qref = NormalizeQuatRetarget(sourceReferenceLocalRotation);
        outDelta = NormalizeQuatRetarget(glm::inverse(qref) * qs);
        return IsNormalizableQuatRetarget(outDelta);
    }

    // Apply optional alignment compensation: Dtarget = inverse(C) * Dsource * C.
    // C maps source-rest-local motion frame into target-rest-local motion frame.
    inline bool CompensateLocalDeltaAlignment(
        const glm::quat& sourceDelta,
        const glm::quat& alignmentCompensation,
        glm::quat& outTargetDelta)
    {
        if (!IsNormalizableQuatRetarget(sourceDelta) || !IsNormalizableQuatRetarget(alignmentCompensation))
            return false;
        const glm::quat d = NormalizeQuatRetarget(sourceDelta);
        const glm::quat c = NormalizeQuatRetarget(alignmentCompensation);
        outTargetDelta = NormalizeQuatRetarget(glm::inverse(c) * d * c);
        return IsNormalizableQuatRetarget(outTargetDelta);
    }

    // Full per-role conversion:
    // QdeltaStored = Dtarget = Compensate(inverse(QsourceRef)*QsourceLocal)
    // and corresponds to SemanticPose convention QtargetPose = QtargetRef * QdeltaStored.
    inline bool RetargetLocalRotationToSemanticDelta(
        const glm::quat& sourceLocalRotation,
        const glm::quat& sourceReferenceLocalRotation,
        const glm::quat& targetReferenceLocalRotation,
        const std::optional<glm::quat>& alignmentCompensation,
        glm::quat& outSemanticDelta,
        glm::quat* outTargetLocalPose = nullptr)
    {
        glm::quat dSource{1,0,0,0};
        if (!ComputeSourceLocalDelta(sourceLocalRotation, sourceReferenceLocalRotation, dSource))
            return false;

        glm::quat dTarget = dSource;
        if (alignmentCompensation.has_value())
        {
            if (!CompensateLocalDeltaAlignment(dSource, *alignmentCompensation, dTarget))
                return false;
        }

        if (!IsNormalizableQuatRetarget(targetReferenceLocalRotation))
            return false;
        const glm::quat qTargetRef = NormalizeQuatRetarget(targetReferenceLocalRotation);
        // QtargetPose = QtargetRef * Dtarget  (08-151 convention)
        const glm::quat qTargetPose = NormalizeQuatRetarget(qTargetRef * dTarget);
        // Stored delta = inverse(QtargetRef) * QtargetPose = Dtarget (normalized)
        outSemanticDelta = NormalizeQuatRetarget(glm::inverse(qTargetRef) * qTargetPose);
        if (!IsNormalizableQuatRetarget(outSemanticDelta))
            return false;
        if (outTargetLocalPose)
            *outTargetLocalPose = qTargetPose;
        return true;
    }

    inline SemanticPoseRetargetResult BuildSemanticPoseFromLocalRotations(
        const std::vector<SemanticPoseRetargetRoleInput>& inputs)
    {
        SemanticPoseRetargetResult result;

        for (const auto& in : inputs)
        {
            if (!in.Role.IsValid())
            {
                result.Diagnostics.push_back({SemanticPoseRetargetStatus::InvalidRoleKey, in.Role, "Invalid SemanticRoleKey"});
                continue;
            }
            if (!in.HasSourceLocalRotation)
            {
                result.Diagnostics.push_back({SemanticPoseRetargetStatus::MissingSourceRotation, in.Role, "Missing source local rotation; role left unassigned"});
                continue;
            }
            if (!in.HasSourceReferenceLocalRotation)
            {
                result.Diagnostics.push_back({SemanticPoseRetargetStatus::MissingSourceReference, in.Role, "Missing source reference local rotation; role left unassigned"});
                continue;
            }
            if (!in.HasTargetReferenceLocalRotation)
            {
                result.Diagnostics.push_back({SemanticPoseRetargetStatus::MissingTargetReference, in.Role, "Missing target reference local rotation; role left unassigned"});
                continue;
            }
            if (!IsNormalizableQuatRetarget(in.SourceLocalRotation))
            {
                result.Diagnostics.push_back({SemanticPoseRetargetStatus::InvalidSourceRotation, in.Role, "Invalid/non-normalizable source local rotation"});
                continue;
            }
            if (!IsNormalizableQuatRetarget(in.SourceReferenceLocalRotation))
            {
                result.Diagnostics.push_back({SemanticPoseRetargetStatus::InvalidSourceReference, in.Role, "Invalid/non-normalizable source reference local rotation"});
                continue;
            }
            if (!IsNormalizableQuatRetarget(in.TargetReferenceLocalRotation))
            {
                result.Diagnostics.push_back({SemanticPoseRetargetStatus::InvalidTargetReference, in.Role, "Invalid/non-normalizable target reference local rotation"});
                continue;
            }

            std::optional<glm::quat> align;
            if (in.HasAlignmentCompensation)
            {
                if (!IsNormalizableQuatRetarget(in.AlignmentCompensation))
                {
                    result.Diagnostics.push_back({SemanticPoseRetargetStatus::InvalidAlignmentCompensation, in.Role, "Invalid alignment compensation quaternion"});
                    continue;
                }
                align = in.AlignmentCompensation;
            }

            glm::quat delta{1,0,0,0};
            if (!RetargetLocalRotationToSemanticDelta(
                    in.SourceLocalRotation,
                    in.SourceReferenceLocalRotation,
                    in.TargetReferenceLocalRotation,
                    align,
                    delta))
            {
                result.Diagnostics.push_back({SemanticPoseRetargetStatus::NonFinite, in.Role, "Retarget math produced invalid/non-finite delta"});
                continue;
            }

            if (!result.Pose.SetRotation(in.Role, delta))
            {
                result.Diagnostics.push_back({SemanticPoseRetargetStatus::InvalidRoleKey, in.Role, "SemanticPose rejected rotation (duplicate/invalid)"});
                continue;
            }

            result.Diagnostics.push_back({SemanticPoseRetargetStatus::Ok, in.Role, "Converted"});
        }

        return result;
    }
}
