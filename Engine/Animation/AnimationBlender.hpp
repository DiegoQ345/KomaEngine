#pragma once

#include "AnimationEvaluator.hpp"

#include <cmath>
#include <cstddef>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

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
