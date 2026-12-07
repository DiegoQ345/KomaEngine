#pragma once

#include "Animation/SemanticPose.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace KomaEngine::Animation
{
    enum class SemanticMotionSourceError : std::uint8_t
    {
        None = 0,
        InvalidTime,
        InvalidSource,
        EvaluationFailed
    };

    struct SemanticMotionSourceResult
    {
        SemanticPose Pose;
        SemanticMotionSourceError Error = SemanticMotionSourceError::None;
        std::string Message;
        std::vector<Rig::SemanticRoleKey> MissingRoles; // roles absent/unavailable for this evaluation

        bool Ok() const { return Error == SemanticMotionSourceError::None; }
    };

    // 08-159: Minimal semantic motion source contract.
    // - Evaluates by explicit absolute time (seconds).
    // - Deterministic for same input state + same time.
    // - Must not mutate source data or a caller-provided reference pose.
    // - Returns SemanticPose (semantic roles, no bone indices).
    class ISemanticMotionSource
    {
    public:
        virtual ~ISemanticMotionSource() = default;

        // Human-stable identifier for diagnostics/registration.
        virtual const char* GetSourceId() const = 0;

        // Evaluate pose at absolute time (seconds). Implementations must not use accumulated DeltaTime.
        virtual SemanticMotionSourceResult Evaluate(double absoluteTimeSeconds) const = 0;
    };
}
