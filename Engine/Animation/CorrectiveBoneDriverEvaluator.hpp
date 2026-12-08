#pragma once

#include "Animation/DeformableRigPose.hpp"
#include "Animation/ReferencePose.hpp"
#include "Animation/SemanticPose.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Rig/CorrectiveBoneDriver.hpp"
#include "Rig/SkeletonProfile.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cmath>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace KomaEngine::Animation
{
    struct CorrectiveBoneApplyDiagnostic
    {
        std::string DriverId;
        std::string Message;
        bool IsError = false;
    };

    struct CorrectiveBoneApplyResult
    {
        std::size_t AppliedCount = 0;
        std::vector<CorrectiveBoneApplyDiagnostic> Diagnostics;
    };

    namespace CorrectiveDetail
    {
        inline bool IsFiniteQuat(const glm::quat& q)
        {
            return std::isfinite(q.w)&&std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z) && glm::length(q) > 1e-8f;
        }
        inline glm::quat SafeNormalize(const glm::quat& q)
        {
            float len = glm::length(q);
            if (!std::isfinite(len) || len <= 1e-8f) return glm::quat(1,0,0,0);
            return q / len;
        }
        inline glm::quat SlerpShortest(const glm::quat& a, const glm::quat& b, float t)
        {
            glm::quat qa = SafeNormalize(a);
            glm::quat qb = SafeNormalize(b);
            if (glm::dot(qa,qb) < 0.0f) qb = glm::quat(-qb.w,-qb.x,-qb.y,-qb.z);
            return SafeNormalize(glm::slerp(qa, qb, std::clamp(t, 0.0f, 1.0f)));
        }

        // Signed twist angle (degrees) of q around axisUnit. axisUnit must be normalized.
        inline float SignedTwistAngleDegrees(const glm::quat& qIn, const glm::vec3& axisUnit)
        {
            glm::quat q = SafeNormalize(qIn);
            glm::vec3 v(q.x,q.y,q.z);
            float proj = glm::dot(v, axisUnit);
            glm::vec3 twistVec = axisUnit * proj;
            glm::quat twist(q.w, twistVec.x, twistVec.y, twistVec.z);
            if (glm::dot(twist, q) < 0.0f) twist = glm::quat(-twist.w, -twist.x, -twist.y, -twist.z);
            float tlen = glm::length(twist);
            if (!std::isfinite(tlen) || tlen <= 1e-8f) return 0.0f;
            twist = twist / tlen;
            glm::vec3 tv(twist.x, twist.y, twist.z);
            float s = glm::dot(tv, axisUnit);
            float angle = 2.0f * std::atan2(s, twist.w);
            // normalize [-pi,pi]
            const float pi = 3.14159265358979323846f;
            if (angle > pi) angle -= 2.0f*pi;
            if (angle < -pi) angle += 2.0f*pi;
            return glm::degrees(angle);
        }

        struct ResolvedNodeIdx { std::size_t NodeIndex = KomaEngine::kInvalidModelNodeIndex; std::size_t MatchCount = 0; };
        inline ResolvedNodeIdx ResolveBoneRefNodeIndex(const Model& model, const Rig::BoneRef& boneRef)
        {
            ResolvedNodeIdx out;
            if (!boneRef.IsValid()) return out;
            std::vector<std::string> currentPath;
            std::size_t dfsIndex = 0;
            std::function<void(const ModelNode&)> visit = [&](const ModelNode& node)
            {
                currentPath.push_back(node.Name);
                if (currentPath == boneRef.PathSegments) { ++out.MatchCount; if (out.MatchCount == 1) out.NodeIndex = dfsIndex; }
                ++dfsIndex;
                for (const auto& child : node.Children) visit(child);
                currentPath.pop_back();
            };
            visit(model.RootNode);
            if (out.MatchCount != 1) out.NodeIndex = KomaEngine::kInvalidModelNodeIndex;
            return out;
        }

        inline glm::mat4 ComposeTRSLocal(const glm::vec3& t, const glm::quat& r, const glm::vec3& s)
        {
            return glm::translate(glm::mat4(1.0f), t) * glm::mat4_cast(glm::normalize(r)) * glm::scale(glm::mat4(1.0f), s);
        }
    }

    // Applies corrective bone drivers. Always derives from ReferencePose locals (no accumulation).
    // Safe to call repeatedly (idempotent for same inputs): it overwrites corrective bone locals from reference.
    inline CorrectiveBoneApplyResult ApplyCorrectiveBoneDrivers(
        const Rig::SkeletonProfile& profile,
        const ReferencePose& referencePose,
        const Model& model,
        const SemanticPose& semanticPose,
        DeformableRigPose& pose)
    {
        CorrectiveBoneApplyResult result;
        if (!pose.Valid) return result;
        (void)referencePose; // pose already contains reference locals

        for (const auto& drv : profile.CorrectiveBoneDrivers)
        {
            if (!drv.Enabled) continue;
            if (drv.Id.empty() || !drv.CorrectiveBone.IsValid() || !drv.DriverRole.IsValid())
            {
                result.Diagnostics.push_back({drv.Id, "invalid driver config (id/bone/role)", true});
                continue;
            }
            if (!Rig::CorrectiveDriverRules::IsValidCurve(drv.Curve))
            {
                result.Diagnostics.push_back({drv.Id, "invalid curve (need >=2 sorted points, finite, weight in [0,1])", true});
                continue;
            }
            if (!CorrectiveDetail::IsFiniteQuat(drv.MaxRotationDelta))
            {
                result.Diagnostics.push_back({drv.Id, "invalid max rotation delta", true});
                continue;
            }
            const float axisLen = glm::length(drv.MeasurementAxisLocal);
            if (!std::isfinite(axisLen) || axisLen <= 1e-6f)
            {
                result.Diagnostics.push_back({drv.Id, "invalid measurement axis", true});
                continue;
            }
            const glm::vec3 axis = drv.MeasurementAxisLocal / axisLen;

            // Driver role delta from semantic pose
            const auto q = semanticPose.GetRotation(drv.DriverRole);
            if (q.Status != SemanticPoseRoleStatus::Found || q.LocalDelta == nullptr || !CorrectiveDetail::IsFiniteQuat(*q.LocalDelta))
            {
                // No driver delta -> treat as neutral (identity) angle 0.
                // Still apply identity so repeated evals are stable.
            }

            glm::quat driverDelta = glm::quat(1,0,0,0);
            if (q.Status == SemanticPoseRoleStatus::Found && q.LocalDelta != nullptr && CorrectiveDetail::IsFiniteQuat(*q.LocalDelta))
                driverDelta = CorrectiveDetail::SafeNormalize(*q.LocalDelta);

            // Measure signed angle around configured axis (distinguishes relevant movement).
            const float angleDeg = CorrectiveDetail::SignedTwistAngleDegrees(driverDelta, axis);
            const float weight = Rig::CorrectiveDriverRules::EvaluateCurve(drv.Curve, angleDeg);

            // Resolve corrective bone node
            const auto resolved = CorrectiveDetail::ResolveBoneRefNodeIndex(model, drv.CorrectiveBone);
            if (resolved.MatchCount != 1 || !pose.IsValidNodeIndex(resolved.NodeIndex))
            {
                result.Diagnostics.push_back({drv.Id, "corrective bone not resolved/ambiguous", true});
                continue;
            }

            // Always start from reference local (no accumulation).
            const glm::mat4& refLocal = pose.ReferenceLocalTransforms[resolved.NodeIndex];
            glm::vec3 t{0,0,0}; glm::quat rRef{1,0,0,0}; glm::vec3 s{1,1,1};
            if (!ReferencePose::DecomposeLocalTransformTRS(refLocal, t, rRef, s) || !CorrectiveDetail::IsFiniteQuat(rRef))
            {
                result.Diagnostics.push_back({drv.Id, "corrective bone reference not decomposable", true});
                continue;
            }

            const glm::quat correctiveDelta = CorrectiveDetail::SlerpShortest(glm::quat(1,0,0,0), drv.MaxRotationDelta, weight);
            const glm::quat resultR = CorrectiveDetail::SafeNormalize(CorrectiveDetail::SafeNormalize(rRef) * correctiveDelta);
            if (!CorrectiveDetail::IsFiniteQuat(resultR))
            {
                result.Diagnostics.push_back({drv.Id, "result rotation invalid", true});
                continue;
            }

            pose.LocalTransforms[resolved.NodeIndex] = CorrectiveDetail::ComposeTRSLocal(t, resultR, s);
            ++result.AppliedCount;
        }

        return result;
    }
}
