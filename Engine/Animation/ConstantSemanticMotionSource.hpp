#pragma once

#include "Animation/ISemanticMotionSource.hpp"

namespace KomaEngine::Animation
{
    // 08-159 minimal validation source: returns a constant SemanticPose for any valid time.
    class ConstantSemanticMotionSource final : public ISemanticMotionSource
    {
    public:
        explicit ConstantSemanticMotionSource(std::string id, SemanticPose pose)
            : m_Id(std::move(id)), m_Pose(std::move(pose)) {}

        const char* GetSourceId() const override { return m_Id.c_str(); }

        SemanticMotionSourceResult Evaluate(double absoluteTimeSeconds) const override
        {
            SemanticMotionSourceResult r;
            if (!std::isfinite(absoluteTimeSeconds))
            {
                r.Error = SemanticMotionSourceError::InvalidTime;
                r.Message = "absoluteTimeSeconds is non-finite";
                return r;
            }
            auto v = m_Pose.Validate();
            if (!v.Ok())
            {
                r.Error = SemanticMotionSourceError::InvalidSource;
                r.Message = "constant pose is invalid";
                return r;
            }
            r.Pose = m_Pose;
            r.Error = SemanticMotionSourceError::None;
            return r;
        }

    private:
        std::string m_Id;
        SemanticPose m_Pose;
    };
}
