#pragma once

#include "Animation/DeformableRigPose.hpp"
#include "Animation/ReferencePose.hpp"
#include "Animation/SemanticPose.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Rig/DeformationChain.hpp"
#include "Rig/SkeletonProfile.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace KomaEngine::Animation
{
    struct TwistDistributionDiagnostic
    {
        std::string Message;
        bool IsError = false;
    };

    struct TwistDistributionResult
    {
        bool Applied = false; // any twist distribution applied
        std::vector<TwistDistributionDiagnostic> Diagnostics;
    };

    namespace TwistDetail
    {
        inline bool IsFiniteQuat(const glm::quat& q)
        {
            return std::isfinite(q.w)&&std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z) && glm::length(q) > 1e-8f;
        }
        inline bool IsFiniteVec3(const glm::vec3& v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
        inline bool IsFiniteMat4(const glm::mat4& m)
        {
            for(int c=0;c<4;++c) for(int r=0;r<4;++r) if(!std::isfinite(m[c][r])) return false; return true;
        }

        inline glm::quat SafeNormalize(const glm::quat& q)
        {
            float len = glm::length(q);
            if (!std::isfinite(len) || len <= 1e-8f) return glm::quat(1,0,0,0);
            return q / len;
        }

        // Swing-twist decomposition around axis (unit, in same space as q).
        // Returns twist and swing such that q = swing * twist.
        inline void DecomposeSwingTwist(const glm::quat& qIn, const glm::vec3& axisUnit,
                                        glm::quat& outSwing, glm::quat& outTwist)
        {
            glm::quat q = SafeNormalize(qIn);
            glm::vec3 v(q.x, q.y, q.z);
            float proj = glm::dot(v, axisUnit);
            glm::vec3 twistVec = axisUnit * proj;
            glm::quat twist(q.w, twistVec.x, twistVec.y, twistVec.z);
            // Keep same hemisphere as q for stability.
            if (glm::dot(twist, q) < 0.0f) twist = glm::quat(-twist.w, -twist.x, -twist.y, -twist.z);
            float tlen = glm::length(twist);
            if (!std::isfinite(tlen) || tlen <= 1e-8f)
            {
                // No meaningful twist component.
                outTwist = glm::quat(1,0,0,0);
                outSwing = q;
                return;
            }
            outTwist = twist / tlen;
            outSwing = SafeNormalize(q * glm::inverse(outTwist));
            // Numerical guard: ensure swing*twist reconstructs q (hemisphere)
            glm::quat recon = SafeNormalize(outSwing * outTwist);
            if (glm::dot(recon, q) < 0.0f) outSwing = glm::quat(-outSwing.w, -outSwing.x, -outSwing.y, -outSwing.z);
        }

        inline float TwistAngleRadians(const glm::quat& twist, const glm::vec3& axisUnit)
        {
            glm::quat t = SafeNormalize(twist);
            // angle around axis: 2*atan2(dot(v,axis), w) but keep sign
            glm::vec3 v(t.x, t.y, t.z);
            float s = glm::dot(v, axisUnit);
            float angle = 2.0f * std::atan2(s, t.w);
            // normalize to [-pi,pi]
            if (angle > 3.14159265358979323846f) angle -= 2.0f * 3.14159265358979323846f;
            if (angle < -3.14159265358979323846f) angle += 2.0f * 3.14159265358979323846f;
            return angle;
        }

        inline glm::quat TwistFromAngle(float angleRad, const glm::vec3& axisUnit)
        {
            return SafeNormalize(glm::angleAxis(angleRad, axisUnit));
        }

        struct ResolvedNodeIdx
        {
            std::size_t NodeIndex = KomaEngine::kInvalidModelNodeIndex;
            std::size_t MatchCount = 0;
        };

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
                for (const auto& child : node.Children) visit(child);
                currentPath.pop_back();
            };
            visit(model.RootNode);
            if (out.MatchCount != 1) out.NodeIndex = KomaEngine::kInvalidModelNodeIndex;
            return out;
        }

        inline bool BuildNodePathToRoot(std::size_t nodeIndex, const std::vector<std::size_t>& parents, std::vector<std::size_t>& outChain)
        {
            outChain.clear();
            std::size_t cur = nodeIndex;
            std::size_t guard = 0;
            while (cur != KomaEngine::kInvalidModelNodeIndex)
            {
                if (cur >= parents.size()) return false;
                outChain.push_back(cur);
                cur = parents[cur];
                if (++guard > parents.size() + 1) return false;
            }
            std::reverse(outChain.begin(), outChain.end()); // root->node
            return true;
        }

        // Get direction of 'end' node in 'start' node local reference space, by composing reference locals along path start->...->end.
        inline bool TryGetSegmentAxisInStartLocal(const DeformableRigPose& pose,
                                                  std::size_t startNode,
                                                  std::size_t endNode,
                                                  glm::vec3& outAxisUnit)
        {
            if (!pose.IsValidNodeIndex(startNode) || !pose.IsValidNodeIndex(endNode)) return false;
            std::vector<std::size_t> startChain;
            std::vector<std::size_t> endChain;
            if (!BuildNodePathToRoot(startNode, pose.ParentIndices, startChain)) return false;
            if (!BuildNodePathToRoot(endNode, pose.ParentIndices, endChain)) return false;
            // end must be descendant of start
            if (startChain.size() >= endChain.size()) return false;
            for (std::size_t i = 0; i < startChain.size(); ++i)
                if (startChain[i] != endChain[i]) return false;

            // compose locals from start+1 down to end to get end origin in start-local space
            glm::mat4 accum(1.0f);
            for (std::size_t i = startChain.size(); i < endChain.size(); ++i)
            {
                std::size_t ni = endChain[i];
                if (ni >= pose.ReferenceLocalTransforms.size()) return false;
                accum = accum * pose.ReferenceLocalTransforms[ni];
            }
            glm::vec3 dir = glm::vec3(accum[3]); // translation of end in start-local space
            if (!IsFiniteVec3(dir)) return false;
            float len = glm::length(dir);
            if (!std::isfinite(len) || len <= 1e-6f) return false;
            outAxisUnit = dir / len;
            return IsFiniteVec3(outAxisUnit);
        }

        // Axis for a twist bone in its own local reference space: direction to next node on path toward segment end.
        inline bool TryGetBoneLongitudinalAxisInOwnLocal(const DeformableRigPose& pose,
                                                         std::size_t boneNode,
                                                         std::size_t segmentEndNode,
                                                         glm::vec3& outAxisUnit)
        {
            // Prefer direction to segment end in this bone's local space.
            return TryGetSegmentAxisInStartLocal(pose, boneNode, segmentEndNode, outAxisUnit);
        }

        inline glm::mat4 ComposeTRSLocal(const glm::vec3& t, const glm::quat& r, const glm::vec3& s)
        {
            const glm::mat4 T = glm::translate(glm::mat4(1.0f), t);
            const glm::mat4 R = glm::mat4_cast(glm::normalize(r));
            const glm::mat4 S = glm::scale(glm::mat4(1.0f), s);
            return T * R * S;
        }

        inline bool DecomposeRef(const glm::mat4& m, glm::vec3& t, glm::quat& r, glm::vec3& s)
        {
            return ReferencePose::DecomposeLocalTransformTRS(m, t, r, s);
        }
    }

    // Apply twist distribution for a single resolved role node that may be the start bone of deformation chain segments.
    // Mutates result pose locals for start bone and twist auxiliary bones. Does not mutate inputs.
    // Call this AFTER the base rotation delta has been applied to the start node (so we can read/replace it).
    inline TwistDistributionResult ApplyTwistDistributionForResolvedNode(
        const Rig::SkeletonProfile& profile,
        const Model& model,
        DeformableRigPose& pose,
        std::size_t startNodeIndex,
        const glm::quat& originalDelta) // the semantic delta that was applied to start node
    {
        TwistDistributionResult out;
        if (!pose.Valid || !pose.IsValidNodeIndex(startNodeIndex)) return out;
        if (!TwistDetail::IsFiniteQuat(originalDelta)) return out;

        // Find segments where this node is the StartBone.
        for (const auto& chain : profile.DeformationChains)
        {
            for (const auto& seg : chain.Segments)
            {
                // Resolve segment start/end to nodes
                auto startRes = TwistDetail::ResolveBoneRefNodeIndex(model, seg.StartBone);
                if (startRes.MatchCount != 1 || startRes.NodeIndex != startNodeIndex) continue;
                auto endRes = TwistDetail::ResolveBoneRefNodeIndex(model, seg.EndBone);
                if (endRes.MatchCount != 1 || !pose.IsValidNodeIndex(endRes.NodeIndex))
                {
                    out.Diagnostics.push_back({"TwistDistribution: segment end bone not resolved", true});
                    continue;
                }

                // Collect twist auxiliaries only (corrective bones are not twist-distributed here).
                std::vector<Rig::AuxiliaryBoneWeight> twistAux;
                for (const auto& aux : seg.Auxiliaries)
                {
                    if (aux.Type == Rig::BoneType::Twist) twistAux.push_back(aux);
                }
                if (twistAux.empty())
                {
                    // No twist bones: keep full twist on main bone (current behavior) - nothing to do.
                    continue;
                }

                // Validate weights
                float weightSum = 0.0f;
                bool weightsValid = true;
                for (const auto& aux : twistAux)
                {
                    if (!std::isfinite(aux.Weight) || aux.Weight < 0.0f) { weightsValid = false; break; }
                    weightSum += aux.Weight;
                }
                if (!weightsValid || std::fabs(weightSum - 1.0f) > Rig::DeformationChainRules::kWeightSumTolerance)
                {
                    out.Diagnostics.push_back({"TwistDistribution: invalid twist auxiliary weights (must be finite, >=0, sum==1)", true});
                    continue;
                }

                // Axis in start bone local space (reference geometry)
                glm::vec3 axisStart;
                if (!TwistDetail::TryGetSegmentAxisInStartLocal(pose, startNodeIndex, endRes.NodeIndex, axisStart))
                {
                    out.Diagnostics.push_back({"TwistDistribution: could not determine segment longitudinal axis", true});
                    continue;
                }

                // Decompose original delta
                glm::quat swing, twist;
                TwistDetail::DecomposeSwingTwist(originalDelta, axisStart, swing, twist);
                const float totalTwistAngle = TwistDetail::TwistAngleRadians(twist, axisStart);

                // Rebuild main bone local as reference * swing (remove distributed twist)
                // (weights sum to 1 => no twist remains on main)
                const glm::mat4& refLocalStart = pose.ReferenceLocalTransforms[startNodeIndex];
                glm::vec3 tS; glm::quat rS; glm::vec3 sS;
                if (!TwistDetail::DecomposeRef(refLocalStart, tS, rS, sS) || !TwistDetail::IsFiniteQuat(rS))
                {
                    out.Diagnostics.push_back({"TwistDistribution: start bone reference not decomposable", true});
                    continue;
                }
                glm::quat mainR = TwistDetail::SafeNormalize(TwistDetail::SafeNormalize(rS) * TwistDetail::SafeNormalize(swing));
                pose.LocalTransforms[startNodeIndex] = TwistDetail::ComposeTRSLocal(tS, mainR, sS);

                // Distribute twist to aux bones
                for (const auto& aux : twistAux)
                {
                    auto auxRes = TwistDetail::ResolveBoneRefNodeIndex(model, aux.Bone);
                    if (auxRes.MatchCount != 1 || !pose.IsValidNodeIndex(auxRes.NodeIndex))
                    {
                        out.Diagnostics.push_back({"TwistDistribution: twist aux bone not resolved", true});
                        continue;
                    }
                    // axis in aux bone's own local reference space
                    glm::vec3 axisAux;
                    if (!TwistDetail::TryGetBoneLongitudinalAxisInOwnLocal(pose, auxRes.NodeIndex, endRes.NodeIndex, axisAux))
                    {
                        // fallback to segment axis in start local? No - better skip to avoid wrong axis.
                        out.Diagnostics.push_back({"TwistDistribution: could not determine aux bone axis; skipped", true});
                        continue;
                    }
                    const float portionAngle = totalTwistAngle * aux.Weight;
                    const glm::quat twistPortion = TwistDetail::TwistFromAngle(portionAngle, axisAux);

                    const glm::mat4& refLocalAux = pose.ReferenceLocalTransforms[auxRes.NodeIndex];
                    glm::vec3 tA; glm::quat rA; glm::vec3 sA;
                    if (!TwistDetail::DecomposeRef(refLocalAux, tA, rA, sA) || !TwistDetail::IsFiniteQuat(rA))
                    {
                        out.Diagnostics.push_back({"TwistDistribution: aux bone reference not decomposable", true});
                        continue;
                    }
                    glm::quat auxR = TwistDetail::SafeNormalize(TwistDetail::SafeNormalize(rA) * TwistDetail::SafeNormalize(twistPortion));
                    pose.LocalTransforms[auxRes.NodeIndex] = TwistDetail::ComposeTRSLocal(tA, auxR, sA);
                    out.Applied = true;
                }
                out.Applied = true;
            }
        }

        return out;
    }
}
