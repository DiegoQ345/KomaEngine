#pragma once

#include "Animation/ISemanticMotionSource.hpp"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <optional>
#include <string>

namespace KomaEngine::Animation
{
    // 08-160: Manual motion source.
    // Explicit semantic API for authoring/querying role local-delta rotations.
    // No bone indices, no skeleton/model mutation.
    class ManualMotionSource final : public ISemanticMotionSource
    {
    public:
        explicit ManualMotionSource(std::string id) : m_Id(std::move(id)) {}

        const char* GetSourceId() const override { return m_Id.c_str(); }

        bool SetRoleRotation(const Rig::SemanticRoleKey& key, const glm::quat& localDelta, std::string* error = nullptr)
        {
            if (!key.IsValid())
            {
                if (error) *error = "invalid semantic role key";
                return false;
            }
            if (!IsFiniteQuat(localDelta))
            {
                if (error) *error = "invalid quaternion (non-finite or zero length)";
                return false;
            }
            const bool ok = m_Pose.SetRotation(key, glm::normalize(localDelta));
            if (!ok && error) *error = "SemanticPose rejected rotation";
            return ok;
        }

        std::optional<glm::quat> GetRoleRotation(const Rig::SemanticRoleKey& key) const
        {
            auto q = m_Pose.GetRotation(key);
            if (q.Status == SemanticPoseRoleStatus::Found && q.LocalDelta != nullptr)
                return *q.LocalDelta;
            return std::nullopt;
        }

        bool ResetRole(const Rig::SemanticRoleKey& key, std::string* error = nullptr)
        {
            if (!key.IsValid())
            {
                if (error) *error = "invalid semantic role key";
                return false;
            }
            const bool removed = m_Pose.RemoveRotation(key);
            if (!removed && error) *error = "role not set";
            return removed;
        }

        bool HasRole(const Rig::SemanticRoleKey& key) const
        {
            return m_Pose.HasRotation(key);
        }

        // Evaluate returns a copy of the authored pose. Time is accepted for interface compatibility
        // but does not change the manual pose (deterministic, explicit).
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
                r.Message = "manual pose is invalid";
                return r;
            }
            r.Pose = m_Pose; // copy
            r.Error = SemanticMotionSourceError::None;
            return r;
        }

        const SemanticPose& GetPose() const { return m_Pose; }
        void Clear() { m_Pose.ClearRotations(); m_Pose.ClearRootPosition(); m_Pose.ClearRootRotation(); m_Pose.ClearBodyScale(); }

    private:
        static bool IsFiniteQuat(const glm::quat& q)
        {
            return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && glm::length(q) > 1e-6f;
        }

        std::string m_Id;
        SemanticPose m_Pose;
    };
}
