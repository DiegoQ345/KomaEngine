#pragma once

#include "Animation/AnimationEvaluator.hpp"
#include "Animation/AnimationPlayer.hpp"
#include "Animation/ReferencePose.hpp"
#include "Animation/SemanticPose.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Assets/Skeleton.hpp"
#include "Rig/SkeletonProfile.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace KomaEngine::Animation
{
    // 08-161: Extract SemanticPose from evaluated rig animation clips.
    //
    // - Evaluates local node transforms from AnimationEvaluator tracks (clip-local pose).
    // - Resolves semantic roles via SkeletonProfile + BoneRef hierarchical path match on Model.
    // - Uses ReferencePose local transform as reference (NOT bind pose when reference differs).
    // - Delta convention: QposeLocal = QreferenceLocal * Qdelta  (SemanticPose convention).
    // - Deterministic, pure, no GL/Scene/Renderer mutation.

    struct RigSemanticPoseExtractionDiagnostic
    {
        Rig::SemanticRoleKey Role;
        std::string Message;
    };

    struct RigSemanticPoseExtractionResult
    {
        SemanticPose Pose;
        std::vector<Rig::SemanticRoleKey> MissingRoles;
        std::vector<RigSemanticPoseExtractionDiagnostic> Diagnostics;
        bool Ok = false; // false = fatal structural/input error; true = extraction completed (roles may be missing)

        bool HasRole(const Rig::SemanticRoleKey& key) const { return Pose.HasRotation(key); }
    };

    namespace Detail
    {
        inline bool IsFiniteMat(const glm::mat4& m)
        {
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r)
                    if (!std::isfinite(m[c][r])) return false;
            return true;
        }
        inline bool IsFiniteVec(const glm::vec3& v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
        inline bool IsFiniteQuat(const glm::quat& q)
        {
            return std::isfinite(q.w)&&std::isfinite(q.x)&&std::isfinite(q.y)&&std::isfinite(q.z) && glm::length(q) > 1e-8f;
        }
        inline bool IsValidNodeIndex(std::size_t idx, std::size_t count)
        {
            return idx != KomaEngine::kInvalidModelNodeIndex && idx < count;
        }

        struct ResolvedNode
        {
            std::size_t NodeIndex = KomaEngine::kInvalidModelNodeIndex;
            std::size_t MatchCount = 0;
        };

        // Resolve BoneRef by exact hierarchical path match against Model RootNode DFS order.
        // Returns match count and (if unique) the DFS/NodeTable index.
        inline ResolvedNode ResolveBoneRefToNodeIndex(const Model& model, const Rig::BoneRef& boneRef)
        {
            ResolvedNode out;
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
                const std::size_t thisIndex = dfsIndex;
                ++dfsIndex;
                for (const ModelNode& child : node.Children)
                    visit(child);
                (void)thisIndex;
                currentPath.pop_back();
            };
            visit(model.RootNode);
            if (out.MatchCount != 1)
                out.NodeIndex = KomaEngine::kInvalidModelNodeIndex;
            return out;
        }

        inline bool ComposeLocalFromTrack(const glm::mat4& baseLocal, const EvaluatedAnimationTrack& track, glm::mat4& out)
        {
            if (!track.HasPosition && !track.HasRotation && !track.HasScale)
            {
                out = baseLocal;
                return IsFiniteMat(out);
            }

            glm::vec3 t{0.0f};
            glm::quat r{1.0f,0.0f,0.0f,0.0f};
            glm::vec3 s{1.0f};
            if (!ReferencePose::DecomposeLocalTransformTRS(baseLocal, t, r, s))
                return false;

            if (track.HasPosition)
            {
                if (!IsFiniteVec(track.Position)) return false;
                t = track.Position;
            }
            if (track.HasRotation)
            {
                if (!IsFiniteQuat(track.Rotation)) return false;
                r = glm::normalize(track.Rotation);
            }
            if (track.HasScale)
            {
                if (!IsFiniteVec(track.Scale)) return false;
                s = track.Scale;
            }

            const glm::mat4 T = glm::translate(glm::mat4(1.0f), t);
            const glm::mat4 R = glm::mat4_cast(glm::normalize(r));
            const glm::mat4 S = glm::scale(glm::mat4(1.0f), s);
            out = T * R * S;
            return IsFiniteMat(out);
        }

        inline bool BuildTrackIndex(const std::vector<EvaluatedAnimationTrack>& tracks, std::size_t nodeCount,
                                    std::unordered_map<std::size_t, std::size_t>& outIndexToTrack, std::string& error)
        {
            outIndexToTrack.clear();
            outIndexToTrack.reserve(tracks.size());
            for (std::size_t i = 0; i < tracks.size(); ++i)
            {
                const auto& tr = tracks[i];
                if (!IsValidNodeIndex(tr.NodeIndex, nodeCount))
                {
                    error = "evaluated track has invalid node index";
                    return false;
                }
                if (outIndexToTrack.find(tr.NodeIndex) != outIndexToTrack.end())
                {
                    error = "duplicate evaluated track for node index";
                    return false;
                }
                outIndexToTrack.emplace(tr.NodeIndex, i);
            }
            return true;
        }
    } // namespace Detail

    inline RigSemanticPoseExtractionResult ExtractSemanticPoseFromEvaluatedTracks(
        const Rig::SkeletonProfile& profile,
        const ReferencePose& referencePose,
        const Model& model,
        const std::vector<EvaluatedAnimationTrack>& evaluatedTracks)
    {
        RigSemanticPoseExtractionResult result;

        if (!referencePose.IsValid())
        {
            result.Ok = false;
            return result;
        }
        if (!referencePose.IsCompatibleWith(model))
        {
            result.Ok = false;
            return result;
        }
        if (model.NodeTable.size() != referencePose.GetNodeCount())
        {
            result.Ok = false;
            return result;
        }
        // NodeTable integrity
        for (const auto& n : model.NodeTable)
        {
            if (!n) { result.Ok = false; return result; }
        }

        std::unordered_map<std::size_t, std::size_t> trackByNode;
        std::string trackIndexError;
        if (!Detail::BuildTrackIndex(evaluatedTracks, model.NodeTable.size(), trackByNode, trackIndexError))
        {
            // Fatal structural issue in evaluated tracks.
            result.Ok = false;
            return result;
        }

        result.Ok = true;

        for (const Rig::SemanticBoneAssociation& assoc : profile.SemanticAssociations)
        {
            const Rig::SemanticRoleKey& roleKey = assoc.Key;
            if (!roleKey.IsValid())
            {
                result.Diagnostics.push_back({roleKey, "invalid semantic role key"});
                result.MissingRoles.push_back(roleKey);
                continue;
            }

            const Detail::ResolvedNode resolved = Detail::ResolveBoneRefToNodeIndex(model, assoc.Bone);
            if (resolved.MatchCount == 0)
            {
                result.Diagnostics.push_back({roleKey, "bone ref did not resolve to a model node"});
                result.MissingRoles.push_back(roleKey);
                continue;
            }
            if (resolved.MatchCount > 1)
            {
                result.Diagnostics.push_back({roleKey, "bone ref resolution ambiguous (multiple matches)"});
                result.MissingRoles.push_back(roleKey);
                continue;
            }
            if (!Detail::IsValidNodeIndex(resolved.NodeIndex, model.NodeTable.size()))
            {
                result.Diagnostics.push_back({roleKey, "resolved node index invalid"});
                result.MissingRoles.push_back(roleKey);
                continue;
            }

            // Reference local transform from ReferencePose (active reference, not bind pose).
            const auto& refLocals = referencePose.GetNodeLocalTransforms();
            if (resolved.NodeIndex >= refLocals.size())
            {
                result.Diagnostics.push_back({roleKey, "reference local transform index out of range"});
                result.MissingRoles.push_back(roleKey);
                continue;
            }
            const glm::mat4& refLocalMatrix = refLocals[resolved.NodeIndex];
            if (!Detail::IsFiniteMat(refLocalMatrix))
            {
                result.Diagnostics.push_back({roleKey, "reference local matrix is non-finite"});
                result.MissingRoles.push_back(roleKey);
                continue;
            }

            glm::vec3 refT{0.0f}; glm::quat refR{1,0,0,0}; glm::vec3 refS{1.0f};
            if (!ReferencePose::DecomposeLocalTransformTRS(refLocalMatrix, refT, refR, refS))
            {
                result.Diagnostics.push_back({roleKey, "reference local transform is not decomposable to TRS"});
                result.MissingRoles.push_back(roleKey);
                continue;
            }
            if (!Detail::IsFiniteQuat(refR))
            {
                result.Diagnostics.push_back({roleKey, "reference local rotation invalid"});
                result.MissingRoles.push_back(roleKey);
                continue;
            }
            refR = glm::normalize(refR);

            // Evaluated local pose: bind/base local from model node + evaluated track channels.
            const glm::mat4& baseLocal = model.NodeTable[resolved.NodeIndex]->LocalTransform;
            if (!Detail::IsFiniteMat(baseLocal))
            {
                result.Diagnostics.push_back({roleKey, "base local matrix is non-finite"});
                result.MissingRoles.push_back(roleKey);
                continue;
            }

            glm::mat4 poseLocalMatrix = baseLocal;
            auto itTrack = trackByNode.find(resolved.NodeIndex);
            if (itTrack != trackByNode.end())
            {
                const EvaluatedAnimationTrack& track = evaluatedTracks[itTrack->second];
                // Optional name consistency check (non-fatal mismatch is suspicious).
                const std::string& nodeName = model.NodeTable[resolved.NodeIndex]->Name;
                if (!track.NodeName.empty() && track.NodeName != nodeName)
                {
                    result.Diagnostics.push_back({roleKey, "evaluated track node name mismatch for resolved node"});
                    result.MissingRoles.push_back(roleKey);
                    continue;
                }
                if (!Detail::ComposeLocalFromTrack(baseLocal, track, poseLocalMatrix))
                {
                    result.Diagnostics.push_back({roleKey, "failed to compose evaluated local transform"});
                    result.MissingRoles.push_back(roleKey);
                    continue;
                }
            }

            glm::vec3 poseT{0.0f}; glm::quat poseR{1,0,0,0}; glm::vec3 poseS{1.0f};
            if (!ReferencePose::DecomposeLocalTransformTRS(poseLocalMatrix, poseT, poseR, poseS))
            {
                result.Diagnostics.push_back({roleKey, "evaluated local transform is not decomposable to TRS"});
                result.MissingRoles.push_back(roleKey);
                continue;
            }
            if (!Detail::IsFiniteQuat(poseR))
            {
                result.Diagnostics.push_back({roleKey, "evaluated local rotation invalid"});
                result.MissingRoles.push_back(roleKey);
                continue;
            }
            poseR = glm::normalize(poseR);

            // Convention: QposeLocal = QreferenceLocal * Qdelta => Qdelta = inverse(QreferenceLocal) * QposeLocal
            const glm::quat delta = MakeSemanticLocalDelta(refR, poseR);
            if (!SemanticPose::IsValidQuat(delta))
            {
                result.Diagnostics.push_back({roleKey, "computed delta quaternion is invalid"});
                result.MissingRoles.push_back(roleKey);
                continue;
            }

            if (!result.Pose.SetRotation(roleKey, delta))
            {
                result.Diagnostics.push_back({roleKey, "SemanticPose rejected rotation"});
                result.MissingRoles.push_back(roleKey);
                continue;
            }
        }

        return result;
    }

    inline RigSemanticPoseExtractionResult ExtractSemanticPoseFromClip(
        const Rig::SkeletonProfile& profile,
        const ReferencePose& referencePose,
        const Model& model,
        const AnimationClip& clip,
        float seconds)
    {
        AnimationEvaluator evaluator;
        const std::vector<EvaluatedAnimationTrack> tracks = evaluator.Evaluate(clip, seconds);
        return ExtractSemanticPoseFromEvaluatedTracks(profile, referencePose, model, tracks);
    }

    inline RigSemanticPoseExtractionResult ExtractSemanticPoseFromPlayer(
        const Rig::SkeletonProfile& profile,
        const ReferencePose& referencePose,
        const Model& model,
        const AnimationPlayer& player)
    {
        const AnimationClip* clip = player.GetClip();
        RigSemanticPoseExtractionResult result;
        if (clip == nullptr)
        {
            result.Ok = false;
            return result;
        }
        return ExtractSemanticPoseFromClip(profile, referencePose, model, *clip, player.GetTime());
    }
}
