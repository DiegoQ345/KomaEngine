#pragma once

#include "Animation/CorrectiveBoneDriverEvaluator.hpp"
#include "Animation/DeformableRigPose.hpp"
#include "Animation/ReferencePose.hpp"
#include "Animation/SemanticPose.hpp"
#include "Animation/TwistDistribution.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Assets/Skeleton.hpp"
#include "Rig/SkeletonProfile.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <functional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace KomaEngine::Animation
{
    // 08-164: Applies a SemanticPose (role-keyed local deltas) to a rig hierarchy, producing a DeformableRigPose.
    //
    // - Resolves SemanticRoleKey -> BoneRef -> model node (NodeTable DFS index) via SkeletonProfile.
    // - Uses ReferencePose local transforms as the base/reference (NOT bind pose when reference differs).
    // - Rotation convention (SemanticPose): QposeLocal = QreferenceLocal * Qdelta.
    // - Composes TRS as ReferencePose does: T * R * S (local).
    // - Does NOT mutate ReferencePose, SemanticPose, SkeletonProfile, or Model.
    // - Roles that are missing/ambiguous/unresolved/non-decomposable are reported and left unchanged.
    // - Hierarchy propagation is implicit: locals are changed only for resolved target nodes; globals are
    //   obtained by composing parent chain over the resulting locals (DeformableRigPose::TryGetGlobalTransform).

    struct SemanticPoseApplyDiagnostic
    {
        Rig::SemanticRoleKey Role;
        std::string Message;
    };

    struct SemanticPoseApplyOptions
    {
        bool EnableTwistDistribution = true;
        bool EnableCorrectiveBoneDrivers = true;
    };

    struct SemanticPoseApplyResult
    {
        DeformableRigPose Pose;
        std::vector<Rig::SemanticRoleKey> UnresolvedRoles;
        std::vector<SemanticPoseApplyDiagnostic> Diagnostics;
        std::size_t AppliedRotationCount = 0;
        std::size_t TwistDistributedNodeCount = 0;
        std::size_t CorrectiveBonesAppliedCount = 0;
        bool Ok = false; // false = fatal structural/input error

        bool HasUnresolvedRole(const Rig::SemanticRoleKey& key) const
        {
            for (const auto& r : UnresolvedRoles) if (r == key) return true;
            return false;
        }
    };

    namespace Detail
    {
        inline bool IsFiniteMat4(const glm::mat4& m)
        {
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r)
                    if (!std::isfinite(m[c][r])) return false;
            return true;
        }
        inline bool IsFiniteVec3v(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
        inline bool IsFiniteQuatv(const glm::quat& q)
        {
            return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && glm::length(q) > 1e-8f;
        }
        inline bool IsValidNodeIdx(std::size_t idx, std::size_t count)
        {
            return idx != KomaEngine::kInvalidModelNodeIndex && idx < count;
        }

        struct ResolvedNodeIdx
        {
            std::size_t NodeIndex = KomaEngine::kInvalidModelNodeIndex;
            std::size_t MatchCount = 0;
        };

        // Resolve BoneRef by exact hierarchical path match against Model RootNode DFS order.
        inline ResolvedNodeIdx ResolveBoneRefNodeIndex(const Model& model, const Rig::BoneRef& boneRef)
        {
            ResolvedNodeIdx out;
            if (!boneRef.IsValid()) return out;
            std::vector<std::string> currentPath;
            std::size_t dfsIndex = 0;
            std::function<void(const ModelNode&)> visit = [&](const ModelNode& node)
            {
                currentPath.push_back(node.Name);
                if (currentPath == boneRef.PathSegments)
                {
                    ++out.MatchCount;
                    if (out.MatchCount == 1) out.NodeIndex = dfsIndex;
                }
                ++dfsIndex;
                for (const auto& child : node.Children)
                    visit(child);
                currentPath.pop_back();
            };
            visit(model.RootNode);
            if (out.MatchCount != 1)
                out.NodeIndex = KomaEngine::kInvalidModelNodeIndex;
            return out;
        }

        inline glm::mat4 ComposeTRSLocal(const glm::vec3& t, const glm::quat& r, const glm::vec3& s)
        {
            const glm::mat4 T = glm::translate(glm::mat4(1.0f), t);
            const glm::mat4 R = glm::mat4_cast(glm::normalize(r));
            const glm::mat4 S = glm::scale(glm::mat4(1.0f), s);
            return T * R * S;
        }
    }

    inline SemanticPoseApplyResult ApplySemanticPoseToRig(
        const Rig::SkeletonProfile& profile,
        const ReferencePose& referencePose,
        const Model& model,
        const SemanticPose& semanticPose,
        const SemanticPoseApplyOptions& options = {})
    {
        SemanticPoseApplyResult result;

        auto poseOpt = DeformableRigPose::BuildFromReferencePose(model, referencePose);
        if (!poseOpt.has_value())
        {
            result.Ok = false;
            return result;
        }
        result.Pose = std::move(*poseOpt);
        result.Ok = true;

        // Validate input pose (non-fatal for whole apply; invalid keys/values reported per role)
        const auto poseValidation = semanticPose.Validate();
        if (!poseValidation.Ok())
        {
            // Report but continue applying valid role rotations that can be resolved.
            result.Diagnostics.push_back({{}, "SemanticPose has validation errors; invalid entries will be skipped"});
        }

        struct AppliedRoleDelta
        {
            Rig::SemanticRoleKey Role;
            std::size_t NodeIndex = KomaEngine::kInvalidModelNodeIndex;
            glm::quat Delta{1,0,0,0};
        };
        std::vector<AppliedRoleDelta> applied;

        // Resolve and apply role rotations.
        for (const Rig::SemanticBoneAssociation& assoc : profile.SemanticAssociations)
        {
            const Rig::SemanticRoleKey& roleKey = assoc.Key;
            if (!roleKey.IsValid())
            {
                result.UnresolvedRoles.push_back(roleKey);
                result.Diagnostics.push_back({roleKey, "invalid semantic role key"});
                continue;
            }

            // Only apply if the SemanticPose provides a rotation delta for this role.
            const auto q = semanticPose.GetRotation(roleKey);
            if (q.Status == SemanticPoseRoleStatus::InvalidKey)
            {
                result.UnresolvedRoles.push_back(roleKey);
                result.Diagnostics.push_back({roleKey, "invalid semantic role key in pose query"});
                continue;
            }
            if (q.Status == SemanticPoseRoleStatus::NotPresent)
            {
                // No delta provided for this role: leave reference local unchanged (not an error).
                continue;
            }
            if (q.LocalDelta == nullptr || !Detail::IsFiniteQuatv(*q.LocalDelta))
            {
                result.UnresolvedRoles.push_back(roleKey);
                result.Diagnostics.push_back({roleKey, "rotation delta is invalid"});
                continue;
            }

            const Detail::ResolvedNodeIdx resolved = Detail::ResolveBoneRefNodeIndex(model, assoc.Bone);
            if (resolved.MatchCount == 0)
            {
                result.UnresolvedRoles.push_back(roleKey);
                result.Diagnostics.push_back({roleKey, "bone ref did not resolve to a model node"});
                continue;
            }
            if (resolved.MatchCount > 1)
            {
                result.UnresolvedRoles.push_back(roleKey);
                result.Diagnostics.push_back({roleKey, "bone ref resolution ambiguous (multiple matches)"});
                continue;
            }
            if (!Detail::IsValidNodeIdx(resolved.NodeIndex, result.Pose.LocalTransforms.size()))
            {
                result.UnresolvedRoles.push_back(roleKey);
                result.Diagnostics.push_back({roleKey, "resolved node index invalid"});
                continue;
            }

            const glm::mat4& refLocal = result.Pose.ReferenceLocalTransforms[resolved.NodeIndex];
            if (!Detail::IsFiniteMat4(refLocal))
            {
                result.UnresolvedRoles.push_back(roleKey);
                result.Diagnostics.push_back({roleKey, "reference local matrix is non-finite"});
                continue;
            }

            glm::vec3 refT{0.0f};
            glm::quat refR{1.0f, 0.0f, 0.0f, 0.0f};
            glm::vec3 refS{1.0f};
            if (!ReferencePose::DecomposeLocalTransformTRS(refLocal, refT, refR, refS))
            {
                result.UnresolvedRoles.push_back(roleKey);
                result.Diagnostics.push_back({roleKey, "reference local transform is not decomposable to TRS"});
                continue;
            }
            if (!Detail::IsFiniteQuatv(refR) || !Detail::IsFiniteVec3v(refT) || !Detail::IsFiniteVec3v(refS))
            {
                result.UnresolvedRoles.push_back(roleKey);
                result.Diagnostics.push_back({roleKey, "reference TRS components invalid"});
                continue;
            }

            // Convention: Qresult = Qreference * Qdelta (local space, post-multiply).
            const glm::quat resultR = ApplySemanticLocalDelta(refR, *q.LocalDelta);
            if (!Detail::IsFiniteQuatv(resultR))
            {
                result.UnresolvedRoles.push_back(roleKey);
                result.Diagnostics.push_back({roleKey, "result rotation is invalid"});
                continue;
            }

            // Positions/scales: SemanticPose currently defines per-role rotation deltas only.
            // Reference T/S are preserved (identity for those components) per established TRS convention.
            const glm::mat4 composed = Detail::ComposeTRSLocal(refT, resultR, refS);
            if (!Detail::IsFiniteMat4(composed))
            {
                result.UnresolvedRoles.push_back(roleKey);
                result.Diagnostics.push_back({roleKey, "composed local matrix is non-finite"});
                continue;
            }

            result.Pose.LocalTransforms[resolved.NodeIndex] = composed;
            ++result.AppliedRotationCount;
            applied.push_back({roleKey, resolved.NodeIndex, *q.LocalDelta});
        }

        // 08-166: Optional twist distribution (second pass so it doesn't conflict with later role applications).
        // When twist auxiliaries exist for a segment starting at this node, swing stays on main bone and twist
        // is distributed to twist bones by configured weights. If no twist bones/config, behavior unchanged.
        if (options.EnableTwistDistribution)
        {
            for (const auto& a : applied)
            {
                auto twistRes = ApplyTwistDistributionForResolvedNode(profile, model, result.Pose, a.NodeIndex, a.Delta);
                if (twistRes.Applied)
                    ++result.TwistDistributedNodeCount;
                for (const auto& td : twistRes.Diagnostics)
                    result.Diagnostics.push_back({a.Role, td.Message});
            }
        }

        // 08-167: Corrective bone drivers (after semantic application + twist). Always derived from ReferencePose,
        // never accumulated. Disabled/invalid configs produce diagnostics and are skipped.
        if (options.EnableCorrectiveBoneDrivers)
        {
            auto corr = ApplyCorrectiveBoneDrivers(profile, referencePose, model, semanticPose, result.Pose);
            result.CorrectiveBonesAppliedCount = corr.AppliedCount;
            for (const auto& d : corr.Diagnostics)
                result.Diagnostics.push_back({{}, d.DriverId + ": " + d.Message});
        }

        // Note: SemanticPose.Root() position/rotation/bodyScale are semantic root/body controls (not per-role bone
        // local deltas). They are not auto-mapped to arbitrary nodes here to avoid inventing conventions.
        // A caller may apply them explicitly to a designated root node if/when a role/mapping is defined.

        return result;
    }
}
