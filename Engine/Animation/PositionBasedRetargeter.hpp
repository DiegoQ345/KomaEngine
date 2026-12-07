#pragma once

#include "Animation/SemanticPose.hpp"
#include "Rig/SemanticRole.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vec3.hpp>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace KomaEngine::Animation
{
    // 08-153: Position-based rotation reconstruction (NPZ/BVH positions -> SemanticPose local deltas).
    //
    // Scope:
    // - Reconstructs bone orientation from 3D joint positions using geometric directions.
    // - Targets hinge-like limb chains (e.g. Shoulder->Elbow->Wrist, Hip->Knee->Ankle).
    // - Outputs SemanticPose local deltas relative to target ReferencePose (08-151 convention).
    //
    // Spaces/conventions:
    // - Input positions (observed and reference) must be in the SAME coordinate space (common world/rig space).
    //   Caller is responsible for coordinate/unit normalization (08-145/08-146) before calling.
    // - Quaternions use GLM convention (column-vector). All rotations are normalized.
    // - SemanticPose delta convention (08-151): QposeLocal = QreferenceLocal * Qdelta.
    // - Global/local relation: Qglobal = QparentGlobal * Qlocal  => Qlocal = inverse(QparentGlobal) * Qglobal.
    //
    // Method:
    //   1) Reference direction d_ref = normalize(P_child_ref - P_joint_ref) (global, from reference pose).
    //   2) Observed direction d_obs = normalize(P_child_obs - P_joint_obs) (global, from source positions).
    //   3) Swing alignment: Qswing is minimal rotation taking d_ref to d_obs.
    //   4) Twist: direction alignment alone does not determine twist around the bone axis.
    //      - If a valid bend plane is available (3-point chain, non-colinear), estimate twist by aligning
    //        the reference plane normal to the observed plane normal after swing.
    //      - Otherwise preserve reference twist (identity in twist component) and mark as estimated/indeterminate.
    //   5) Global pose: QglobalPose = Qtwist * Qswing * QrefGlobal.
    //   6) Local pose: QlocalPose = inverse(QparentPoseGlobal) * QglobalPose.
    //   7) Semantic delta: Qdelta = inverse(QrefLocal) * QlocalPose.
    //
    // Twist ambiguity (explicit):
    // - A single bone direction has 1 rotational DOF ambiguity (twist around longitudinal axis).
    // - A 3-point bend plane resolves most twist when non-degenerate, but can still be ill-conditioned.
    // - When no reliable secondary info exists, twist is PRESERVED from reference (no fake twist invented).
    // - Diagnostics report twist state per role.

    enum class PositionRetargetTwistMode : std::uint8_t
    {
        NotApplicable = 0,
        PreservedFromReference,      // no reliable secondary info; twist kept as reference
        EstimatedFromBendPlane,      // estimated using 3-point plane normal
        IndeterminateDegenerate      // degenerate geometry; preserved from reference
    };

    enum class PositionRetargetStatus : std::uint8_t
    {
        Ok = 0,
        InvalidRoleKey,
        MissingObservedPosition,
        MissingReferencePosition,
        MissingChildObservedPosition,
        MissingChildReferencePosition,
        MissingTargetReferenceRotation,
        MissingParentPoseRotation,
        InvalidObservedPosition,
        InvalidReferencePosition,
        InvalidReferenceRotation,
        InsufficientConfidence,
        DegenerateDistance,
        DegeneratePlane,
        OppositeDirections,
        NonFinite,
        ReferenceDirectionInvalid
    };

    struct PositionRetargetDiagnostic
    {
        PositionRetargetStatus Status = PositionRetargetStatus::Ok;
        Rig::SemanticRoleKey Role;
        PositionRetargetTwistMode Twist = PositionRetargetTwistMode::NotApplicable;
        std::string Message;
        float AngularErrorHintDegrees = 0.0f; // optional, for tests/debug
    };

    struct PositionRetargetRoleInput
    {
        Rig::SemanticRoleKey Role;

        // Observed joint position (source, global/common space).
        glm::vec3 ObservedPosition{0.0f};
        bool HasObservedPosition = false;

        // Observed child position used to define this bone direction (global/common space).
        glm::vec3 ObservedChildPosition{0.0f};
        bool HasObservedChildPosition = false;

        // Reference joint position (target reference pose, same space).
        glm::vec3 ReferencePosition{0.0f};
        bool HasReferencePosition = false;

        // Reference child position (target reference pose, same space).
        glm::vec3 ReferenceChildPosition{0.0f};
        bool HasReferenceChildPosition = false;

        // Optional secondary observed point for plane/twist estimation (e.g. wrist for elbow, ankle for knee).
        glm::vec3 ObservedSecondaryPosition{0.0f};
        bool HasObservedSecondaryPosition = false;
        glm::vec3 ReferenceSecondaryPosition{0.0f};
        bool HasReferenceSecondaryPosition = false;

        // Target reference rotations (from ReferencePose / skeleton reference).
        glm::quat TargetReferenceLocalRotation{1,0,0,0};
        bool HasTargetReferenceLocalRotation = false;
        glm::quat TargetReferenceGlobalRotation{1,0,0,0};
        bool HasTargetReferenceGlobalRotation = false;

        // Parent pose global rotation for this frame (identity for root / when unknown).
        glm::quat ParentPoseGlobalRotation{1,0,0,0};
        bool HasParentPoseGlobalRotation = true;

        float Confidence = 1.0f;
        bool HasConfidence = false;
        float MinConfidence = 0.0f;
        float MinDistance = 1e-5f;
        float MinPlaneNormalLength = 1e-5f;
    };

    struct PositionRetargetRoleOutput
    {
        Rig::SemanticRoleKey Role;
        glm::quat LocalDelta{1,0,0,0};
        bool HasLocalDelta = false;
        glm::quat GlobalPoseRotation{1,0,0,0};
        bool HasGlobalPoseRotation = false;
        PositionRetargetTwistMode Twist = PositionRetargetTwistMode::NotApplicable;
        PositionRetargetDiagnostic Diagnostic;
    };

    struct PositionRetargetResult
    {
        SemanticPose Pose;
        std::vector<PositionRetargetRoleOutput> Roles;
        std::vector<PositionRetargetDiagnostic> Diagnostics;

        bool HasErrors() const
        {
            for (const auto& d : Diagnostics)
                if (d.Status != PositionRetargetStatus::Ok) return true;
            return false;
        }
    };

    inline bool PR_IsFinite(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
    inline bool PR_IsFinite(const glm::quat& q) { return std::isfinite(q.w)&&std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z); }
    inline bool PR_IsNorm(const glm::quat& q) { if(!PR_IsFinite(q)) return false; float l=glm::length(q); return std::isfinite(l) && l>1e-6f; }
    inline glm::quat PR_N(const glm::quat& q) { return glm::normalize(q); }

    inline glm::quat PR_RotationBetweenVectors(const glm::vec3& from, const glm::vec3& to)
    {
        // Assumes from/to are unit length.
        float cosTheta = glm::dot(from, to);
        if (cosTheta >= 1.0f - 1e-6f) return glm::quat(1,0,0,0);
        if (cosTheta <= -1.0f + 1e-6f)
        {
            // 180 degrees: pick an arbitrary orthogonal axis.
            glm::vec3 axis = glm::cross(glm::vec3(1,0,0), from);
            if (glm::length(axis) < 1e-6f) axis = glm::cross(glm::vec3(0,1,0), from);
            if (glm::length(axis) < 1e-6f) axis = glm::vec3(0,0,1);
            axis = glm::normalize(axis);
            return glm::angleAxis(3.14159265358979323846f, axis);
        }
        glm::vec3 axis = glm::cross(from, to);
        float s = std::sqrt((1.0f + cosTheta) * 2.0f);
        float invs = 1.0f / s;
        return glm::normalize(glm::quat(s * 0.5f, axis.x * invs, axis.y * invs, axis.z * invs));
    }

    // Project vector v onto plane perpendicular to axis (axis assumed unit).
    inline glm::vec3 PR_Reject(const glm::vec3& v, const glm::vec3& axisUnit)
    {
        return v - axisUnit * glm::dot(v, axisUnit);
    }

    // Compute twist rotation around 'axis' (unit) that aligns refPerp to obsPerp after swing.
    // Returns identity if degenerate.
    inline bool PR_TwistAroundAxis(const glm::vec3& axisUnit, const glm::vec3& refPerp, const glm::vec3& obsPerp, glm::quat& outTwist)
    {
        glm::vec3 r = refPerp;
        glm::vec3 o = obsPerp;
        float lr = glm::length(r);
        float lo = glm::length(o);
        if (!(lr > 1e-6f) || !(lo > 1e-6f) || !PR_IsFinite(r) || !PR_IsFinite(o)) return false;
        r /= lr; o /= lo;
        // signed angle around axis
        float cosA = glm::clamp(glm::dot(r, o), -1.0f, 1.0f);
        float sinA = glm::dot(axisUnit, glm::cross(r, o));
        float angle = std::atan2(sinA, cosA);
        if (!std::isfinite(angle)) return false;
        outTwist = glm::normalize(glm::angleAxis(angle, axisUnit));
        return PR_IsNorm(outTwist);
    }

    // Solve a single role orientation from positions.
    // - Uses 3D observed/reference joint+child positions (same space).
    // - Optionally uses secondary point (child-of-child) to estimate twist via bend plane.
    // - Outputs global pose rotation and local delta (08-151 convention).
    inline PositionRetargetRoleOutput SolvePositionBasedRole(const PositionRetargetRoleInput& in)
    {
        PositionRetargetRoleOutput out;
        out.Role = in.Role;
        out.Diagnostic.Role = in.Role;

        if (!in.Role.IsValid()) {
            out.Diagnostic.Status = PositionRetargetStatus::InvalidRoleKey;
            out.Diagnostic.Message = "Invalid SemanticRoleKey";
            return out;
        }
        if (!in.HasObservedPosition) { out.Diagnostic.Status = PositionRetargetStatus::MissingObservedPosition; out.Diagnostic.Message = "Missing observed joint position"; return out; }
        if (!in.HasObservedChildPosition) { out.Diagnostic.Status = PositionRetargetStatus::MissingChildObservedPosition; out.Diagnostic.Message = "Missing observed child position"; return out; }
        if (!in.HasReferencePosition) { out.Diagnostic.Status = PositionRetargetStatus::MissingReferencePosition; out.Diagnostic.Message = "Missing reference joint position"; return out; }
        if (!in.HasReferenceChildPosition) { out.Diagnostic.Status = PositionRetargetStatus::MissingChildReferencePosition; out.Diagnostic.Message = "Missing reference child position"; return out; }
        if (!in.HasTargetReferenceLocalRotation) { out.Diagnostic.Status = PositionRetargetStatus::MissingTargetReferenceRotation; out.Diagnostic.Message = "Missing target reference local rotation"; return out; }
        if (!in.HasTargetReferenceGlobalRotation) { out.Diagnostic.Status = PositionRetargetStatus::MissingTargetReferenceRotation; out.Diagnostic.Message = "Missing target reference global rotation"; return out; }
        if (!in.HasParentPoseGlobalRotation) { out.Diagnostic.Status = PositionRetargetStatus::MissingParentPoseRotation; out.Diagnostic.Message = "Missing parent pose global rotation"; return out; }

        if (!PR_IsFinite(in.ObservedPosition) || !PR_IsFinite(in.ObservedChildPosition) ||
            !PR_IsFinite(in.ReferencePosition) || !PR_IsFinite(in.ReferenceChildPosition)) {
            out.Diagnostic.Status = PositionRetargetStatus::InvalidObservedPosition;
            out.Diagnostic.Message = "Non-finite position input"; return out;
        }
        if (!PR_IsNorm(in.TargetReferenceLocalRotation) || !PR_IsNorm(in.TargetReferenceGlobalRotation) || !PR_IsNorm(in.ParentPoseGlobalRotation)) {
            out.Diagnostic.Status = PositionRetargetStatus::InvalidReferenceRotation;
            out.Diagnostic.Message = "Invalid reference/parent rotation"; return out;
        }

        if (in.HasConfidence) {
            if (!std::isfinite(in.Confidence) || in.Confidence < 0.0f || in.Confidence > 1.0f) {
                out.Diagnostic.Status = PositionRetargetStatus::InvalidObservedPosition;
                out.Diagnostic.Message = "Invalid confidence value"; return out;
            }
            if (in.Confidence < in.MinConfidence) {
                out.Diagnostic.Status = PositionRetargetStatus::InsufficientConfidence;
                out.Diagnostic.Message = "Confidence below threshold"; return out;
            }
        }

        const glm::vec3 refDirVec = in.ReferenceChildPosition - in.ReferencePosition;
        const glm::vec3 obsDirVec = in.ObservedChildPosition - in.ObservedPosition;
        const float refLen = glm::length(refDirVec);
        const float obsLen = glm::length(obsDirVec);
        if (!std::isfinite(refLen) || refLen <= in.MinDistance) {
            out.Diagnostic.Status = PositionRetargetStatus::DegenerateDistance;
            out.Diagnostic.Message = "Reference bone direction degenerate (zero/too small length)"; return out;
        }
        if (!std::isfinite(obsLen) || obsLen <= in.MinDistance) {
            out.Diagnostic.Status = PositionRetargetStatus::DegenerateDistance;
            out.Diagnostic.Message = "Observed bone direction degenerate (zero/too small length)"; return out;
        }

        const glm::vec3 dRef = refDirVec / refLen;
        const glm::vec3 dObs = obsDirVec / obsLen;
        if (!PR_IsFinite(dRef) || !PR_IsFinite(dObs)) {
            out.Diagnostic.Status = PositionRetargetStatus::ReferenceDirectionInvalid;
            out.Diagnostic.Message = "Normalized direction invalid"; return out;
        }

        // Minimal swing aligning reference direction to observed direction.
        const glm::quat qSwing = PR_RotationBetweenVectors(dRef, dObs);
        if (!PR_IsNorm(qSwing)) { out.Diagnostic.Status = PositionRetargetStatus::NonFinite; out.Diagnostic.Message = "Swing rotation invalid"; return out; }

        // Base global pose: swing applied to reference global orientation.
        glm::quat qGlobalPose = PR_N(qSwing * PR_N(in.TargetReferenceGlobalRotation));

        // Twist estimation (around observed bone direction).
        out.Twist = PositionRetargetTwistMode::PreservedFromReference;
        bool twistEstimated = false;
        glm::quat qTwist(1,0,0,0);

        if (in.HasObservedSecondaryPosition && in.HasReferenceSecondaryPosition &&
            PR_IsFinite(in.ObservedSecondaryPosition) && PR_IsFinite(in.ReferenceSecondaryPosition))
        {
            // Bend-plane normals (parent-joint-child-secondary chain). Use plane of (joint->child) and (child->secondary).
            const glm::vec3 refPlaneN = glm::cross(in.ReferenceChildPosition - in.ReferencePosition,
                                                   in.ReferenceSecondaryPosition - in.ReferenceChildPosition);
            const glm::vec3 obsPlaneN = glm::cross(in.ObservedChildPosition - in.ObservedPosition,
                                                   in.ObservedSecondaryPosition - in.ObservedChildPosition);
            const float refPlaneLen = glm::length(refPlaneN);
            const float obsPlaneLen = glm::length(obsPlaneN);
            if (refPlaneLen > in.MinPlaneNormalLength && obsPlaneLen > in.MinPlaneNormalLength &&
                std::isfinite(refPlaneLen) && std::isfinite(obsPlaneLen))
            {
                // Rotate reference plane normal by swing, then find twist around dObs to match observed plane normal.
                glm::vec3 refN = refPlaneN / refPlaneLen;
                glm::vec3 obsN = obsPlaneN / obsPlaneLen;
                glm::vec3 refNSwung = PR_N(qSwing) * refN;
                // Project onto plane perpendicular to bone axis
                glm::vec3 refNPerp = PR_Reject(refNSwung, dObs);
                glm::vec3 obsNPerp = PR_Reject(obsN, dObs);
                if (glm::length(refNPerp) > 1e-5f && glm::length(obsNPerp) > 1e-5f)
                {
                    if (PR_TwistAroundAxis(dObs, refNPerp, obsNPerp, qTwist))
                    {
                        qGlobalPose = PR_N(qTwist * qGlobalPose);
                        out.Twist = PositionRetargetTwistMode::EstimatedFromBendPlane;
                        twistEstimated = true;
                    }
                    else
                    {
                        out.Twist = PositionRetargetTwistMode::IndeterminateDegenerate;
                    }
                }
                else
                {
                    out.Twist = PositionRetargetTwistMode::IndeterminateDegenerate;
                }
            }
            else
            {
                // Colinear/degenerate plane
                out.Twist = PositionRetargetTwistMode::IndeterminateDegenerate;
            }
        }

        // Convert global pose to local pose.
        const glm::quat qParentPoseGlobal = PR_N(in.ParentPoseGlobalRotation);
        const glm::quat qLocalPose = PR_N(glm::inverse(qParentPoseGlobal) * qGlobalPose);
        if (!PR_IsNorm(qLocalPose)) { out.Diagnostic.Status = PositionRetargetStatus::NonFinite; out.Diagnostic.Message = "Local pose rotation invalid"; return out; }

        // SemanticPose delta (08-151): QposeLocal = QreferenceLocal * Qdelta
        const glm::quat qRefLocal = PR_N(in.TargetReferenceLocalRotation);
        const glm::quat qDelta = PR_N(glm::inverse(qRefLocal) * qLocalPose);
        if (!PR_IsNorm(qDelta)) { out.Diagnostic.Status = PositionRetargetStatus::NonFinite; out.Diagnostic.Message = "Delta rotation invalid"; return out; }

        out.LocalDelta = qDelta;
        out.HasLocalDelta = true;
        out.GlobalPoseRotation = qGlobalPose;
        out.HasGlobalPoseRotation = true;
        out.Diagnostic.Status = PositionRetargetStatus::Ok;
        out.Diagnostic.Twist = out.Twist;
        if (out.Twist == PositionRetargetTwistMode::EstimatedFromBendPlane)
            out.Diagnostic.Message = "Reconstructed from positions (swing+twist estimated from bend plane)";
        else if (out.Twist == PositionRetargetTwistMode::IndeterminateDegenerate)
            out.Diagnostic.Message = "Reconstructed from positions (twist indeterminate/degenerate plane; preserved reference twist component)";
        else
            out.Diagnostic.Message = "Reconstructed from positions (direction-only; twist preserved from reference)";

        (void)twistEstimated;
        return out;
    }

    inline PositionRetargetResult BuildSemanticPoseFromPositions(const std::vector<PositionRetargetRoleInput>& inputs)
    {
        PositionRetargetResult result;
        result.Roles.reserve(inputs.size());
        for (const auto& in : inputs)
        {
            PositionRetargetRoleOutput r = SolvePositionBasedRole(in);
            result.Diagnostics.push_back(r.Diagnostic);
            if (r.HasLocalDelta)
            {
                if (!result.Pose.SetRotation(in.Role, r.LocalDelta))
                {
                    r.Diagnostic.Status = PositionRetargetStatus::InvalidRoleKey;
                    r.Diagnostic.Message = "SemanticPose rejected rotation";
                    r.HasLocalDelta = false;
                }
            }
            result.Roles.push_back(std::move(r));
        }
        return result;
    }
}
