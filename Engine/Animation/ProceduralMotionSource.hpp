#pragma once

#include "Animation/ISemanticMotionSource.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <cmath>
#include <numbers>
#include <string>

namespace KomaEngine::Animation
{
    struct ProceduralOscillationConfig
    {
        Rig::SemanticRoleKey Role = Rig::SemanticRoleKey(Rig::SemanticRole("Elbow"), Rig::Laterality::Left, std::nullopt);
        float AmplitudeRadians = 0.5f;
        float FrequencyHz = 1.0f;
        float PhaseRadians = 0.0f;
        glm::vec3 AxisLocal{1.0f, 0.0f, 0.0f}; // local axis (will be normalized)
        bool Enabled = true;
    };

    // 08-160: Procedural motion source (code-driven). Mandatory case: elbow oscillation.
    // angle(t) = amplitude * sin(2*pi*frequency*t + phase)
    // delta = angleAxis(angle, normalize(axisLocal))
    class ProceduralMotionSource final : public ISemanticMotionSource
    {
    public:
        ProceduralMotionSource(std::string id, ProceduralOscillationConfig config)
            : m_Id(std::move(id)), m_Config(std::move(config)) {}

        const char* GetSourceId() const override { return m_Id.c_str(); }

        const ProceduralOscillationConfig& GetConfig() const { return m_Config; }
        ProceduralOscillationConfig& GetConfig() { return m_Config; }

        void SetConfig(const ProceduralOscillationConfig& cfg) { m_Config = cfg; }

        SemanticMotionSourceResult Evaluate(double absoluteTimeSeconds) const override
        {
            SemanticMotionSourceResult r;
            if (!std::isfinite(absoluteTimeSeconds))
            {
                r.Error = SemanticMotionSourceError::InvalidTime;
                r.Message = "absoluteTimeSeconds is non-finite";
                return r;
            }
            if (!m_Config.Role.IsValid())
            {
                r.Error = SemanticMotionSourceError::InvalidSource;
                r.Message = "invalid semantic role key";
                return r;
            }
            if (!std::isfinite(m_Config.AmplitudeRadians) || !std::isfinite(m_Config.FrequencyHz) || !std::isfinite(m_Config.PhaseRadians))
            {
                r.Error = SemanticMotionSourceError::InvalidSource;
                r.Message = "non-finite parameters";
                return r;
            }
            if (m_Config.FrequencyHz < 0.0f)
            {
                r.Error = SemanticMotionSourceError::InvalidSource;
                r.Message = "frequency must be >= 0";
                return r;
            }
            const float axisLen = glm::length(m_Config.AxisLocal);
            if (!std::isfinite(axisLen) || axisLen <= 1e-6f)
            {
                r.Error = SemanticMotionSourceError::InvalidSource;
                r.Message = "axis must be non-zero finite vector";
                return r;
            }
            if (!m_Config.Enabled)
            {
                // Disabled: return empty pose (no contribution), not an error.
                r.Error = SemanticMotionSourceError::None;
                r.Message = "disabled";
                return r;
            }

            const float twoPi = 6.28318530717958647692f;
            const float t = static_cast<float>(absoluteTimeSeconds);
            const float angle = m_Config.AmplitudeRadians * std::sin(twoPi * m_Config.FrequencyHz * t + m_Config.PhaseRadians);
            const glm::vec3 axis = m_Config.AxisLocal / axisLen;
            const glm::quat delta = glm::normalize(glm::angleAxis(angle, axis));

            if (!std::isfinite(delta.w) || !std::isfinite(delta.x) || !std::isfinite(delta.y) || !std::isfinite(delta.z))
            {
                r.Error = SemanticMotionSourceError::EvaluationFailed;
                r.Message = "computed quaternion is non-finite";
                return r;
            }

            r.Pose.SetRotation(m_Config.Role, delta);
            r.Error = SemanticMotionSourceError::None;
            return r;
        }

    private:
        std::string m_Id;
        ProceduralOscillationConfig m_Config;
    };
}
