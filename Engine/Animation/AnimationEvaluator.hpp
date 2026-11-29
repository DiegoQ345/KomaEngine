#pragma once

#include "AnimationPlayer.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

struct EvaluatedAnimationTrack
{
    std::size_t NodeIndex = static_cast<std::size_t>(-1);
    std::string NodeName;
    bool HasPosition = false;
    glm::vec3 Position{0.0f};
    bool HasRotation = false;
    glm::quat Rotation{1.0f, 0.0f, 0.0f, 0.0f};
    bool HasScale = false;
    glm::vec3 Scale{1.0f};
};

class AnimationEvaluator
{
public:
    std::vector<EvaluatedAnimationTrack> Evaluate(const KomaEngine::AnimationClip& clip, float seconds) const
    {
        std::vector<EvaluatedAnimationTrack> result;
        result.reserve(clip.Tracks.size());
        const double tps = clip.TicksPerSecond;
        const bool validTime = std::isfinite(seconds) && std::isfinite(tps) && tps > 0.0;
        const double ticks = validTime ? static_cast<double>(seconds) * tps : 0.0;

        for (const KomaEngine::AnimationTrack& track : clip.Tracks)
        {
            EvaluatedAnimationTrack evaluated;
            evaluated.NodeIndex = track.NodeIndex;
            evaluated.NodeName = track.NodeName;
            if (validTime)
            {
                evaluated.HasPosition = EvaluateKeys(track.PositionKeys, ticks, evaluated.Position);
                evaluated.HasRotation = EvaluateKeys(track.RotationKeys, ticks, evaluated.Rotation);
                evaluated.HasScale = EvaluateKeys(track.ScaleKeys, ticks, evaluated.Scale);
            }
            result.push_back(std::move(evaluated));
        }
        return result;
    }

    std::vector<EvaluatedAnimationTrack> Evaluate(const AnimationPlayer& player) const
    {
        const KomaEngine::AnimationClip* clip = player.GetClip();
        if (clip == nullptr)
            return {};
        return Evaluate(*clip, player.GetTime());
    }

    EvaluatedAnimationTrack EvaluateTrack(
        const KomaEngine::AnimationTrack& track,
        float seconds,
        double ticksPerSecond
    ) const
    {
        EvaluatedAnimationTrack evaluated;
        evaluated.NodeIndex = track.NodeIndex;
        evaluated.NodeName = track.NodeName;
        if (!std::isfinite(seconds) || !std::isfinite(ticksPerSecond) || ticksPerSecond <= 0.0)
            return evaluated;

        const double ticks = static_cast<double>(seconds) * ticksPerSecond;
        evaluated.HasPosition = EvaluateKeys(track.PositionKeys, ticks, evaluated.Position);
        evaluated.HasRotation = EvaluateKeys(track.RotationKeys, ticks, evaluated.Rotation);
        evaluated.HasScale = EvaluateKeys(track.ScaleKeys, ticks, evaluated.Scale);
        return evaluated;
    }

private:
    template <typename Key>
    static bool IsSortedByTime(const std::vector<Key>& keys)
    {
        return std::is_sorted(keys.begin(), keys.end(), [](const Key& a, const Key& b) {
            return a.Time < b.Time;
        });
    }

    static bool IsFinite(const glm::vec3& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    }

    static bool IsFinite(const glm::quat& value)
    {
        return std::isfinite(value.w) && std::isfinite(value.x) &&
               std::isfinite(value.y) && std::isfinite(value.z);
    }

    static bool IsUsable(const glm::quat& value)
    {
        return IsFinite(value) && glm::length(value) > 1e-8f;
    }

    static bool FirstValidVector(const std::vector<KomaEngine::PositionKey>& keys, glm::vec3& out)
    {
        for (const auto& key : keys)
        {
            if (IsFinite(key.Value))
            {
                out = key.Value;
                return true;
            }
        }
        return false;
    }

    static bool FirstValidVector(const std::vector<KomaEngine::ScaleKey>& keys, glm::vec3& out)
    {
        for (const auto& key : keys)
        {
            if (IsFinite(key.Value))
            {
                out = key.Value;
                return true;
            }
        }
        return false;
    }

    static bool FirstValidQuaternion(const std::vector<KomaEngine::RotationKey>& keys, glm::quat& out)
    {
        for (const auto& key : keys)
        {
            if (IsUsable(key.Value))
            {
                out = glm::normalize(key.Value);
                return true;
            }
        }
        return false;
    }

