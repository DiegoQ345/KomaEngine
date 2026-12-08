#pragma once

#include "AuxiliaryBone.hpp"
#include "BoneRef.hpp"
#include "SemanticRole.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cmath>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace KomaEngine::Rig
{
    // 08-174: Socket = local anchor point attached to a bone/semantic role.
    // - Reference is exactly one of BoneRef (hierarchical path) or SemanticRoleKey (resolved via SkeletonProfile).
    // - Local offset is TRS in the bone's local space (same TRS convention as engine matrices: T * R * S).
    // - No runtime global cache: global transform is evaluated on demand from current pose.
    struct SkeletonSocket
    {
        std::string Id;
        AuxiliaryBoneReference Reference = BoneRef{}; // BoneRef or SemanticRoleKey (mutually exclusive by variant)
        glm::vec3 LocalPosition{0.0f, 0.0f, 0.0f};
        glm::quat LocalRotation{1.0f, 0.0f, 0.0f, 0.0f}; // w,x,y,z (glm)
        glm::vec3 LocalScale{1.0f, 1.0f, 1.0f};

        bool HasValidId() const { return !Id.empty(); }

        bool HasFiniteLocalOffset() const
        {
            auto finiteVec = [](const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); };
            auto finiteQuat = [](const glm::quat& q) { return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z); };
            return finiteVec(LocalPosition) && finiteQuat(LocalRotation) && finiteVec(LocalScale);
        }

        bool HasValidLocalRotation() const
        {
            const float len = glm::length(LocalRotation);
            return std::isfinite(len) && len > 1e-6f;
        }

        bool HasValidLocalScale() const
        {
            auto finiteNonZero = [](float v) { return std::isfinite(v) && std::fabs(v) > 1e-6f; };
            return finiteNonZero(LocalScale.x) && finiteNonZero(LocalScale.y) && finiteNonZero(LocalScale.z);
        }

        bool HasValidReference() const
        {
            if (std::holds_alternative<BoneRef>(Reference)) return std::get<BoneRef>(Reference).IsValid();
            if (std::holds_alternative<SemanticRoleKey>(Reference)) return std::get<SemanticRoleKey>(Reference).IsValid();
            return false;
        }

        bool IsValid() const
        {
            return HasValidId() && HasValidReference() && HasFiniteLocalOffset() && HasValidLocalRotation() && HasValidLocalScale();
        }

        glm::mat4 LocalTransform() const
        {
            const glm::mat4 T = glm::translate(glm::mat4(1.0f), LocalPosition);
            glm::quat q = LocalRotation;
            const float len = glm::length(q);
            if (std::isfinite(len) && len > 1e-6f) q = q / len; else q = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            const glm::mat4 R = glm::mat4_cast(q);
            const glm::mat4 S = glm::scale(glm::mat4(1.0f), LocalScale);
            return T * R * S; // same TRS composition as engine
        }
    };

    struct SocketEvaluationContext
    {
        const std::vector<std::string>* NodeNames = nullptr;          // DFS node names
        const std::vector<std::size_t>* NodeParentIndices = nullptr;  // DFS parent indices
        const std::vector<glm::mat4>* NodeGlobalMatrices = nullptr;   // DFS global matrices for current pose
    };

    // Resolve BoneRef by exact hierarchical path match (root->node) using name/parent arrays.
    // Same contract as SecondaryMotionDetail::ResolveBoneRefNodeIndex (pure, no Model).
    inline std::size_t ResolveSocketBoneRefNodeIndex(
        const std::vector<std::string>& nodeNames,
        const std::vector<std::size_t>& nodeParentIndices,
        const BoneRef& boneRef)
    {
        if (!boneRef.IsValid()) return static_cast<std::size_t>(-1);
        const auto& segs = boneRef.PathSegments;
        std::size_t found = static_cast<std::size_t>(-1);
        std::size_t matchCount = 0;
        const std::size_t n = nodeNames.size();
        if (nodeParentIndices.size() != n) return static_cast<std::size_t>(-1);
        for (std::size_t i = 0; i < n; ++i)
        {
            if (nodeNames[i] != segs.back()) continue;
            bool ok = true;
            std::size_t cur = i;
            for (std::size_t s = segs.size(); s > 0; --s)
            {
                if (cur >= n || nodeNames[cur] != segs[s - 1]) { ok = false; break; }
                if (s == 1) break; // root segment matched
                const std::size_t p = nodeParentIndices[cur];
                if (p == cur || p == static_cast<std::size_t>(-1)) { ok = false; break; }
                cur = p;
            }
            if (ok)
            {
                ++matchCount;
                if (matchCount == 1) found = i;
            }
        }
        return (matchCount == 1) ? found : static_cast<std::size_t>(-1);
    }

    // Evaluate global transform when the bone ref is already resolved.
    // Convention: socketGlobal = boneGlobal * socketLocal
    inline std::optional<glm::mat4> EvaluateSocketGlobalTransform(
        const SkeletonSocket& socket,
        const BoneRef& resolvedBoneRef,
        const SocketEvaluationContext& ctx)
    {
        if (!socket.IsValid()) return std::nullopt;
        if (!resolvedBoneRef.IsValid()) return std::nullopt;
        if (ctx.NodeNames == nullptr || ctx.NodeParentIndices == nullptr || ctx.NodeGlobalMatrices == nullptr) return std::nullopt;
        const auto& names = *ctx.NodeNames;
        const auto& parents = *ctx.NodeParentIndices;
        const auto& globals = *ctx.NodeGlobalMatrices;
        if (names.size() != parents.size() || names.size() != globals.size()) return std::nullopt;

        const std::size_t nodeIndex = ResolveSocketBoneRefNodeIndex(names, parents, resolvedBoneRef);
        if (nodeIndex == static_cast<std::size_t>(-1) || nodeIndex >= globals.size()) return std::nullopt;

        const glm::mat4& boneGlobal = globals[nodeIndex];
        for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) if (!std::isfinite(boneGlobal[c][r])) return std::nullopt;
        return boneGlobal * socket.LocalTransform();
    }
}
