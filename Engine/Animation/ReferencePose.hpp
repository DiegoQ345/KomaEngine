#pragma once

#include "AnimationEvaluator.hpp"
#include "Assets/Animation.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Assets/Skeleton.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace KomaEngine
{
    enum class ReferencePoseSource
    {
        BindPose,
        ClipFrame,
        CurrentPose
    };

    /// Independent, read-only snapshot of node-local transforms indexed by Model::NodeTable (DFS pre-order).
    /// Bind-pose capture source is ModelNode::LocalTransform as stored in NodeTable.
    /// This represents the bind pose of the node hierarchy used by the skinning system.
    class ReferencePose
    {
    public:
        static std::optional<ReferencePose> CaptureBindPose(const Model& model)
        {
            ReferencePose pose;
            pose.m_Source = ReferencePoseSource::BindPose;
            pose.m_ClipName.clear();
            pose.m_CaptureTimeSeconds = 0.0;
            if (!CaptureModelStructure(model, pose))
                return std::nullopt;
            pose.m_NodeLocalTransforms.clear();
            pose.m_NodeLocalTransforms.reserve(model.NodeTable.size());
            for (const auto& node : model.NodeTable)
            {
                if (!node)
                    return std::nullopt;
                if (!IsFiniteMatrix(node->LocalTransform))
                    return std::nullopt;
                pose.m_NodeLocalTransforms.push_back(node->LocalTransform);
            }
            if (pose.m_NodeLocalTransforms.size() != pose.m_NodeCount)
                return std::nullopt;
            pose.m_OriginalNodeLocalTransforms = pose.m_NodeLocalTransforms;
            pose.m_Valid = true;
            return pose;
        }

        static std::optional<ReferencePose> CaptureFromClipFrame(
            const Model& model,
            const AnimationClip& clip,
            double seconds)
        {
            if (!std::isfinite(seconds) || seconds < 0.0)
                return std::nullopt;
            if (!std::isfinite(clip.TicksPerSecond) || clip.TicksPerSecond <= 0.0)
                return std::nullopt;
            if (!std::isfinite(clip.Duration) || clip.Duration <= 0.0)
                return std::nullopt;
            const double clipDurationSeconds = clip.Duration / clip.TicksPerSecond;
            if (!std::isfinite(clipDurationSeconds) || clipDurationSeconds < 0.0)
                return std::nullopt;
            if (seconds > clipDurationSeconds + 1e-9)
                return std::nullopt;

            ReferencePose pose;
            pose.m_Source = ReferencePoseSource::ClipFrame;
            pose.m_ClipName = clip.Name;
            pose.m_CaptureTimeSeconds = seconds;
            if (!CaptureModelStructure(model, pose))
                return std::nullopt;

            pose.m_NodeLocalTransforms.clear();
            pose.m_NodeLocalTransforms.reserve(model.NodeTable.size());
            for (const auto& node : model.NodeTable)
            {
                if (!node || !IsFiniteMatrix(node->LocalTransform))
                    return std::nullopt;
                pose.m_NodeLocalTransforms.push_back(node->LocalTransform);
            }
            if (pose.m_NodeLocalTransforms.size() != pose.m_NodeCount)
                return std::nullopt;

            AnimationEvaluator evaluator;
            const std::vector<EvaluatedAnimationTrack> tracks = evaluator.Evaluate(clip, static_cast<float>(seconds));

            std::vector<unsigned char> touched(pose.m_NodeLocalTransforms.size(), 0u);
            for (const EvaluatedAnimationTrack& track : tracks)
            {
                if (!IsValidNodeIndex(track.NodeIndex, pose.m_NodeLocalTransforms.size()))
                    return std::nullopt;
                if (touched[track.NodeIndex] != 0u)
                    return std::nullopt;
                touched[track.NodeIndex] = 1u;

                const auto& node = model.NodeTable[track.NodeIndex];
                if (!node)
                    return std::nullopt;
                if (!track.NodeName.empty() && track.NodeName != node->Name)
                    return std::nullopt;

                glm::mat4 composed = pose.m_NodeLocalTransforms[track.NodeIndex];
                if (!ApplyTrackToLocalTransform(composed, track, composed))
                    return std::nullopt;
                if (!IsFiniteMatrix(composed))
                    return std::nullopt;
                pose.m_NodeLocalTransforms[track.NodeIndex] = composed;
            }

            for (const glm::mat4& m : pose.m_NodeLocalTransforms)
            {
                if (!IsFiniteMatrix(m))
                    return std::nullopt;
            }

            pose.m_OriginalNodeLocalTransforms = pose.m_NodeLocalTransforms;
            pose.m_Valid = true;
            return pose;
        }

        static std::optional<ReferencePose> CaptureFromCurrentPose(
            const Model& model,
            const std::vector<glm::mat4>& nodeLocalTransforms)
        {
            ReferencePose pose;
            pose.m_Source = ReferencePoseSource::CurrentPose;
            pose.m_ClipName.clear();
            pose.m_CaptureTimeSeconds = 0.0;
            if (!CaptureModelStructure(model, pose))
                return std::nullopt;
            if (nodeLocalTransforms.size() != model.NodeTable.size())
                return std::nullopt;
            if (nodeLocalTransforms.size() != pose.m_NodeCount)
                return std::nullopt;
            pose.m_NodeLocalTransforms.clear();
            pose.m_NodeLocalTransforms.reserve(nodeLocalTransforms.size());
            for (const glm::mat4& m : nodeLocalTransforms)
            {
                if (!IsFiniteMatrix(m))
                    return std::nullopt;
                pose.m_NodeLocalTransforms.push_back(m);
            }
            pose.m_OriginalNodeLocalTransforms = pose.m_NodeLocalTransforms;
            pose.m_Valid = true;
            return pose;
        }

        bool IsValid() const { return m_Valid; }

        bool IsCompatibleWith(const Model& model) const
        {
            if (!m_Valid)
                return false;
            if (model.NodeTable.size() != m_NodeCount)
                return false;
            if (model.NodeTable.size() != m_NodeNames.size() || model.NodeTable.size() != m_ParentNodeIndices.size())
                return false;

            std::size_t dfsIndex = 0;
            bool compatible = true;
            std::function<void(const ModelNode&, std::size_t)> visit =
                [&](const ModelNode& node, std::size_t parentIndex)
            {
                if (!compatible)
                    return;
                if (dfsIndex >= m_NodeCount)
                {
                    compatible = false;
                    return;
                }
                if (node.Name != m_NodeNames[dfsIndex])
                {
                    compatible = false;
                    return;
                }
                if (m_ParentNodeIndices[dfsIndex] != parentIndex)
                {
                    compatible = false;
                    return;
                }
                const auto& tableNode = model.NodeTable[dfsIndex];
                if (!tableNode)
                {
                    compatible = false;
                    return;
                }
                // Verify NodeTable entry corresponds to this DFS node.
                if (tableNode->Name != node.Name)
                {
                    compatible = false;
                    return;
                }
                if (tableNode->Children.size() != node.Children.size())
                {
                    compatible = false;
                    return;
                }
                const std::size_t current = dfsIndex;
                ++dfsIndex;
                for (const ModelNode& child : node.Children)
                {
                    visit(child, current);
                    if (!compatible)
                        return;
                }
            };

            visit(model.RootNode, kInvalidModelNodeIndex);
            if (!compatible)
                return false;
            if (dfsIndex != m_NodeCount)
                return false;
            // Additional NodeTable integrity check: no nulls and count matches DFS.
            if (CountModelNodes(model.RootNode) != model.NodeTable.size())
                return false;
            for (const auto& n : model.NodeTable)
            {
                if (!n)
                    return false;
            }
            return true;
        }

        std::size_t GetNodeCount() const { return m_NodeCount; }
        const std::vector<glm::mat4>& GetNodeLocalTransforms() const { return m_NodeLocalTransforms; }
        const std::vector<glm::mat4>& GetCurrentNodeLocalTransforms() const { return m_NodeLocalTransforms; }
        const std::vector<glm::mat4>& GetOriginalNodeLocalTransforms() const { return m_OriginalNodeLocalTransforms; }
        ReferencePoseSource GetSource() const { return m_Source; }
        const std::string& GetClipName() const { return m_ClipName; }
        double GetCaptureTimeSeconds() const { return m_CaptureTimeSeconds; }

        bool SetBoneRotation(
            const Model& model,
            std::size_t boneIndex,
            const glm::quat& rotation)
        {
            if (!m_Valid)
                return false;
            if (!IsCompatibleWith(model))
                return false;
            if (!model.SkeletonData)
                return false;
            if (boneIndex >= model.SkeletonData->bones.size())
                return false;
            if (!IsFiniteQuat(rotation))
                return false;
            const float rotLen = glm::length(rotation);
            if (!std::isfinite(rotLen) || rotLen <= 1e-8f)
                return false;

            const Bone& bone = model.SkeletonData->bones[boneIndex];
            const std::size_t nodeIndex = bone.modelNodeIndex;
            if (!IsValidNodeIndex(nodeIndex, m_NodeLocalTransforms.size()))
                return false;
            if (nodeIndex >= model.NodeTable.size() || !model.NodeTable[nodeIndex])
                return false;

            const glm::mat4 currentLocal = m_NodeLocalTransforms[nodeIndex];
            TRS trs;
            if (!TryDecomposeTRS(currentLocal, trs))
                return false;

            trs.Rotation = glm::normalize(rotation);
            const glm::mat4 recomposed = ComposeTRS(trs);
            if (!IsFiniteMatrix(recomposed))
                return false;

            m_NodeLocalTransforms[nodeIndex] = recomposed;
            return true;
        }

        void RestoreOriginalPose()
        {
            if (!m_Valid)
                return;
            m_NodeLocalTransforms = m_OriginalNodeLocalTransforms;
        }

        /// Utility: decompose a node-local matrix into TRS using the same conservative rules
        /// as ReferencePose capture/composition. Returns false for non-finite, shear,
        /// reflection/non-TRS, or non-representable transforms.
        static bool DecomposeLocalTransformTRS(
            const glm::mat4& matrix,
            glm::vec3& outTranslation,
            glm::quat& outRotation,
            glm::vec3& outScale)
        {
            TRS trs;
            if (!TryDecomposeTRS(matrix, trs))
                return false;
            outTranslation = trs.Translation;
            outRotation = trs.Rotation;
            outScale = trs.Scale;
            return true;
        }

    private:
        static constexpr float kEpsilon = 1e-4f;

        static bool IsFiniteMatrix(const glm::mat4& value)
        {
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r)
                    if (!std::isfinite(value[c][r]))
                        return false;
            return true;
        }

        static bool IsFiniteVec3(const glm::vec3& v)
        {
            return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
        }

        static bool IsFiniteQuat(const glm::quat& q)
        {
            return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z);
        }

        static bool IsValidNodeIndex(std::size_t index, std::size_t count)
        {
            return index != kInvalidModelNodeIndex && index < count;
        }

        static std::size_t CountModelNodes(const ModelNode& node)
        {
            std::size_t count = 1;
            for (const ModelNode& child : node.Children)
                count += CountModelNodes(child);
            return count;
        }

        static bool MatricesNearlyEqual(const glm::mat4& a, const glm::mat4& b, float eps = kEpsilon)
        {
            for (int c = 0; c < 4; ++c)
                for (int r = 0; r < 4; ++r)
                    if (std::fabs(a[c][r] - b[c][r]) > eps)
                        return false;
            return true;
        }

        static bool CaptureModelStructure(const Model& model, ReferencePose& out)
        {
            if (model.NodeTable.empty())
                return false;

            // Validate NodeTable pointers and finiteness of local transforms for structural capture.
            for (const auto& node : model.NodeTable)
            {
                if (!node)
                    return false;
                if (!IsFiniteMatrix(node->LocalTransform))
                    return false;
            }

            out.m_NodeNames.clear();
            out.m_ParentNodeIndices.clear();
            out.m_NodeNames.reserve(model.NodeTable.size());
            out.m_ParentNodeIndices.reserve(model.NodeTable.size());

            std::size_t dfsIndex = 0;
            bool ok = true;
            std::function<void(const ModelNode&, std::size_t)> visit =
                [&](const ModelNode& node, std::size_t parentIndex)
            {
                if (!ok)
                    return;
                if (dfsIndex >= model.NodeTable.size())
                {
                    ok = false;
                    return;
                }
                const auto& tableNode = model.NodeTable[dfsIndex];
                if (!tableNode)
                {
                    ok = false;
                    return;
                }
                // NodeTable must correspond to DFS pre-order traversal of RootNode.
                if (tableNode->Name != node.Name)
                {
                    ok = false;
                    return;
                }
                if (!MatricesNearlyEqual(tableNode->LocalTransform, node.LocalTransform))
                {
                    ok = false;
                    return;
                }
                if (tableNode->Children.size() != node.Children.size())
                {
                    ok = false;
                    return;
                }

                out.m_NodeNames.push_back(node.Name);
                out.m_ParentNodeIndices.push_back(parentIndex);
                const std::size_t current = dfsIndex;
                ++dfsIndex;
                for (const ModelNode& child : node.Children)
                {
                    visit(child, current);
                    if (!ok)
                        return;
                }
            };

            visit(model.RootNode, kInvalidModelNodeIndex);
            if (!ok)
                return false;
            if (dfsIndex != model.NodeTable.size())
                return false;
            if (CountModelNodes(model.RootNode) != model.NodeTable.size())
                return false;

            out.m_NodeCount = model.NodeTable.size();
            if (out.m_NodeNames.size() != out.m_NodeCount || out.m_ParentNodeIndices.size() != out.m_NodeCount)
                return false;
            return true;
        }

        struct TRS
        {
            glm::vec3 Translation{0.0f};
            glm::quat Rotation{1.0f, 0.0f, 0.0f, 0.0f};
            glm::vec3 Scale{1.0f};
        };

        static bool TryDecomposeTRS(const glm::mat4& m, TRS& out)
        {
            if (!IsFiniteMatrix(m))
                return false;

            // Extract translation.
            out.Translation = glm::vec3(m[3]);
            if (!IsFiniteVec3(out.Translation))
                return false;

            // Extract scale from column lengths.
            const glm::vec3 col0(m[0]);
            const glm::vec3 col1(m[1]);
            const glm::vec3 col2(m[2]);
            const float sx = glm::length(col0);
            const float sy = glm::length(col1);
            const float sz = glm::length(col2);
            if (!std::isfinite(sx) || !std::isfinite(sy) || !std::isfinite(sz))
                return false;
            if (sx <= kEpsilon || sy <= kEpsilon || sz <= kEpsilon)
                return false;
            out.Scale = glm::vec3(sx, sy, sz);

            const glm::vec3 r0 = col0 / sx;
            const glm::vec3 r1 = col1 / sy;
            const glm::vec3 r2 = col2 / sz;
            if (!IsFiniteVec3(r0) || !IsFiniteVec3(r1) || !IsFiniteVec3(r2))
                return false;

            // Shear/orthogonality checks.
            const float d01 = std::fabs(glm::dot(r0, r1));
            const float d02 = std::fabs(glm::dot(r0, r2));
            const float d12 = std::fabs(glm::dot(r1, r2));
            if (d01 > 1e-3f || d02 > 1e-3f || d12 > 1e-3f)
                return false;
            const float l0 = glm::length(r0);
            const float l1 = glm::length(r1);
            const float l2 = glm::length(r2);
            if (std::fabs(l0 - 1.0f) > 1e-3f || std::fabs(l1 - 1.0f) > 1e-3f || std::fabs(l2 - 1.0f) > 1e-3f)
                return false;

            glm::mat3 rotMat(r0, r1, r2);
            const float det = glm::determinant(rotMat);
            if (!std::isfinite(det) || std::fabs(det - 1.0f) > 1e-2f)
                return false; // refuse reflection/shear/degenerate

            out.Rotation = glm::normalize(glm::quat_cast(rotMat));
            if (!IsFiniteQuat(out.Rotation) || glm::length(out.Rotation) <= 1e-6f)
                return false;

            // Round-trip check: recomposed matrix must represent original transform.
            const glm::mat4 recomposed = ComposeTRS(out);
            if (!IsFiniteMatrix(recomposed))
                return false;
            if (!MatricesNearlyEqual(m, recomposed, 1e-3f))
                return false;

            return true;
        }

        static glm::mat4 ComposeTRS(const TRS& trs)
        {
            const glm::mat4 T = glm::translate(glm::mat4(1.0f), trs.Translation);
            const glm::mat4 R = glm::mat4_cast(glm::normalize(trs.Rotation));
            const glm::mat4 S = glm::scale(glm::mat4(1.0f), trs.Scale);
            return T * R * S;
        }

        static bool ApplyTrackToLocalTransform(
            const glm::mat4& baseLocal,
            const EvaluatedAnimationTrack& track,
            glm::mat4& out)
        {
            // If no channels are present, keep base transform unchanged.
            if (!track.HasPosition && !track.HasRotation && !track.HasScale)
            {
                out = baseLocal;
                return IsFiniteMatrix(out);
            }

            TRS trs;
            if (!TryDecomposeTRS(baseLocal, trs))
                return false;

            if (track.HasPosition)
            {
                if (!IsFiniteVec3(track.Position))
                    return false;
                trs.Translation = track.Position;
            }
            if (track.HasRotation)
            {
                if (!IsFiniteQuat(track.Rotation) || glm::length(track.Rotation) <= 1e-8f)
                    return false;
                trs.Rotation = glm::normalize(track.Rotation);
            }
            if (track.HasScale)
            {
                if (!IsFiniteVec3(track.Scale))
                    return false;
                trs.Scale = track.Scale;
            }

            out = ComposeTRS(trs);
            return IsFiniteMatrix(out);
        }

        bool m_Valid = false;
        std::size_t m_NodeCount = 0;
        std::vector<std::string> m_NodeNames;
        std::vector<std::size_t> m_ParentNodeIndices;
        std::vector<glm::mat4> m_NodeLocalTransforms;         // current editable state
        std::vector<glm::mat4> m_OriginalNodeLocalTransforms;  // immutable captured state
        ReferencePoseSource m_Source = ReferencePoseSource::BindPose;
        std::string m_ClipName;
        double m_CaptureTimeSeconds = 0.0;
    };
}