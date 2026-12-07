#pragma once

#include "Animation/SemanticPose.hpp"
#include "Rig/SemanticRole.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace KomaEngine::Animation
{
    // 08-157: Semantic pose constraints.
    // - Non-destructive: input pose is never modified; output is a new pose.
    // - Deterministic: explicit ordering, no unordered-container iteration dependence.
    // - No bone names/indices, no GL, no IK/physics.
    //
    // Space/convention (explicit, matches SemanticPose):
    // - Rotations constrained are SemanticPose local deltas (Qdelta) keyed by SemanticRoleKey.
    // - QposeLocal = QreferenceLocal * Qdelta. Constraints operate on Qdelta unless stated.
    // - Angular limit: decomposes Qdelta into twist around a configured LOCAL AXIS (unit vector in the
    //   joint's local/reference frame) and swing remainder: Qdelta = Qswing * Qtwist.
    //   The signed twist angle around axis is clamped to [MinDegrees, MaxDegrees], then reconstructed.
    //   This is suitable for hinge-like flexion/extension (elbow/knee) when the flexion axis is known.
    // - Orientation constraint: target is a local-delta quaternion (same space as SemanticPose Qdelta).
    //   Result is slerp(freeDelta, targetDelta, weight).
    // - Look-at: caller provides forward direction and target direction in the SAME local frame as the
    //   role's delta (e.g. head local/reference frame). The constraint computes the minimal rotation
    //   that aligns forward->targetDir and applies it to the free delta: Qconstrained = Qalign * Qfree.
    //   This keeps it independent of global skeleton evaluation; caller is responsible for providing
    //   directions in a consistent frame.
    // - Weight: 0 = free pose, 1 = fully constrained, (0,1) = slerp(free, constrained).

    enum class ConstraintType : std::uint8_t
    {
        AngularLimit = 0,
        Orientation = 1,
        LookAt = 2
    };

    struct ConstraintResult
    {
        bool Applied = false;
        bool Skipped = false;
        bool Error = false;
        std::string Message;
        Rig::SemanticRoleKey Role;
        ConstraintType Type = ConstraintType::AngularLimit;
        float InputAngleDegrees = 0.0f;   // for angular limit / look-at diagnostic
        float ClampedAngleDegrees = 0.0f; // for angular limit
    };

    struct AngularLimitConstraint
    {
        bool Enabled = true;
        float Weight = 1.0f; // [0,1]
        Rig::SemanticRoleKey Role;

        // Local axis in the joint local/reference frame (unit). Flexion/extension is measured around this axis.
        glm::vec3 Axis{1.0f, 0.0f, 0.0f};

        // Signed angle limits in degrees around Axis (using right-hand rule with glm quat decomposition).
        float MinDegrees = -180.0f;
        float MaxDegrees = 180.0f;
    };

    struct OrientationConstraint
    {
        bool Enabled = true;
        float Weight = 1.0f;
        Rig::SemanticRoleKey Role;

        // Target local-delta quaternion (same space as SemanticPose local delta).
        glm::quat TargetLocalDelta{1.0f, 0.0f, 0.0f, 0.0f};
    };

    struct LookAtConstraint
    {
        bool Enabled = true;
        float Weight = 1.0f;
        Rig::SemanticRoleKey Role;

        // Forward direction of the role in its local frame (unit). Example: (0,0,-1) or (0,1,0) depending on rig convention.
        glm::vec3 ForwardLocal{0.0f, 0.0f, 1.0f};
        // Desired target direction in the SAME local frame (unit). Caller computes this (e.g. targetPos-headPos transformed to local frame).
        glm::vec3 TargetDirectionLocal{0.0f, 0.0f, 1.0f};
    };

    struct SemanticConstraintSet
    {
        std::vector<AngularLimitConstraint> AngularLimits;
        std::vector<OrientationConstraint> Orientations;
        std::vector<LookAtConstraint> LookAts;
    };

    struct ConstraintEvaluationResult
    {
        SemanticPose Pose; // resulting pose (copy/modified)
        std::vector<ConstraintResult> Diagnostics;
        bool Ok = true; // false if any invalid config/value caused error
    };

    inline bool SC_IsFinite(float v) { return std::isfinite(v); }
    inline bool SC_IsFinite(const glm::vec3& v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
    inline bool SC_IsFinite(const glm::quat& q) { return std::isfinite(q.w)&&std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z); }
    inline bool SC_IsNorm(const glm::quat& q) { if(!SC_IsFinite(q)) return false; float l=glm::length(q); return std::isfinite(l)&&l>1e-6f; }
    inline glm::quat SC_N(const glm::quat& q) { return glm::normalize(q); }
    inline float SC_Deg(float rad) { return rad * (180.0f / 3.14159265358979323846f); }
    inline float SC_Rad(float deg) { return deg * (3.14159265358979323846f / 180.0f); }

    inline bool SC_ValidateCommon(bool enabled, float weight, const Rig::SemanticRoleKey& role, std::string& err)
    {
        if (!role.IsValid()) { err = "Invalid SemanticRoleKey"; return false; }
        if (!SC_IsFinite(weight) || weight < 0.0f || weight > 1.0f) { err = "Weight must be finite and in [0,1]"; return false; }
        (void)enabled;
        return true;
    }

    // Decompose quaternion into twist around axis and swing (remainder). Axis must be unit.
    // twist is rotation around axis; q = swing * twist.
    inline void SC_DecomposeTwistSwing(const glm::quat& q, const glm::vec3& axisUnit, glm::quat& outTwist, glm::quat& outSwing)
    {
        // project quaternion vector part onto axis
        glm::vec3 ra(q.x, q.y, q.z);
        float proj = glm::dot(ra, axisUnit);
        glm::vec3 p = axisUnit * proj;
        glm::quat twist(q.w, p.x, p.y, p.z);
        float tl = glm::length(twist);
        if (tl <= 1e-8f || !std::isfinite(tl)) {
            outTwist = glm::quat(1,0,0,0);
            outSwing = SC_N(q);
            return;
        }
        twist = twist / tl; // normalize
        // ensure twist is in same hemisphere as q for stability
        if (glm::dot(twist, q) < 0.0f) twist = -twist;
        outTwist = SC_N(twist);
        outSwing = SC_N(q * glm::inverse(outTwist));
        // alternative: swing = q * inverse(twist) gives q = swing*twist
    }

    inline float SC_TwistAngleDegrees(const glm::quat& twist, const glm::vec3& axisUnit)
    {
        glm::quat t = SC_N(twist);
        // angle = 2*atan2(dot(v,axis), w) giving signed angle around axis
        glm::vec3 v(t.x,t.y,t.z);
        float s = glm::dot(v, axisUnit);
        float angle = 2.0f * std::atan2(s, t.w);
        return SC_Deg(angle);
    }

    inline glm::quat SC_MakeTwist(float angleDegrees, const glm::vec3& axisUnit)
    {
        float half = SC_Rad(angleDegrees) * 0.5f;
        float s = std::sin(half);
        return SC_N(glm::quat(std::cos(half), axisUnit.x*s, axisUnit.y*s, axisUnit.z*s));
    }

    inline glm::quat SC_RotationBetween(const glm::vec3& fromDir, const glm::vec3& toDir)
    {
        float lf = glm::length(fromDir); float lt = glm::length(toDir);
        if (lf <= 1e-8f || lt <= 1e-8f) return glm::quat(1,0,0,0);
        glm::vec3 f = fromDir/lf; glm::vec3 t = toDir/lt;
        float cosT = std::clamp(glm::dot(f,t), -1.0f, 1.0f);
        if (cosT >= 1.0f - 1e-6f) return glm::quat(1,0,0,0);
        if (cosT <= -1.0f + 1e-6f) {
            glm::vec3 axis = glm::cross(glm::vec3(1,0,0), f);
            if (glm::length(axis) < 1e-6f) axis = glm::cross(glm::vec3(0,1,0), f);
            float la = glm::length(axis);
            if (la <= 1e-8f) return glm::quat(1,0,0,0);
            axis /= la;
            return SC_N(glm::angleAxis(3.14159265358979323846f, axis));
        }
        glm::vec3 axis = glm::cross(f,t);
        float s = std::sqrt((1.0f+cosT)*2.0f);
        float invs = 1.0f/s;
        return SC_N(glm::quat(s*0.5f, axis.x*invs, axis.y*invs, axis.z*invs));
    }

    inline glm::quat SC_ClampToTwistLimits(const glm::quat& delta, const glm::vec3& axisUnit, float minDeg, float maxDeg,
                                           float& outInputDeg, float& outClampedDeg)
    {
        glm::quat twist, swing;
        SC_DecomposeTwistSwing(delta, axisUnit, twist, swing);
        outInputDeg = SC_TwistAngleDegrees(twist, axisUnit);
        float clamped = std::clamp(outInputDeg, minDeg, maxDeg);
        outClampedDeg = clamped;
        glm::quat newTwist = SC_MakeTwist(clamped, axisUnit);
        // reconstruct: preserve swing, replace twist
        glm::quat result = SC_N(swing * newTwist);
        if (!SC_IsNorm(result)) return delta;
        return result;
    }

    inline ConstraintEvaluationResult ApplySemanticConstraints(const SemanticPose& inputPose, const SemanticConstraintSet& constraints)
    {
        ConstraintEvaluationResult out;
        out.Pose = inputPose; // copy (non-destructive)

        // Validate pose first
        auto v = inputPose.Validate();
        if (!v.Ok()) {
            out.Ok = false;
            out.Diagnostics.push_back({false,false,true,"Input pose is invalid", {}, ConstraintType::AngularLimit, 0,0});
            return out;
        }

        // Deterministic order: AngularLimits, then Orientations, then LookAts, in vector order.
        // Angular limits
        for (std::size_t i=0;i<constraints.AngularLimits.size();++i) {
            const auto& c = constraints.AngularLimits[i];
            ConstraintResult dr; dr.Type = ConstraintType::AngularLimit; dr.Role = c.Role;
            std::string err;
            if (!SC_ValidateCommon(c.Enabled, c.Weight, c.Role, err)) { dr.Error=true; dr.Message=err; out.Ok=false; out.Diagnostics.push_back(dr); continue; }
            if (!c.Enabled) { dr.Skipped=true; dr.Message="Disabled"; out.Diagnostics.push_back(dr); continue; }
            if (c.Weight <= 0.0f) { dr.Skipped=true; dr.Message="Weight 0"; out.Diagnostics.push_back(dr); continue; }
            if (!SC_IsFinite(c.MinDegrees) || !SC_IsFinite(c.MaxDegrees) || c.MinDegrees > c.MaxDegrees) { dr.Error=true; dr.Message="Invalid min/max degrees"; out.Ok=false; out.Diagnostics.push_back(dr); continue; }
            if (!SC_IsFinite(c.Axis) || glm::length(c.Axis) <= 1e-6f) { dr.Error=true; dr.Message="Invalid axis"; out.Ok=false; out.Diagnostics.push_back(dr); continue; }
            glm::vec3 axis = glm::normalize(c.Axis);

            auto q = out.Pose.GetRotation(c.Role);
            if (q.Status != SemanticPoseRoleStatus::Found) { dr.Skipped=true; dr.Message="Role not present in pose"; out.Diagnostics.push_back(dr); continue; }
            if (!SC_IsNorm(*q.LocalDelta)) { dr.Error=true; dr.Message="Invalid pose quaternion"; out.Ok=false; out.Diagnostics.push_back(dr); continue; }

            glm::quat freeDelta = SC_N(*q.LocalDelta);
            float inDeg=0, clampedDeg=0;
            glm::quat constrained = SC_ClampToTwistLimits(freeDelta, axis, c.MinDegrees, c.MaxDegrees, inDeg, clampedDeg);
            glm::quat finalQ = (c.Weight >= 1.0f) ? constrained : SC_N(glm::slerp(freeDelta, constrained, std::clamp(c.Weight,0.0f,1.0f)));
            out.Pose.SetRotation(c.Role, finalQ);
            dr.Applied = true; dr.InputAngleDegrees = inDeg; dr.ClampedAngleDegrees = clampedDeg;
            dr.Message = "Applied";
            out.Diagnostics.push_back(dr);
        }

        // Orientation constraints
        for (std::size_t i=0;i<constraints.Orientations.size();++i) {
            const auto& c = constraints.Orientations[i];
            ConstraintResult dr; dr.Type = ConstraintType::Orientation; dr.Role = c.Role;
            std::string err;
            if (!SC_ValidateCommon(c.Enabled, c.Weight, c.Role, err)) { dr.Error=true; dr.Message=err; out.Ok=false; out.Diagnostics.push_back(dr); continue; }
            if (!c.Enabled) { dr.Skipped=true; dr.Message="Disabled"; out.Diagnostics.push_back(dr); continue; }
            if (c.Weight <= 0.0f) { dr.Skipped=true; dr.Message="Weight 0"; out.Diagnostics.push_back(dr); continue; }
            if (!SC_IsNorm(c.TargetLocalDelta)) { dr.Error=true; dr.Message="Invalid target orientation quaternion"; out.Ok=false; out.Diagnostics.push_back(dr); continue; }
            auto q = out.Pose.GetRotation(c.Role);
            if (q.Status != SemanticPoseRoleStatus::Found) { dr.Skipped=true; dr.Message="Role not present in pose"; out.Diagnostics.push_back(dr); continue; }
            if (!SC_IsNorm(*q.LocalDelta)) { dr.Error=true; dr.Message="Invalid pose quaternion"; out.Ok=false; out.Diagnostics.push_back(dr); continue; }
            glm::quat freeDelta = SC_N(*q.LocalDelta);
            glm::quat target = SC_N(c.TargetLocalDelta);
            glm::quat finalQ = (c.Weight >= 1.0f) ? target : SC_N(glm::slerp(freeDelta, target, std::clamp(c.Weight,0.0f,1.0f)));
            out.Pose.SetRotation(c.Role, finalQ);
            dr.Applied=true; dr.Message="Applied"; out.Diagnostics.push_back(dr);
        }

        // Look-at constraints
        for (std::size_t i=0;i<constraints.LookAts.size();++i) {
            const auto& c = constraints.LookAts[i];
            ConstraintResult dr; dr.Type = ConstraintType::LookAt; dr.Role = c.Role;
            std::string err;
            if (!SC_ValidateCommon(c.Enabled, c.Weight, c.Role, err)) { dr.Error=true; dr.Message=err; out.Ok=false; out.Diagnostics.push_back(dr); continue; }
            if (!c.Enabled) { dr.Skipped=true; dr.Message="Disabled"; out.Diagnostics.push_back(dr); continue; }
            if (c.Weight <= 0.0f) { dr.Skipped=true; dr.Message="Weight 0"; out.Diagnostics.push_back(dr); continue; }
            if (!SC_IsFinite(c.ForwardLocal) || !SC_IsFinite(c.TargetDirectionLocal)) { dr.Error=true; dr.Message="Non-finite direction"; out.Ok=false; out.Diagnostics.push_back(dr); continue; }
            float lf = glm::length(c.ForwardLocal); float lt = glm::length(c.TargetDirectionLocal);
            if (lf <= 1e-6f || lt <= 1e-6f) { dr.Error=true; dr.Message="Degenerate direction (zero length)"; out.Ok=false; out.Diagnostics.push_back(dr); continue; }
            glm::vec3 fwd = c.ForwardLocal / lf;
            glm::vec3 tgt = c.TargetDirectionLocal / lt;

            auto q = out.Pose.GetRotation(c.Role);
            if (q.Status != SemanticPoseRoleStatus::Found) { dr.Skipped=true; dr.Message="Role not present in pose"; out.Diagnostics.push_back(dr); continue; }
            if (!SC_IsNorm(*q.LocalDelta)) { dr.Error=true; dr.Message="Invalid pose quaternion"; out.Ok=false; out.Diagnostics.push_back(dr); continue; }

            glm::quat freeDelta = SC_N(*q.LocalDelta);
            // compute alignment in local frame: rotate forward to target direction
            glm::quat align = SC_RotationBetween(fwd, tgt);
            float alignAngle = SC_Deg(2.0f * std::acos(std::clamp(std::abs(glm::dot(glm::quat(1,0,0,0), align)),0.0f,1.0f)));
            // actually compute angle properly
            float dotA = std::clamp(std::abs(glm::dot(glm::quat(1,0,0,0), SC_N(align))), -1.0f, 1.0f);
            alignAngle = SC_Deg(2.0f * std::acos(dotA));
            dr.InputAngleDegrees = alignAngle;

            glm::quat constrained = SC_N(align * freeDelta);
            if (!SC_IsNorm(constrained)) { dr.Error=true; dr.Message="Look-at produced invalid quaternion"; out.Ok=false; out.Diagnostics.push_back(dr); continue; }
            glm::quat finalQ = (c.Weight >= 1.0f) ? constrained : SC_N(glm::slerp(freeDelta, constrained, std::clamp(c.Weight,0.0f,1.0f)));
            out.Pose.SetRotation(c.Role, finalQ);
            dr.Applied=true; dr.ClampedAngleDegrees = alignAngle; dr.Message="Applied"; out.Diagnostics.push_back(dr);
        }

        return out;
    }
}
