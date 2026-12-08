#pragma once

#include "Assets/Import/ModelImporter.hpp"
#include "Animation/ReferencePose.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace KomaEngine::Animation
{
    // 08-164: Independent deformable rig pose (node-local transforms) derived from a ReferencePose/model hierarchy.
    // - Indexed by model NodeTable DFS pre-order (hierarchy node index, NOT a GPU buffer index).
    // - Stores reference locals and resulting locals separately.
    // - Does not mutate ReferencePose, Model, or SkeletonProfile.
    struct DeformableRigPose
    {
        bool Valid = false;
        std::vector<std::string> NodeNames;
        std::vector<std::size_t> ParentIndices; // kInvalidModelNodeIndex for root
        std::vector<glm::mat4> ReferenceLocalTransforms;
        std::vector<glm::mat4> LocalTransforms;

        std::size_t GetNodeCount() const { return LocalTransforms.size(); }

        bool IsValidNodeIndex(std::size_t idx) const
        {
            return Valid && idx < LocalTransforms.size() && idx != KomaEngine::kInvalidModelNodeIndex;
        }

        const glm::mat4* GetLocalTransform(std::size_t nodeIndex) const
        {
            if (!IsValidNodeIndex(nodeIndex)) return nullptr;
            return &LocalTransforms[nodeIndex];
        }

        const glm::mat4* GetReferenceLocalTransform(std::size_t nodeIndex) const
        {
            if (!IsValidNodeIndex(nodeIndex)) return nullptr;
            return &ReferenceLocalTransforms[nodeIndex];
        }

        std::optional<std::size_t> FindNodeIndexByName(const std::string& name) const
        {
            for (std::size_t i = 0; i < NodeNames.size(); ++i)
                if (NodeNames[i] == name) return i;
            return std::nullopt;
        }

        // Composes global transform by walking parent chain (root -> node). Deterministic.
        bool TryGetGlobalTransform(std::size_t nodeIndex, glm::mat4& outGlobal) const
        {
            if (!IsValidNodeIndex(nodeIndex)) return false;
            // Walk up to root, collect chain.
            std::vector<std::size_t> chain;
            std::size_t cur = nodeIndex;
            std::size_t guard = 0;
            while (cur != KomaEngine::kInvalidModelNodeIndex)
            {
                if (cur >= LocalTransforms.size()) return false;
                chain.push_back(cur);
                cur = ParentIndices[cur];
                if (++guard > LocalTransforms.size() + 1) return false; // cycle guard
            }
            glm::mat4 g(1.0f);
            for (std::size_t i = chain.size(); i > 0; --i)
            {
                g = g * LocalTransforms[chain[i - 1]];
            }
            outGlobal = g;
            return true;
        }

        glm::mat4 GetGlobalTransformOrIdentity(std::size_t nodeIndex) const
        {
            glm::mat4 g(1.0f);
            TryGetGlobalTransform(nodeIndex, g);
            return g;
        }

        static std::optional<DeformableRigPose> BuildFromReferencePose(const Model& model, const ReferencePose& referencePose)
        {
            if (!referencePose.IsValid()) return std::nullopt;
            if (!referencePose.IsCompatibleWith(model)) return std::nullopt;
            if (model.NodeTable.size() != referencePose.GetNodeCount()) return std::nullopt;

            DeformableRigPose pose;
            pose.NodeNames.clear();
            pose.ParentIndices.clear();
            pose.NodeNames.reserve(model.NodeTable.size());
            pose.ParentIndices.reserve(model.NodeTable.size());

            std::size_t dfsIndex = 0;
            bool ok = true;
            std::function<void(const ModelNode&, std::size_t)> visit = [&](const ModelNode& node, std::size_t parent)
            {
                if (!ok) return;
                if (dfsIndex >= model.NodeTable.size()) { ok = false; return; }
                const auto& tableNode = model.NodeTable[dfsIndex];
                if (!tableNode || tableNode->Name != node.Name) { ok = false; return; }
                pose.NodeNames.push_back(node.Name);
                pose.ParentIndices.push_back(parent);
                const std::size_t current = dfsIndex;
                ++dfsIndex;
                for (const auto& child : node.Children)
                {
                    visit(child, current);
                    if (!ok) return;
                }
            };
            visit(model.RootNode, KomaEngine::kInvalidModelNodeIndex);
            if (!ok || dfsIndex != model.NodeTable.size()) return std::nullopt;

            pose.ReferenceLocalTransforms = referencePose.GetNodeLocalTransforms();
            pose.LocalTransforms = pose.ReferenceLocalTransforms;
            if (pose.LocalTransforms.size() != pose.NodeNames.size()) return std::nullopt;
            pose.Valid = true;
            return pose;
        }
    };
}
