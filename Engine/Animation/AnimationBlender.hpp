#pragma once

#include "AnimationEvaluator.hpp"
#include "Animation/SemanticBodyMask.hpp"
#include "Animation/SemanticPose.hpp"

#include <cmath>
#include <cstddef>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace KomaEngine::Animation
{
    enum class SemanticBlendMode : std::uint8_t
    {
        Override = 0, // replace/blend toward layer pose
        Additive = 1  // add layer delta on top of base (weighted)
    };

    // 08-162: SemanticPose blending utilities (extends AnimationBlender responsibilities to SemanticPose).
    // - Rotations: SLERP (quaternion).
    // - Positions/scales: LERP.
    // - Mask: only allowed roles/root/scale are affected.
    // - Missing roles in layer: do not invent identity; base remains unchanged for that role.
    // - Missing roles in base: for Override, role may be adopted from layer when masked+present (deterministic);
    //   for Additive, no base means additive has nothing to apply to (role remains absent) unless explicitly desired.
    // - Inputs are not mutated.

    inline glm::quat SlerpShortest(const glm::quat& a, const glm::quat& b, float t)
    {
        glm::quat qa = glm::normalize(a);
        glm::quat qb = glm::normalize(b);
        if (glm::dot(qa, qb) < 0.0f) qb = glm::quat(-qb.w, -qb.x, -qb.y, -qb.z);
        t = std::clamp(t, 0.0f, 1.0f);
        return glm::normalize(glm::slerp(qa, qb, t));
    }

    inline SemanticPose BlendSemanticPoseOverride(const SemanticPose& base, const SemanticPose& layer,
                                                  float weight, const SemanticBodyMask& mask = SemanticBodyMask::FullBody())
    {
        SemanticPose out = base;
        if (!std::isfinite(weight)) weight = 0.0f;
        weight = std::clamp(weight, 0.0f, 1.0f);
        if (weight <= 0.0f) return out;

        // Roles present in layer: blend/override only when mask allows.
        for (const auto& r : layer.GetRotations())
        {
            if (!mask.AllowsRole(r.Key)) continue;
            auto bq = base.GetRotation(r.Key);
            if (bq.Status == SemanticPoseRoleStatus::Found)
            {
                out.SetRotation(r.Key, SlerpShortest(*bq.LocalDelta, r.LocalDelta, weight));
            }
            else
            {
                // Base missing role: apply layer as weighted from identity to avoid inventing base data.
                out.SetRotation(r.Key, SlerpShortest(glm::quat(1,0,0,0), r.LocalDelta, weight));
            }
        }
        // Roles present only in base remain untouched (already in out).

        if (mask.IncludesRootPosition() && layer.Root().HasPosition)
        {
            if (base.Root().HasPosition)
                out.SetRootPosition(base.Root().Position + (layer.Root().Position - base.Root().Position) * weight);
            else
                out.SetRootPosition(layer.Root().Position * weight);
        }
        if (mask.IncludesRootRotation() && layer.Root().HasRotation)
        {
            if (base.Root().HasRotation)
                out.SetRootRotation(SlerpShortest(base.Root().Rotation, layer.Root().Rotation, weight));
            else
                out.SetRootRotation(SlerpShortest(glm::quat(1,0,0,0), layer.Root().Rotation, weight));
        }
        if (mask.IncludesBodyScale() && layer.GetBodyScale().has_value())
        {
            if (base.GetBodyScale().has_value())
                out.SetBodyScale(*base.GetBodyScale() + (*layer.GetBodyScale() - *base.GetBodyScale()) * weight);
            else
                out.SetBodyScale(*layer.GetBodyScale());
        }
        return out;
    }

    inline SemanticPose BlendSemanticPoseAdditive(const SemanticPose& base, const SemanticPose& additiveDelta,
                                                  float weight, const SemanticBodyMask& mask = SemanticBodyMask::FullBody())
    {
        SemanticPose out = base;
        if (!std::isfinite(weight)) weight = 0.0f;
        weight = std::clamp(weight, 0.0f, 1.0f);
        if (weight <= 0.0f) return out;

        for (const auto& r : additiveDelta.GetRotations())
        {
            if (!mask.AllowsRole(r.Key)) continue;
            auto bq = base.GetRotation(r.Key);
            if (bq.Status != SemanticPoseRoleStatus::Found) continue; // additive needs a base
            // Apply weighted additive delta on top of base: base * slerp(identity, delta, weight)
            glm::quat deltaW = SlerpShortest(glm::quat(1,0,0,0), r.LocalDelta, weight);
            out.SetRotation(r.Key, glm::normalize(glm::normalize(*bq.LocalDelta) * deltaW));
        }

        // Root additive (position as offset, rotation as delta, scale as multiplicative offset)
        if (mask.IncludesRootPosition() && additiveDelta.Root().HasPosition && base.Root().HasPosition)
        {
            out.SetRootPosition(base.Root().Position + additiveDelta.Root().Position * weight);
        }
        if (mask.IncludesRootRotation() && additiveDelta.Root().HasRotation && base.Root().HasRotation)
        {
            glm::quat deltaW = SlerpShortest(glm::quat(1,0,0,0), additiveDelta.Root().Rotation, weight);
            out.SetRootRotation(glm::normalize(glm::normalize(base.Root().Rotation) * deltaW));
        }
        if (mask.IncludesBodyScale() && additiveDelta.GetBodyScale().has_value() && base.GetBodyScale().has_value())
        {
            // Treat additive scale as offset from 1.0
            float deltaS = (*additiveDelta.GetBodyScale() - 1.0f) * weight;
            out.SetBodyScale(*base.GetBodyScale() + deltaS);
        }
        return out;
    }

    inline SemanticPose BlendSemanticPose(const SemanticPose& base, const SemanticPose& layer,
                                          SemanticBlendMode mode, float weight,
                                          const SemanticBodyMask& mask = SemanticBodyMask::FullBody())
    {
        if (mode == SemanticBlendMode::Additive)
            return BlendSemanticPoseAdditive(base, layer, weight, mask);
        return BlendSemanticPoseOverride(base, layer, weight, mask);
    }
}