    template <typename Key>
    static const Key* FindKeyAtOrAfter(const std::vector<Key>& keys, double ticks)
    {
        const auto it = std::lower_bound(keys.begin(), keys.end(), ticks, [](const Key& key, double value) {
            return key.Time < value;
        });
        return it == keys.end() ? nullptr : &(*it);
    }

    static bool EvaluateKeys(const std::vector<KomaEngine::PositionKey>& keys, double ticks, glm::vec3& out)
    {
        if (keys.empty()) return false;
        if (!IsSortedByTime(keys)) return FirstValidVector(keys, out);
        if (ticks <= keys.front().Time) return FirstValidVector(keys, out);
        if (ticks >= keys.back().Time)
        {
            for (auto it = keys.rbegin(); it != keys.rend(); ++it)
            {
                if (IsFinite(it->Value)) { out = it->Value; return true; }
            }
            return false;
        }

        const KomaEngine::PositionKey* next = FindKeyAtOrAfter(keys, ticks);
        if (next == nullptr || next == keys.data()) return FirstValidVector(keys, out);
        const KomaEngine::PositionKey* prev = next - 1;
        if (!IsFinite(prev->Value)) return FirstValidVector(keys, out);
        if (!IsFinite(next->Value)) { out = prev->Value; return true; }
        if (next->Time <= prev->Time) { out = prev->Value; return true; }

        const double alpha = (ticks - prev->Time) / (next->Time - prev->Time);
        out = glm::mix(prev->Value, next->Value, static_cast<float>(alpha));
        return IsFinite(out);
    }

    static bool EvaluateKeys(const std::vector<KomaEngine::ScaleKey>& keys, double ticks, glm::vec3& out)
    {
        if (keys.empty()) return false;
        if (!IsSortedByTime(keys)) return FirstValidVector(keys, out);
        if (ticks <= keys.front().Time) return FirstValidVector(keys, out);
        if (ticks >= keys.back().Time)
        {
            for (auto it = keys.rbegin(); it != keys.rend(); ++it)
            {
                if (IsFinite(it->Value)) { out = it->Value; return true; }
            }
            return false;
        }

        const KomaEngine::ScaleKey* next = FindKeyAtOrAfter(keys, ticks);
        if (next == nullptr || next == keys.data()) return FirstValidVector(keys, out);
        const KomaEngine::ScaleKey* prev = next - 1;
        if (!IsFinite(prev->Value)) return FirstValidVector(keys, out);
        if (!IsFinite(next->Value)) { out = prev->Value; return true; }
        if (next->Time <= prev->Time) { out = prev->Value; return true; }

        const double alpha = (ticks - prev->Time) / (next->Time - prev->Time);
        out = glm::mix(prev->Value, next->Value, static_cast<float>(alpha));
        return IsFinite(out);
    }

    static bool EvaluateKeys(const std::vector<KomaEngine::RotationKey>& keys, double ticks, glm::quat& out)
    {
        if (keys.empty()) return false;
        if (!IsSortedByTime(keys)) return FirstValidQuaternion(keys, out);
        if (ticks <= keys.front().Time) return FirstValidQuaternion(keys, out);
        if (ticks >= keys.back().Time)
        {
            for (auto it = keys.rbegin(); it != keys.rend(); ++it)
            {
                if (IsUsable(it->Value)) { out = glm::normalize(it->Value); return true; }
            }
            return false;
        }

        const KomaEngine::RotationKey* next = FindKeyAtOrAfter(keys, ticks);
        if (next == nullptr || next == keys.data()) return FirstValidQuaternion(keys, out);
        const KomaEngine::RotationKey* prev = next - 1;
        if (!IsUsable(prev->Value)) return FirstValidQuaternion(keys, out);
        if (!IsUsable(next->Value)) { out = glm::normalize(prev->Value); return true; }
        if (next->Time <= prev->Time) { out = glm::normalize(prev->Value); return true; }

        glm::quat a = glm::normalize(prev->Value);
        glm::quat b = glm::normalize(next->Value);
        float dot = glm::dot(a, b);
        if (dot < 0.0f)
        {
            b = glm::quat(-b.w, -b.x, -b.y, -b.z);
            dot = -dot;
        }
        dot = glm::clamp(dot, -1.0f, 1.0f);

        const double alpha = (ticks - prev->Time) / (next->Time - prev->Time);
        const float t = static_cast<float>(alpha);
        if (dot > 0.9995f)
            out = glm::normalize(glm::mix(a, b, t));
        else
            out = glm::normalize(glm::slerp(a, b, t));
        return IsUsable(out);
    }
};
