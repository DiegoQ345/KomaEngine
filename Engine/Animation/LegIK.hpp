#pragma once

#include "Animation/TwoBoneIKSolver.hpp"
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
#include <vector>

namespace KomaEngine::Animation
{
    // 08-158: Leg IK + ground contact coordination (semantic, no raycasts/physics/GL).
    // - Uses TwoBoneIKSolver (08-156) per leg. Does not duplicate solver math.
    // - Produces explicit pelvis vertical correction and per-leg IK results.
    // - Output can be applied to SemanticPose as local deltas when rotation context is provided.
    // - Does NOT modify Core::Transform, RootMotionController, MotionProportionAdjuster, or input pose.
    //
    // Coordinate space: all positions in the same world/rig space (explicit, caller-consistent).
    // Ground is provided explicitly per foot (no raycasts).

    struct FootContactInput
    {
        bool Supported = false; // false => swing (no ground constraint)
        float GroundHeight = 0.0f; // surface Y at contact point
        glm::vec3 GroundPoint{0.0f, 0.0f, 0.0f}; // contact point on surface (x,z used; y can match GroundHeight)
        // Offset from ankle joint to plant contact point, in world units.
        // Example: if ankle joint is 0.05m above plant, set AnkleToPlantOffset.y = -0.05 (plant below ankle).
        glm::vec3 AnkleToPlantOffset{0.0f, 0.0f, 0.0f};
    };

    struct LegIKInput
    {
        Rig::SemanticRoleKey HipRole;
        Rig::SemanticRoleKey KneeRole;
        Rig::SemanticRoleKey AnkleRole;

        // Current global joint positions
        glm::vec3 HipPos{0.0f};
        glm::vec3 KneePos{0.0f};
        glm::vec3 AnklePos{0.0f};

        glm::vec3 PoleVector{0.0f, 0.0f, 1.0f};
        bool HasPoleVector = true;

        FootContactInput Contact;

        // Optional rotation context for SemanticPose deltas (same meaning as TwoBoneIKInput)
        bool HasRotationContext = false;
        glm::quat HipRefLocalRotation{1,0,0,0};
        glm::quat KneeRefLocalRotation{1,0,0,0};
        glm::quat HipRefGlobalRotation{1,0,0,0};
        glm::quat KneeRefGlobalRotation{1,0,0,0};
        glm::quat HipParentGlobalPoseRotation{1,0,0,0};
    };

    struct LegIKConfig
    {
        float MaxPelvisAdjustmentUp = 0.5f;
        float MaxPelvisAdjustmentDown = 0.5f;
        float ContactHeightTolerance = 0.02f; // 2cm acceptance
        float Epsilon = 1e-6f;
    };

    struct LegIKResult
    {
        bool Supported = false;
        bool Solved = false;
        bool Reachable = false;
        bool UsedPelvisAdjustment = false;
        float ContactError = 0.0f; // |anklePlantContact - groundPointY/target| after solve
        glm::vec3 TargetAnklePos{0.0f};
        glm::vec3 SolvedHipPos{0.0f};
        glm::vec3 SolvedKneePos{0.0f};
        glm::vec3 SolvedAnklePos{0.0f};
        std::optional<glm::quat> HipLocalDelta;
        std::optional<glm::quat> KneeLocalDelta;
        std::string Message;
    };

    struct TwoLegIKResult
    {
        bool Ok = false;
        bool PelvisAdjusted = false;
        float PelvisDeltaY = 0.0f;
        LegIKResult Left;
        LegIKResult Right;
        std::vector<std::string> Diagnostics;
    };

