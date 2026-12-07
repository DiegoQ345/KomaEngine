#pragma once

#include "Animation/SemanticPose.hpp"
#include "Rig/SkeletonProfile.hpp"
#include "Rig/SemanticRole.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace KomaEngine::Animation
{
    // 08-156: Analytic Two-Bone IK solver over semantic chains.
    // - No bone indices, no model-specific names.
    // - Works on global positions/rotations supplied by caller.
    // - Produces solved global joint positions and optional local rotation deltas for SemanticPose.
    //
    // Chain: A (root/shoulder/hip) -> B (mid/elbow/knee) -> C (end/wrist/ankle), target T.
    // Space: all positions/vectors in the same coordinate space (global/world/rig space chosen by caller).
    //
    // Algorithm (law of cosines):
    //   L1 = |B-A|, L2 = |C-B|, d = |T-A|
    //   dClamped = clamp(d, eps, L1+L2)
    //   cosA = clamp((L1^2 + dClamped^2 - L2^2) / (2*L1*dClamped), -1, 1)
    //   cosB = clamp((L1^2 + L2^2 - dClamped^2) / (2*L1*L2), -1, 1)
    //   Place B on circle around axis (T-A) at distance from A determined by cosA,
    //   oriented by pole vector projected onto plane perpendicular to (T-A).
    //
    // Out-of-range: if d >= L1+L2 => fully extended toward T. If d <= |L1-L2| => folded toward T.
    // Degenerate: zero-length segments, target at A, parallel pole => explicit error/fallback.

    enum class TwoBoneIKStatus : std::uint8_t
    {
        Ok = 0,
        InvalidChain,
        MissingSemanticAssociation,
        AmbiguousSemanticAssociation,
        InvalidLength,
        InvalidTarget,
        InvalidPoleVector,
        DegenerateConfiguration,
        NonFinite
    };

    struct TwoBoneIKChainDef
    {
        Rig::SemanticRoleKey Root; // A (e.g. Shoulder/Hip)
        Rig::SemanticRoleKey Mid;  // B (e.g. Elbow/Knee)
        Rig::SemanticRoleKey End;  // C (e.g. Wrist/Ankle)
    };

    struct TwoBoneIKInput
    {
        // Global positions of current chain joints
        glm::vec3 RootPos{0.0f};
        glm::vec3 MidPos{0.0f};
        glm::vec3 EndPos{0.0f};
        glm::vec3 TargetPos{0.0f};
        glm::vec3 PoleVector{0.0f, 0.0f, 1.0f}; // global direction hint
        bool HasPoleVector = false;

        // Optional reference/pose rotations for SemanticPose delta output
        glm::quat RootRefLocalRotation{1,0,0,0};
        glm::quat MidRefLocalRotation{1,0,0,0};
        glm::quat RootRefGlobalRotation{1,0,0,0};
        glm::quat MidRefGlobalRotation{1,0,0,0};
        glm::quat ParentGlobalPoseRotation{1,0,0,0};
        bool HasRotationContext = false;

        float Epsilon = 1e-6f;
    };

    struct TwoBoneIKResult
    {
        TwoBoneIKStatus Status = TwoBoneIKStatus::Ok;
        bool Valid = false;
        bool Reachable = false;
        bool ClampedToMaxReach = false;
        bool ClampedToMinReach = false;
        bool UsedPoleFallback = false;

        glm::vec3 SolvedRootPos{0.0f};
        glm::vec3 SolvedMidPos{0.0f};
        glm::vec3 SolvedEndPos{0.0f};

        float Length1 = 0.0f; // |B-A|
        float Length2 = 0.0f; // |C-B|
        float TargetDistance = 0.0f; // |T-A|
        float EffectiveDistance = 0.0f;
        float MaxReach = 0.0f;
        float EndEffectorError = 0.0f; // |SolvedEnd - Target|

        // Optional local deltas for SemanticPose (root/mid) when rotation context provided
        std::optional<glm::quat> RootLocalDelta;
        std::optional<glm::quat> MidLocalDelta;

        std::string Message;
    };

    inline bool TB_IsFinite(const glm::vec3& v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
    inline bool TB_IsFinite(const glm::quat& q) { return std::isfinite(q.w)&&std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z); }
    inline bool TB_IsNorm(const glm::quat& q) { if(!TB_IsFinite(q)) return false; float l=glm::length(q); return std::isfinite(l)&&l>1e-6f; }
    inline glm::quat TB_N(const glm::quat& q) { return glm::normalize(q); }

    inline glm::vec3 TB_SafeNormalize(const glm::vec3& v, const glm::vec3& fallback, bool& ok)
    {
        float l = glm::length(v);
        if (!std::isfinite(l) || l <= 1e-8f) { ok = false; return fallback; }
        ok = true;
        return v / l;
    }

    // Build an orthonormal basis perpendicular to dir (dir must be unit).
    inline void TB_BuildPerpBasis(const glm::vec3& dir, glm::vec3& outU, glm::vec3& outV)
    {
        glm::vec3 ref = (std::abs(dir.y) < 0.99f) ? glm::vec3(0,1,0) : glm::vec3(1,0,0);
        outU = ref - dir * glm::dot(ref, dir);
        float lu = glm::length(outU);
        if (lu <= 1e-8f) {
            ref = glm::vec3(0,0,1);
            outU = ref - dir * glm::dot(ref, dir);
            lu = glm::length(outU);
        }
        outU = (lu > 1e-8f) ? (outU / lu) : glm::vec3(1,0,0);
        outV = glm::cross(dir, outU);
        float lv = glm::length(outV);
        outV = (lv > 1e-8f) ? (outV / lv) : glm::vec3(0,0,1);
    }

    // Compute rotation that maps vector 'fromDir' to 'toDir' (both in same space).
    inline glm::quat TB_RotationBetween(const glm::vec3& fromDir, const glm::vec3& toDir)
    {
        glm::vec3 from = fromDir; glm::vec3 to = toDir;
        float lf = glm::length(from); float lt = glm::length(to);
        if (lf <= 1e-8f || lt <= 1e-8f) return glm::quat(1,0,0,0);
        from /= lf; to /= lt;
        float cosT = glm::clamp(glm::dot(from,to), -1.0f, 1.0f);
        if (cosT >= 1.0f - 1e-6f) return glm::quat(1,0,0,0);
        if (cosT <= -1.0f + 1e-6f) {
            glm::vec3 axis = glm::cross(glm::vec3(1,0,0), from);
            if (glm::length(axis) < 1e-6f) axis = glm::cross(glm::vec3(0,1,0), from);
            axis = glm::normalize(axis);
            return glm::angleAxis(3.14159265358979323846f, axis);
        }
        glm::vec3 axis = glm::cross(from, to);
        float s = std::sqrt((1.0f + cosT) * 2.0f);
        float invs = 1.0f / s;
        return glm::normalize(glm::quat(s*0.5f, axis.x*invs, axis.y*invs, axis.z*invs));
    }

    inline TwoBoneIKResult SolveTwoBoneIK(const TwoBoneIKInput& in)
    {
        TwoBoneIKResult r;
        r.SolvedRootPos = in.RootPos;
        r.SolvedMidPos = in.MidPos;
        r.SolvedEndPos = in.EndPos;

        if (!TB_IsFinite(in.RootPos) || !TB_IsFinite(in.MidPos) || !TB_IsFinite(in.EndPos) || !TB_IsFinite(in.TargetPos)) {
            r.Status = TwoBoneIKStatus::NonFinite; r.Message = "Non-finite input position/target"; return r;
        }
        if (in.HasPoleVector && !TB_IsFinite(in.PoleVector)) {
            r.Status = TwoBoneIKStatus::InvalidPoleVector; r.Message = "Non-finite pole vector"; return r;
        }

        const glm::vec3 v1 = in.MidPos - in.RootPos;
        const glm::vec3 v2 = in.EndPos - in.MidPos;
        const float L1 = glm::length(v1);
        const float L2 = glm::length(v2);
        r.Length1 = L1; r.Length2 = L2; r.MaxReach = L1 + L2;
        if (!std::isfinite(L1) || !std::isfinite(L2) || L1 <= in.Epsilon || L2 <= in.Epsilon) {
            r.Status = TwoBoneIKStatus::InvalidLength; r.Message = "Invalid segment length (zero/non-finite)"; return r;
        }

        glm::vec3 toTarget = in.TargetPos - in.RootPos;
        const float d = glm::length(toTarget);
        r.TargetDistance = d;
        if (!std::isfinite(d)) { r.Status = TwoBoneIKStatus::NonFinite; r.Message = "Non-finite target distance"; return r; }

        const float minReach = std::abs(L1 - L2);
        float dClamped = d;
        if (d <= in.Epsilon) {
            // Target at root: extend in current direction of root->mid (or fallback)
            dClamped = minReach + in.Epsilon;
            r.ClampedToMinReach = true;
            r.Reachable = false;
        } else if (d > L1 + L2) {
            dClamped = L1 + L2;
            r.ClampedToMaxReach = true;
            r.Reachable = false;
        } else if (d < minReach) {
            dClamped = minReach;
            r.ClampedToMinReach = true;
            r.Reachable = false;
        } else {
            r.Reachable = true;
        }
        r.EffectiveDistance = dClamped;

        // Direction from root to target
        glm::vec3 dir;
        bool dirOk = false;
        if (d > in.Epsilon) {
            dir = TB_SafeNormalize(toTarget, glm::vec3(0,1,0), dirOk);
        }
        if (!dirOk) {
            // fallback: use current chain direction
            dir = TB_SafeNormalize(v1, glm::vec3(0,1,0), dirOk);
            if (!dirOk) dir = glm::vec3(0,1,0);
        }

        // Determine bend plane normal from pole vector
        glm::vec3 pole = in.PoleVector;
        if (!in.HasPoleVector || glm::length(pole) <= in.Epsilon) {
            // fallback pole: use current mid offset from root-target axis
            glm::vec3 curMid = in.MidPos - in.RootPos;
            glm::vec3 proj = curMid - dir * glm::dot(curMid, dir);
            if (glm::length(proj) > in.Epsilon) pole = proj;
            else { TB_BuildPerpBasis(dir, pole, proj); r.UsedPoleFallback = true; }
        }
        // Project pole onto plane perpendicular to dir
        glm::vec3 poleProj = pole - dir * glm::dot(pole, dir);
        if (glm::length(poleProj) <= in.Epsilon) {
            // pole parallel to dir: fallback
            glm::vec3 curMid = in.MidPos - in.RootPos;
            poleProj = curMid - dir * glm::dot(curMid, dir);
            if (glm::length(poleProj) <= in.Epsilon) {
                glm::vec3 u,v; TB_BuildPerpBasis(dir,u,v); poleProj = u; r.UsedPoleFallback = true;
            } else {
                r.UsedPoleFallback = true;
            }
        }
        bool poleOk=false;
        glm::vec3 bendDir = TB_SafeNormalize(poleProj, glm::vec3(0,0,1), poleOk);
        if (!poleOk) { glm::vec3 u,v; TB_BuildPerpBasis(dir,u,v); bendDir=u; r.UsedPoleFallback=true; }

        // Law of cosines
        const float cosA = std::clamp((L1*L1 + dClamped*dClamped - L2*L2) / (2.0f * L1 * dClamped), -1.0f, 1.0f);
        const float sinA = std::sqrt(std::max(0.0f, 1.0f - cosA*cosA));
        // Position of mid: along dir by L1*cosA, plus bendDir by L1*sinA
        glm::vec3 midSolved = in.RootPos + dir * (L1 * cosA) + bendDir * (L1 * sinA);
        glm::vec3 endSolved = in.RootPos + dir * dClamped; // on the root->target line at clamped distance

        // If not clamped at max/min but within range, end should be at target (dClamped==d)
        if (r.Reachable) endSolved = in.RootPos + dir * dClamped;
        if (r.ClampedToMaxReach) endSolved = in.RootPos + dir * dClamped;
        if (r.ClampedToMinReach) {
            // fold: end goes toward target direction but at minReach
            endSolved = in.RootPos + dir * dClamped;
            // recompute mid for folded case
            // For min reach, elbow angle near 0/180 depending; use same formula with dClamped=minReach
            // midSolved already computed with cosA,sinA using dClamped
        }

        if (!TB_IsFinite(midSolved) || !TB_IsFinite(endSolved)) {
            r.Status = TwoBoneIKStatus::NonFinite; r.Message = "Solver produced non-finite result"; return r;
        }

        r.SolvedMidPos = midSolved;
        r.SolvedEndPos = endSolved;
        r.EndEffectorError = glm::length(endSolved - in.TargetPos);
        r.Valid = true;
        r.Status = TwoBoneIKStatus::Ok;
        r.Message = r.Reachable ? "Solved" : (r.ClampedToMaxReach ? "Clamped to max reach" : "Clamped to min reach");

        // Optional rotation deltas for SemanticPose
        if (in.HasRotationContext) {
            // Root segment rotation: map old direction (root->mid) to new (root->midSolved)
            glm::vec3 oldDir1 = v1 / L1;
            glm::vec3 newDir1 = midSolved - in.RootPos;
            float nl1 = glm::length(newDir1);
            glm::vec3 oldDir2 = v2 / L2;
            glm::vec3 newDir2 = endSolved - midSolved;
            float nl2 = glm::length(newDir2);
            if (nl1 > in.Epsilon && nl2 > in.Epsilon && TB_IsNorm(in.RootRefGlobalRotation) && TB_IsNorm(in.MidRefGlobalRotation) && TB_IsNorm(in.ParentGlobalPoseRotation) && TB_IsNorm(in.RootRefLocalRotation) && TB_IsNorm(in.MidRefLocalRotation)) {
                newDir1 /= nl1; newDir2 /= nl2;
                glm::quat deltaGlobal1 = TB_RotationBetween(oldDir1, newDir1);
                glm::quat newRootGlobal = TB_N(deltaGlobal1 * TB_N(in.RootRefGlobalRotation));
                glm::quat newRootLocal = TB_N(glm::inverse(TB_N(in.ParentGlobalPoseRotation)) * newRootGlobal);
                r.RootLocalDelta = TB_N(glm::inverse(TB_N(in.RootRefLocalRotation)) * newRootLocal);

                // Mid segment: parent is solved root global
                glm::quat deltaGlobal2 = TB_RotationBetween(oldDir2, newDir2);
                glm::quat newMidGlobal = TB_N(deltaGlobal2 * TB_N(in.MidRefGlobalRotation));
                glm::quat newMidLocal = TB_N(glm::inverse(newRootGlobal) * newMidGlobal);
                r.MidLocalDelta = TB_N(glm::inverse(TB_N(in.MidRefLocalRotation)) * newMidLocal);
            }
        }

        return r;
    }

    // Semantic chain resolution helper (validates chain definition against SkeletonProfile).
    struct ResolvedTwoBoneChain
    {
        bool Ok = false;
        std::string Error;
        Rig::BoneRef RootBone;
        Rig::BoneRef MidBone;
        Rig::BoneRef EndBone;
    };

    inline ResolvedTwoBoneChain ResolveTwoBoneChainFromProfile(
        const Rig::SkeletonProfile& profile,
        const Rig::SemanticRoleKey& root,
        const Rig::SemanticRoleKey& mid,
        const Rig::SemanticRoleKey& end)
    {
        ResolvedTwoBoneChain out;
        if (!root.IsValid() || !mid.IsValid() || !end.IsValid()) { out.Error = "Invalid semantic role key"; return out; }
        if (root.Lat != mid.Lat || mid.Lat != end.Lat) { out.Error = "Laterality mismatch in chain"; return out; }

        const auto* r = profile.FindSemanticAssociation(root);
        const auto* m = profile.FindSemanticAssociation(mid);
        const auto* e = profile.FindSemanticAssociation(end);
        if (!r) { out.Error = "Missing semantic association: root"; return out; }
        if (!m) { out.Error = "Missing semantic association: mid"; return out; }
        if (!e) { out.Error = "Missing semantic association: end"; return out; }

        // Uniqueness: ensure no other association exists for same key (profile already enforces, but be explicit)
        auto rAll = profile.FindSemanticAssociationsByRoleAndLaterality(root.Role, root.Lat);
        auto mAll = profile.FindSemanticAssociationsByRoleAndLaterality(mid.Role, mid.Lat);
        auto eAll = profile.FindSemanticAssociationsByRoleAndLaterality(end.Role, end.Lat);
        auto countKey = [](const auto& list, const Rig::SemanticRoleKey& k){ size_t n=0; for(auto*a:list) if(a->Key==k) ++n; return n; };
        if (countKey(rAll, root) != 1) { out.Error = "Ambiguous semantic association: root"; return out; }
        if (countKey(mAll, mid) != 1) { out.Error = "Ambiguous semantic association: mid"; return out; }
        if (countKey(eAll, end) != 1) { out.Error = "Ambiguous semantic association: end"; return out; }

        if (!r->Bone.IsValid() || !m->Bone.IsValid() || !e->Bone.IsValid()) { out.Error = "Invalid BoneRef in association"; return out; }

        // Hierarchy connectivity: mid must be descendant of root; end descendant of mid.
        if (!Rig::DeformationChainRules::IsStrictDescendantOf(m->Bone, r->Bone)) { out.Error = "Mid is not a descendant of root"; return out; }
        if (!Rig::DeformationChainRules::IsStrictDescendantOf(e->Bone, m->Bone)) { out.Error = "End is not a descendant of mid"; return out; }

        out.Ok = true;
        out.RootBone = r->Bone;
        out.MidBone = m->Bone;
        out.EndBone = e->Bone;
        return out;
    }
}
