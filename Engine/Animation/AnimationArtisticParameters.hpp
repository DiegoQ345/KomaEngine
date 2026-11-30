#pragma once

#include <cmath>

struct AnimationArtisticParameters
{
    AnimationArtisticParameters() = default;

    static AnimationArtisticParameters Defaults()
    {
        return AnimationArtisticParameters{};
    }

    static bool IsValidValue(float value)
    {
        return std::isfinite(value) && value >= 0.0f;
    }

    float GetAnticipation() const { return m_Anticipation; }
    float GetExaggeration() const { return m_Exaggeration; }
    float GetImpact() const { return m_Impact; }
    float GetSnappiness() const { return m_Snappiness; }
    float GetFollowThrough() const { return m_FollowThrough; }
    float GetRecovery() const { return m_Recovery; }

    bool SetAnticipation(float value)
    {
        return SetIfValid(m_Anticipation, value);
    }

    bool SetExaggeration(float value)
    {
        return SetIfValid(m_Exaggeration, value);
    }

    bool SetImpact(float value)
    {
        return SetIfValid(m_Impact, value);
    }

    bool SetSnappiness(float value)
    {
        return SetIfValid(m_Snappiness, value);
    }

    bool SetFollowThrough(float value)
    {
        return SetIfValid(m_FollowThrough, value);
    }

    bool SetRecovery(float value)
    {
        return SetIfValid(m_Recovery, value);
    }

    bool SetAll(
        float anticipation,
        float exaggeration,
        float impact,
        float snappiness,
        float followThrough,
        float recovery
    )
    {
        if (!IsValidValue(anticipation) || !IsValidValue(exaggeration) ||
            !IsValidValue(impact) || !IsValidValue(snappiness) ||
            !IsValidValue(followThrough) || !IsValidValue(recovery))
            return false;

        m_Anticipation = anticipation;
        m_Exaggeration = exaggeration;
        m_Impact = impact;
        m_Snappiness = snappiness;
        m_FollowThrough = followThrough;
        m_Recovery = recovery;
        return true;
    }

    bool Set(const AnimationArtisticParameters& other)
    {
        if (!other.IsValid())
            return false;
        *this = other;
        return true;
    }

    void Reset()
    {
        *this = AnimationArtisticParameters{};
    }

    bool IsValid() const
    {
        return IsValidValue(m_Anticipation) &&
               IsValidValue(m_Exaggeration) &&
               IsValidValue(m_Impact) &&
               IsValidValue(m_Snappiness) &&
               IsValidValue(m_FollowThrough) &&
               IsValidValue(m_Recovery);
    }

    bool operator==(const AnimationArtisticParameters&) const = default;

private:
    static bool SetIfValid(float& target, float value)
    {
        if (!IsValidValue(value))
            return false;
        target = value;
        return true;
    }

    float m_Anticipation = 0.0f;
    float m_Exaggeration = 1.0f;
    float m_Impact = 1.0f;
    float m_Snappiness = 1.0f;
    float m_FollowThrough = 1.0f;
    float m_Recovery = 1.0f;
};
