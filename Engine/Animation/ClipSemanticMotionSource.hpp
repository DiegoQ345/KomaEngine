#pragma once

#include "Animation/ISemanticMotionSource.hpp"
#include "Animation/MotionClip.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

namespace KomaEngine::Animation
{
    // 08-159 minimal validation source: samples an Animation::MotionClip into a SemanticPose.
    //
    // Convention (explicit):
    // - MotionJointSample.Rotation is mapped directly to SemanticPose local delta for the same role key.
    //   This assumes the clip was authored/exported in the same local-delta space (identity reference)
    //   or that the caller prepared the fixture accordingly. It does NOT run retargeting.
    // - MotionJointSample.Position is not mapped to SemanticPose joint rotations (SemanticPose has no
    //   per-joint positions). Root position/rotation are mapped when present.
    // - Time is absolute seconds; sampling is deterministic (clamp to range).
    class ClipSemanticMotionSource final : public ISemanticMotionSource
    {
    public:
        ClipSemanticMotionSource(std::string id, MotionClip clip)
            : m_Id(std::move(id)), m_Clip(std::move(clip)) {}

        const char* GetSourceId() const override { return m_Id.c_str(); }
        const MotionClip& GetClip() const { return m_Clip; }

        SemanticMotionSourceResult Evaluate(double absoluteTimeSeconds) const override
        {
            SemanticMotionSourceResult r;
            if (!std::isfinite(absoluteTimeSeconds))
            {
                r.Error = SemanticMotionSourceError::InvalidTime;
                r.Message = "absoluteTimeSeconds is non-finite";
                return r;
            }
            if (m_Clip.Frames.empty())
            {
                r.Error = SemanticMotionSourceError::InvalidSource;
                r.Message = "clip has no frames";
                return r;
            }

            // Find bracketing frames (frames assumed sorted by timestamp; handle unsorted defensively by linear scan).
            const MotionFrame* a = &m_Clip.Frames.front();
            const MotionFrame* b = &m_Clip.Frames.back();
            // Clamp
            if (absoluteTimeSeconds <= m_Clip.Frames.front().TimestampSeconds)
            {
                r.Pose = PoseFromFrame(m_Clip.Frames.front());
                r.Error = SemanticMotionSourceError::None;
                return r;
            }
            if (absoluteTimeSeconds >= m_Clip.Frames.back().TimestampSeconds)
            {
                r.Pose = PoseFromFrame(m_Clip.Frames.back());
                r.Error = SemanticMotionSourceError::None;
                return r;
            }
            // Find interval [i, i+1]
            std::size_t i0 = 0;
            for (std::size_t i = 0; i + 1 < m_Clip.Frames.size(); ++i)
            {
                double t0 = m_Clip.Frames[i].TimestampSeconds;
                double t1 = m_Clip.Frames[i + 1].TimestampSeconds;
                if (absoluteTimeSeconds >= t0 && absoluteTimeSeconds <= t1)
                {
                    i0 = i;
                    break;
                }
            }
            a = &m_Clip.Frames[i0];
            b = &m_Clip.Frames[std::min(i0 + 1, m_Clip.Frames.size() - 1)];
            double t0 = a->TimestampSeconds;
            double t1 = b->TimestampSeconds;
            float alpha = 0.0f;
            if (t1 > t0)
            {
                double denom = t1 - t0;
                alpha = static_cast<float>((absoluteTimeSeconds - t0) / denom);
            }
            alpha = std::clamp(alpha, 0.0f, 1.0f);

            r.Pose = BlendFramePoses(*a, *b, alpha);
            r.Error = SemanticMotionSourceError::None;
            return r;
        }

    private:
        static bool IsFiniteQuat(const glm::quat& q)
        {
            return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && glm::length(q) > 1e-6f;
        }

        static glm::quat NQuat(const glm::quat& q) { return glm::normalize(q); }

        static SemanticPose PoseFromFrame(const MotionFrame& frame)
        {
            SemanticPose pose;
            for (const auto& j : frame.Joints)
            {
                if (!j.Joint.IsValid()) continue;
                if (j.Rotation.has_value() && IsFiniteQuat(*j.Rotation))
                {
                    pose.SetRotation(j.Joint, NQuat(*j.Rotation));
                }
            }
            if (frame.Root.has_value())
            {
                if (frame.Root->Position.has_value() && IsFinite(frame.Root->Position.value()))
                    pose.SetRootPosition(frame.Root->Position.value());
                if (frame.Root->Rotation.has_value() && IsFiniteQuat(frame.Root->Rotation.value()))
                    pose.SetRootRotation(NQuat(frame.Root->Rotation.value()));
            }
            return pose;
        }

        static SemanticPose BlendFramePoses(const MotionFrame& a, const MotionFrame& b, float alpha)
        {
            SemanticPose pa = PoseFromFrame(a);
            SemanticPose pb = PoseFromFrame(b);
            std::vector<std::string> issues;
            // Use existing deterministic interpolation policy from SemanticPose.
            return InterpolateSemanticPose(pa, pb, alpha, &issues);
        }

        std::string m_Id;
        MotionClip m_Clip;
    };
}
