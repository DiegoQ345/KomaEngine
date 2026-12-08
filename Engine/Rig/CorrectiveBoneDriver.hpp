#pragma once

#include "Rig/BoneRef.hpp"
#include "Rig/SemanticRole.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace KomaEngine::Rig
{
    // 08-167: Minimal corrective driver config (profile extension, additive/compatible).
    // - Driver measures an angular component of a semantic role delta (local space) around a configured axis.
    // - Curve maps measured angle (degrees) -> scalar weight [0..1] (linear interpolation between points).
    // - Output: corrective local rotation delta = slerp(identity, MaxRotationDelta, weight).
    //   This is applied relative to ReferencePose (never accumulated).

    struct CorrectiveDriverCurvePoint
    {
        float AngleDegrees = 0.0f; // input
        float Weight = 0.0f;       // output [0..1]
    };

    struct CorrectiveBoneDriverConfig
    {
        std::string Id;                 // stable identifier
        BoneRef CorrectiveBone;         // bone to receive corrective transform
        SemanticRoleKey DriverRole;     // semantic role providing the driving delta
        glm::vec3 MeasurementAxisLocal{1.0f, 0.0f, 0.0f}; // axis in driver's local space (normalized on use)
        std::vector<CorrectiveDriverCurvePoint> Curve;    // sorted by AngleDegrees ascending
        glm::quat MaxRotationDelta{1.0f, 0.0f, 0.0f, 0.0f}; // corrective at weight=1 (local delta)
        bool Enabled = true;
    };

    namespace CorrectiveDriverRules
    {
        inline bool IsFiniteFloat(float v) { return std::isfinite(v); }

        inline bool IsValidCurve(const std::vector<CorrectiveDriverCurvePoint>& curve)
        {
            if (curve.size() < 2) return false;
            float prev = -INFINITY;
            for (const auto& p : curve)
            {
                if (!IsFiniteFloat(p.AngleDegrees) || !IsFiniteFloat(p.Weight)) return false;
                if (p.Weight < 0.0f || p.Weight > 1.0f) return false;
                if (p.AngleDegrees < prev) return false; // must be sorted ascending (allow equal? no, reject equal for clarity)
                if (p.AngleDegrees == prev) return false;
                prev = p.AngleDegrees;
            }
            return true;
        }

        inline float EvaluateCurve(const std::vector<CorrectiveDriverCurvePoint>& curve, float angleDeg)
        {
            if (curve.empty()) return 0.0f;
            if (!IsFiniteFloat(angleDeg)) return 0.0f;
            // No extrapolation: clamp to end values.
            if (angleDeg <= curve.front().AngleDegrees) return curve.front().Weight;
            if (angleDeg >= curve.back().AngleDegrees) return curve.back().Weight;
            for (std::size_t i = 1; i < curve.size(); ++i)
            {
                const auto& a = curve[i - 1];
                const auto& b = curve[i];
                if (angleDeg >= a.AngleDegrees && angleDeg <= b.AngleDegrees)
                {
                    const float denom = (b.AngleDegrees - a.AngleDegrees);
                    if (std::fabs(denom) <= 1e-8f) return a.Weight;
                    const float t = (angleDeg - a.AngleDegrees) / denom;
                    return a.Weight + (b.Weight - a.Weight) * std::clamp(t, 0.0f, 1.0f);
                }
            }
            return curve.back().Weight;
        }
    }
}
