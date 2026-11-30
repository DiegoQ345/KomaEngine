#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <optional>
#include <vector>

struct AnimationCurvePoint
{
    double Time = 0.0;
    float Value = 0.0f;
};

class AnimationCurve
{
public:
    bool AddPoint(double time, float value)
    {
        if (!std::isfinite(time) || !std::isfinite(value))
            return false;
        if (!m_Points.empty() && time < m_Points.back().Time)
            return false;

        for (AnimationCurvePoint& point : m_Points)
        {
            if (point.Time == time)
            {
                point.Value = value;
                return true;
            }
        }

        m_Points.push_back({time, value});
        return true;
    }

    bool SetPoints(const std::vector<AnimationCurvePoint>& points)
    {
        for (const AnimationCurvePoint& point : points)
        {
            if (!std::isfinite(point.Time) || !std::isfinite(point.Value))
                return false;
        }

        std::vector<AnimationCurvePoint> sorted = points;
        std::stable_sort(sorted.begin(), sorted.end(), [](const AnimationCurvePoint& a, const AnimationCurvePoint& b) {
            return a.Time < b.Time;
        });

        std::vector<AnimationCurvePoint> normalized;
        normalized.reserve(sorted.size());
        for (const AnimationCurvePoint& point : sorted)
        {
            if (!normalized.empty() && normalized.back().Time == point.Time)
                normalized.back().Value = point.Value;
            else
                normalized.push_back(point);
        }

        m_Points = std::move(normalized);
        return true;
    }

    void Clear()
    {
        m_Points.clear();
    }

    std::size_t GetPointCount() const { return m_Points.size(); }

    bool IsEmpty() const { return m_Points.empty(); }

    bool GetPoint(std::size_t index, AnimationCurvePoint& out) const
    {
        if (index >= m_Points.size())
            return false;
        out = m_Points[index];
        return true;
    }

    const std::vector<AnimationCurvePoint>& GetPoints() const { return m_Points; }

    std::optional<float> Evaluate(double time) const
    {
        if (!std::isfinite(time) || m_Points.empty())
            return std::nullopt;
        if (m_Points.size() == 1 || time <= m_Points.front().Time)
            return m_Points.front().Value;
        if (time >= m_Points.back().Time)
            return m_Points.back().Value;

        const auto next = std::lower_bound(
            m_Points.begin(),
            m_Points.end(),
            time,
            [](const AnimationCurvePoint& point, double value) { return point.Time < value; }
        );
        if (next == m_Points.begin() || next == m_Points.end())
            return std::nullopt;

        const auto previous = next - 1;
        const double duration = next->Time - previous->Time;
        if (!(duration > 0.0) || !std::isfinite(duration))
            return std::nullopt;

        const double alpha = (time - previous->Time) / duration;
        const double value = static_cast<double>(previous->Value) +
            alpha * (static_cast<double>(next->Value) - static_cast<double>(previous->Value));
        if (!std::isfinite(value))
            return std::nullopt;
        return static_cast<float>(value);
    }

    bool Evaluate(double time, float& out) const
    {
        const std::optional<float> value = Evaluate(time);
        if (!value.has_value())
            return false;
        out = *value;
        return true;
    }

private:
    std::vector<AnimationCurvePoint> m_Points;
};