class AnimationBlender
{
public:
    bool SetWeight(float weight)
    {
        if (!std::isfinite(weight) || weight < 0.0f || weight > 1.0f)
            return false;
        m_Weight = weight;
        return true;
    }

    float GetWeight() const { return m_Weight; }

    bool Blend(
        const std::vector<EvaluatedAnimationTrack>& a,
        const std::vector<EvaluatedAnimationTrack>& b
    )
    {
        std::unordered_map<std::size_t, const EvaluatedAnimationTrack*> byIndexB;
        byIndexB.reserve(b.size());
        for (const EvaluatedAnimationTrack& track : b)
            byIndexB.emplace(track.NodeIndex, &track);

        std::vector<EvaluatedAnimationTrack> result;
        result.reserve(a.size() + b.size());
        std::unordered_set<std::size_t> emitted;

        for (const EvaluatedAnimationTrack& trackA : a)
        {
            if (!emitted.insert(trackA.NodeIndex).second)
                continue;
            const auto it = byIndexB.find(trackA.NodeIndex);
            result.push_back(it == byIndexB.end() ? trackA : BlendTracks(trackA, *it->second));
        }

        for (const EvaluatedAnimationTrack& trackB : b)
        {
            if (emitted.insert(trackB.NodeIndex).second)
                result.push_back(trackB);
        }

        m_Result = std::move(result);
        return true;
    }

    bool Blend(
        const std::vector<EvaluatedAnimationTrack>& a,
        const std::vector<EvaluatedAnimationTrack>& b,
        float weight
    )
    {
        if (!SetWeight(weight))
            return false;
        return Blend(a, b);
    }

    const std::vector<EvaluatedAnimationTrack>& GetResult() const { return m_Result; }

private:
    static bool IsFinite(const glm::vec3& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    }

    static bool IsUsable(const glm::quat& value)
    {
        return std::isfinite(value.w) && std::isfinite(value.x) &&
               std::isfinite(value.y) && std::isfinite(value.z) &&
               glm::length(value) > 1e-8f;
    }

    static glm::quat BlendRotation(const glm::quat& a, const glm::quat& b, float weight)
    {
        glm::quat left = glm::normalize(a);
        glm::quat right = glm::normalize(b);
        float dot = glm::dot(left, right);
        if (dot < 0.0f)
        {
            right = glm::quat(-right.w, -right.x, -right.y, -right.z);
            dot = -dot;
        }
        dot = glm::clamp(dot, -1.0f, 1.0f);
        if (dot > 0.9995f)
            return glm::normalize(glm::mix(left, right, weight));
        return glm::normalize(glm::slerp(left, right, weight));
    }

    EvaluatedAnimationTrack BlendTracks(
        const EvaluatedAnimationTrack& a,
        const EvaluatedAnimationTrack& b
    ) const
    {
        EvaluatedAnimationTrack result;
        result.NodeIndex = a.NodeIndex;
        result.NodeName = a.NodeName.empty() ? b.NodeName : a.NodeName;

        const bool positionA = a.HasPosition && IsFinite(a.Position);
        const bool positionB = b.HasPosition && IsFinite(b.Position);
        if (positionA && positionB)
        {
            result.HasPosition = true;
            result.Position = glm::mix(a.Position, b.Position, m_Weight);
        }
        else if (positionA)
        {
            result.HasPosition = true;
            result.Position = a.Position;
        }
        else if (positionB)
        {
            result.HasPosition = true;
            result.Position = b.Position;
        }

        const bool rotationA = a.HasRotation && IsUsable(a.Rotation);
        const bool rotationB = b.HasRotation && IsUsable(b.Rotation);
        if (rotationA && rotationB)
        {
            result.HasRotation = true;
            result.Rotation = BlendRotation(a.Rotation, b.Rotation, m_Weight);
        }
        else if (rotationA)
        {
            result.HasRotation = true;
            result.Rotation = glm::normalize(a.Rotation);
        }
        else if (rotationB)
        {
            result.HasRotation = true;
            result.Rotation = glm::normalize(b.Rotation);
        }

        const bool scaleA = a.HasScale && IsFinite(a.Scale);
        const bool scaleB = b.HasScale && IsFinite(b.Scale);
        if (scaleA && scaleB)
        {
            result.HasScale = true;
            result.Scale = glm::mix(a.Scale, b.Scale, m_Weight);
        }
        else if (scaleA)
        {
            result.HasScale = true;
            result.Scale = a.Scale;
        }
        else if (scaleB)
        {
            result.HasScale = true;
            result.Scale = b.Scale;
        }

        return result;
    }

    float m_Weight = 0.5f;
    std::vector<EvaluatedAnimationTrack> m_Result;
};