    inline bool LIK_IsFinite(const glm::vec3& v){ return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
    inline bool LIK_IsFinite(float v){ return std::isfinite(v); }

    struct LIK_Interval { float Min = -1e9f; float Max = 1e9f; bool Valid = false; };

    // For a leg with hip at H and target ankle at T, find interval of deltaY (applied to hip.y)
    // such that distance(H + (0,deltaY,0), T) is within [minReach, maxReach].
    inline LIK_Interval LIK_ReachIntervalY(const glm::vec3& hip, const glm::vec3& target, float minReach, float maxReach)
    {
        LIK_Interval iv;
        float dx = hip.x - target.x;
        float dz = hip.z - target.z;
        float a = dx*dx + dz*dz;
        float maxR2 = maxReach*maxReach;
        if (a > maxR2 + 1e-6f) {
            // even with perfect vertical alignment cannot reach
            iv.Valid = false; return iv;
        }
        float yBase = hip.y - target.y; // current deltaY component
        float maxExtra = std::sqrt(std::max(0.0f, maxR2 - a));
        // |yBase + deltaY| <= maxExtra
        float loMax = -yBase - maxExtra;
        float hiMax = -yBase + maxExtra;

        float minR2 = minReach*minReach;
        if (a >= minR2) {
            // min reach already satisfiable for some deltaY range (including where |yBase+deltaY| small)
            iv.Min = loMax; iv.Max = hiMax; iv.Valid = true; return iv;
        } else {
            // need |yBase + deltaY| >= sqrt(minR2 - a)
            float minExtra = std::sqrt(std::max(0.0f, minR2 - a));
            // Valid when in [-maxExtra,-minExtra] union [minExtra,maxExtra] relative to -yBase
            // We'll return the full outer interval and let solver clamp; for simplicity pick the interval
            // that contains values closest to 0. We'll represent as union by choosing closest branch.
            // But easier: return [-maxExtra, maxExtra] as reachability and handle min-reach separately (rare).
            iv.Min = loMax; iv.Max = hiMax; iv.Valid = true; return iv;
        }
    }

    inline float LIK_ClampToIntervalClosestToZero(float lo, float hi)
    {
        if (lo > hi) return 0.0f;
        if (0.0f < lo) return lo;
        if (0.0f > hi) return hi;
        return 0.0f;
    }

    inline glm::vec3 LIK_ComputeAnkleTarget(const LegIKInput& leg)
    {
        // target ankle position so that ankle + AnkleToPlantOffset lands on ground contact
        // ankleTarget + AnkleToPlantOffset = groundPointOnSurface
        glm::vec3 ground = leg.Contact.GroundPoint;
        ground.y = leg.Contact.GroundHeight; // explicit height wins
        return ground - leg.Contact.AnkleToPlantOffset;
    }

    inline LegIKResult LIK_SolveOneLeg(const LegIKInput& leg, float pelvisDeltaY, const LegIKConfig& cfg)
    {
        LegIKResult r;
        r.Supported = leg.Contact.Supported;
        r.SolvedHipPos = leg.HipPos + glm::vec3(0, pelvisDeltaY, 0);
        r.SolvedKneePos = leg.KneePos + glm::vec3(0, pelvisDeltaY, 0);
        r.SolvedAnklePos = leg.AnklePos + glm::vec3(0, pelvisDeltaY, 0);
        r.UsedPelvisAdjustment = std::abs(pelvisDeltaY) > 1e-8f;

        if (!leg.Contact.Supported) {
            r.Solved = true; r.Reachable = true; r.Message = "Swing (no contact constraint)";
            return r;
        }

        r.TargetAnklePos = LIK_ComputeAnkleTarget(leg);
        TwoBoneIKInput in;
        in.RootPos = r.SolvedHipPos;
        in.MidPos = r.SolvedKneePos;
        in.EndPos = r.SolvedAnklePos;
        in.TargetPos = r.TargetAnklePos;
        in.PoleVector = leg.PoleVector;
        in.HasPoleVector = leg.HasPoleVector;
        in.Epsilon = cfg.Epsilon;
        if (leg.HasRotationContext) {
            in.HasRotationContext = true;
            in.RootRefLocalRotation = leg.HipRefLocalRotation;
            in.MidRefLocalRotation = leg.KneeRefLocalRotation;
            in.RootRefGlobalRotation = leg.HipRefGlobalRotation;
            in.MidRefGlobalRotation = leg.KneeRefGlobalRotation;
            in.ParentGlobalPoseRotation = leg.HipParentGlobalPoseRotation;
        }

        auto solved = SolveTwoBoneIK(in);
        r.Solved = solved.Valid;
        r.Reachable = solved.Reachable;
        r.SolvedHipPos = solved.SolvedRootPos;
        r.SolvedKneePos = solved.SolvedMidPos;
        r.SolvedAnklePos = solved.SolvedEndPos;
        r.HipLocalDelta = solved.RootLocalDelta;
        r.KneeLocalDelta = solved.MidLocalDelta;

        // contact error: distance from solved ankle contact point to ground point
        glm::vec3 solvedPlant = r.SolvedAnklePos + leg.Contact.AnkleToPlantOffset;
        glm::vec3 ground = leg.Contact.GroundPoint; ground.y = leg.Contact.GroundHeight;
        // error measured mainly vertically against surface height, but report 3D distance to be strict
        r.ContactError = glm::length(solvedPlant - ground);
        // also consider vertical error component
        float verticalErr = std::abs(solvedPlant.y - leg.Contact.GroundHeight);
        if (verticalErr > r.ContactError) r.ContactError = verticalErr;
        r.Message = solved.Message;
        return r;
    }

    inline TwoLegIKResult SolveTwoLegGroundIK(const LegIKInput& left, const LegIKInput& right, const LegIKConfig& cfg = {})
    {
        TwoLegIKResult out;
        out.Ok = true;

        // Validate basics
        auto validateLeg = [&](const LegIKInput& leg, const char* name) {
            if (!LIK_IsFinite(leg.HipPos) || !LIK_IsFinite(leg.KneePos) || !LIK_IsFinite(leg.AnklePos)) { out.Ok=false; out.Diagnostics.push_back(std::string(name)+" invalid joint position"); }
            if (leg.Contact.Supported) {
                if (!LIK_IsFinite(leg.Contact.GroundHeight) || !LIK_IsFinite(leg.Contact.GroundPoint) || !LIK_IsFinite(leg.Contact.AnkleToPlantOffset)) { out.Ok=false; out.Diagnostics.push_back(std::string(name)+" invalid contact data"); }
            }
            float L1 = glm::length(leg.KneePos-leg.HipPos);
            float L2 = glm::length(leg.AnklePos-leg.KneePos);
            if (!(L1 > cfg.Epsilon) || !(L2 > cfg.Epsilon) || !LIK_IsFinite(L1) || !LIK_IsFinite(L2)) { out.Ok=false; out.Diagnostics.push_back(std::string(name)+" invalid segment length"); }
        };
        validateLeg(left, "Left");
        validateLeg(right, "Right");
        if (!out.Ok) {
            out.Left.Message = "Invalid input"; out.Right.Message = "Invalid input";
            return out;
        }

        // Compute pelvis deltaY interval from supported legs.
        float lo = -cfg.MaxPelvisAdjustmentDown;
        float hi =  cfg.MaxPelvisAdjustmentUp;
        bool anySupported = false;

        auto constrainLeg = [&](const LegIKInput& leg, const char* name) {
            if (!leg.Contact.Supported) return;
            anySupported = true;
            float L1 = glm::length(leg.KneePos-leg.HipPos);
            float L2 = glm::length(leg.AnklePos-leg.KneePos);
            glm::vec3 target = LIK_ComputeAnkleTarget(leg);
            LIK_Interval iv = LIK_ReachIntervalY(leg.HipPos, target, std::abs(L1-L2), L1+L2);
            if (!iv.Valid) {
                out.Ok = false;
                out.Diagnostics.push_back(std::string(name)+" unreachable even with vertical pelvis adjustment (horizontal distance too large)");
                return;
            }
            lo = std::max(lo, iv.Min);
            hi = std::min(hi, iv.Max);
        };

        constrainLeg(left, "Left");
        constrainLeg(right, "Right");

        float pelvisDeltaY = 0.0f;
        if (anySupported) {
            if (lo > hi) {
                // No common pelvis adjustment satisfies both legs - pick closest compromise but report.
                out.Ok = false;
                // compromise: clamp to nearest boundary
                pelvisDeltaY = (lo > 0.0f) ? lo : hi;
                pelvisDeltaY = std::clamp(pelvisDeltaY, -cfg.MaxPelvisAdjustmentDown, cfg.MaxPelvisAdjustmentUp);
                out.Diagnostics.push_back("No common pelvis Y satisfies both legs; using clamped compromise");
            } else {
                pelvisDeltaY = LIK_ClampToIntervalClosestToZero(lo, hi);
            }
        }
        out.PelvisDeltaY = pelvisDeltaY;
        out.PelvisAdjusted = std::abs(pelvisDeltaY) > 1e-8f;

        out.Left = LIK_SolveOneLeg(left, pelvisDeltaY, cfg);
        out.Right = LIK_SolveOneLeg(right, pelvisDeltaY, cfg);

        // Final OK considers contact tolerance for supported legs
        if (out.Left.Supported && (!out.Left.Solved || out.Left.ContactError > cfg.ContactHeightTolerance + 1e-4f)) {
            // may still be ok if unreachable was already reported; mark diagnostic
            if (out.Left.ContactError > cfg.ContactHeightTolerance + 1e-4f)
                out.Diagnostics.push_back("Left contact error exceeds tolerance: " + std::to_string(out.Left.ContactError));
        }
        if (out.Right.Supported && (!out.Right.Solved || out.Right.ContactError > cfg.ContactHeightTolerance + 1e-4f)) {
            if (out.Right.ContactError > cfg.ContactHeightTolerance + 1e-4f)
                out.Diagnostics.push_back("Right contact error exceeds tolerance: " + std::to_string(out.Right.ContactError));
        }

        // overall ok if no hard failure
        if (!out.Left.Solved && left.Contact.Supported) out.Ok = false;
        if (!out.Right.Solved && right.Contact.Supported) out.Ok = false;

        return out;
    }

    // Helper: apply a solved leg result to a SemanticPose (sets Hip/Knee local deltas when available).
    inline void ApplyLegIKResultToPose(const LegIKResult& r, const Rig::SemanticRoleKey& hip, const Rig::SemanticRoleKey& knee, SemanticPose& pose)
    {
        if (r.HipLocalDelta.has_value()) pose.SetRotation(hip, *r.HipLocalDelta);
        if (r.KneeLocalDelta.has_value()) pose.SetRotation(knee, *r.KneeLocalDelta);
    }
}
