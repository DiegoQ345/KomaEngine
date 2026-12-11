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

    namespace Detail
    {
        inline bool IsFiniteMat4(const glm::mat4& m)
        {
            for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) if (!std::isfinite(m[c][r])) return false;
            return true;
        }

        inline bool DecomposeTRS(const glm::mat4& m, glm::vec3& t, glm::quat& r, glm::vec3& s)
        {
            if (!IsFiniteMat4(m)) return false;
            t = glm::vec3(m[3]);
            glm::vec3 col0(m[0]); glm::vec3 col1(m[1]); glm::vec3 col2(m[2]);
            s.x = glm::length(col0); s.y = glm::length(col1); s.z = glm::length(col2);
            const float eps = 1e-6f;
            if (s.x < eps || s.y < eps || s.z < eps) return false;
            if (!std::isfinite(s.x) || !std::isfinite(s.y) || !std::isfinite(s.z)) return false;
            glm::mat3 rotM;
            rotM[0] = col0 / s.x; rotM[1] = col1 / s.y; rotM[2] = col2 / s.z;
            if (glm::determinant(rotM) < 0.0f) { s.x = -s.x; rotM[0] = -rotM[0]; }
            r = glm::quat_cast(rotM);
            const float qlen = glm::length(r);
            if (!std::isfinite(qlen) || qlen <= 1e-6f) return false;
            r = r / qlen;
            if (r.w < 0.0f) r = -r;
            return true;
        }
    }

    // Evaluate global transform when the bone ref is already resolved.
    // Semantics (08-175AM):
    // - LocalPosition: offset in bone-local axes, oriented by bone rotation but NOT scaled by bone inherited scale
    //   (prevents FBX import scale, e.g. 100, from amplifying offsets). Position = boneT + boneR * LocalPosition.
    // - LocalRotation: relative to bone orientation. Rotation = normalize(boneR * LocalRotation).
    // - LocalScale: composed with inherited bone scale. Scale = boneS * LocalScale (scale inheritance preserved).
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
        if (!Detail::IsFiniteMat4(boneGlobal)) return std::nullopt;

        glm::vec3 boneT{0.0f};
        glm::quat boneR{1.0f, 0.0f, 0.0f, 0.0f};
        glm::vec3 boneS{1.0f};
        if (!Detail::DecomposeTRS(boneGlobal, boneT, boneR, boneS)) return std::nullopt;

        glm::quat localR = socket.LocalRotation;
        const float qlen = glm::length(localR);
        if (std::isfinite(qlen) && qlen > 1e-6f) localR = localR / qlen; else localR = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);

        const glm::vec3 worldPos = boneT + (boneR * socket.LocalPosition);
        glm::quat worldRot = glm::normalize(boneR * localR);
        if (worldRot.w < 0.0f) worldRot = -worldRot;
        const glm::vec3 worldScale = boneS * socket.LocalScale;

        const glm::mat4 T = glm::translate(glm::mat4(1.0f), worldPos);
        const glm::mat4 R = glm::mat4_cast(worldRot);
        const glm::mat4 S = glm::scale(glm::mat4(1.0f), worldScale);
        return T * R * S;
    }
}
