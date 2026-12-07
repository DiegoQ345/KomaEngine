#pragma once

#include "Animation/ISemanticMotionSource.hpp"
#include "Animation/MotionClip.hpp"
#include "Animation/PositionBasedRetargeter.hpp"
#include "Animation/SemanticPoseRetargeter.hpp"
#include "Rig/SemanticRole.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace KomaEngine::Animation
{
    // 08-160: Imported motion source.
    // Evaluates an Animation::MotionClip at absolute time and retargets to SemanticPose.
    //
    // Retargeting reuse:
    // - Rotation path: reuses SemanticPoseRetargeter (08-152) local-rotation -> SemanticPose delta.
    // - Position path: reuses PositionBasedRetargeter (08-153) 3D positions -> SemanticPose delta.
    //
    // The source does not import files and does not duplicate retarget math.
    // Caller provides explicit retarget configuration (reference rotations/positions).

    enum class ImportedMotionPath : std::uint8_t
    {
        Rotation = 0,
        Position = 1
    };

    struct ImportedMotionPositionRoleConfig
    {
        Rig::SemanticRoleKey Role;
        Rig::SemanticRoleKey ChildRole;
        bool HasSecondary = false;
        Rig::SemanticRoleKey SecondaryRole;

        // Reference positions in same space as clip positions.
        glm::vec3 ReferencePosition{0.0f};
        glm::vec3 ReferenceChildPosition{0.0f};
        glm::vec3 ReferenceSecondaryPosition{0.0f};

        glm::quat TargetReferenceLocalRotation{1,0,0,0};
        glm::quat TargetReferenceGlobalRotation{1,0,0,0};
        glm::quat ParentPoseGlobalRotation{1,0,0,0};

        float MinConfidence = 0.0f;
        float MinDistance = 1e-5f;
        float MinPlaneNormalLength = 1e-5f;
    };

    struct ImportedMotionSourceConfig
    {
        ImportedMotionPath Path = ImportedMotionPath::Rotation;

        // --- Rotation path (08-152) ---
        // Key: SemanticRoleKey::ToString() (Role|Laterality|Index)
        std::unordered_map<std::string, glm::quat> TargetReferenceLocalRotationsByRole;
        std::unordered_map<std::string, glm::quat> SourceReferenceLocalRotationsByRole; // missing => identity (BVH-like)
        std::unordered_map<std::string, glm::quat> AlignmentCompensationByRole; // optional

        // --- Position path (08-153) ---
        std::vector<ImportedMotionPositionRoleConfig> PositionRoles;

        bool SkipProxyOrDerived = true; // no proxy/derived as observed rotations
    };

    class ImportedMotionSource final : public ISemanticMotionSource
    {
    public:
        ImportedMotionSource(std::string id, MotionClip clip, ImportedMotionSourceConfig config)
            : m_Id(std::move(id)), m_Clip(std::move(clip)), m_Config(std::move(config)) {}

        const char* GetSourceId() const override { return m_Id.c_str(); }
        const MotionClip& GetClip() const { return m_Clip; }
        const ImportedMotionSourceConfig& GetConfig() const { return m_Config; }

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

            const MotionFrame* a = nullptr;
            const MotionFrame* b = nullptr;
            float alpha = 0.0f;
            SampleFrame(absoluteTimeSeconds, a, b, alpha);
            if (a == nullptr) { r.Error = SemanticMotionSourceError::InvalidSource; r.Message = "no frame sample"; return r; }
            if (b == nullptr) b = a;

            if (m_Config.Path == ImportedMotionPath::Rotation)
                return EvaluateRotationPath(*a, *b, alpha);
            return EvaluatePositionPath(*a, *b, alpha);
        }

    public:
        static std::string RoleKeyString(const Rig::SemanticRoleKey& key)
        {
            return key.Role.Key + std::string("|") + std::string(Rig::ToString(key.Lat)) + "|" + (key.Index.has_value() ? std::to_string(*key.Index) : std::string("none"));
        }

    private:
        static bool IsFiniteQuat(const glm::quat& q)
        {
            return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z) && glm::length(q) > 1e-6f;
        }
        static bool IsFiniteVec(const glm::vec3& v) { return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z); }
        static glm::quat N(const glm::quat& q) { return glm::normalize(q); }

        void SampleFrame(double t, const MotionFrame*& a, const MotionFrame*& b, float& alpha) const
        {
            a = &m_Clip.Frames.front();
            b = &m_Clip.Frames.front();
            alpha = 0.0f;
            if (t <= m_Clip.Frames.front().TimestampSeconds) { a=b=&m_Clip.Frames.front(); return; }
            if (t >= m_Clip.Frames.back().TimestampSeconds) { a=b=&m_Clip.Frames.back(); return; }
            for (std::size_t i = 0; i + 1 < m_Clip.Frames.size(); ++i)
            {
                double t0 = m_Clip.Frames[i].TimestampSeconds;
                double t1 = m_Clip.Frames[i + 1].TimestampSeconds;
                if (t >= t0 && t <= t1)
                {
                    a = &m_Clip.Frames[i];
                    b = &m_Clip.Frames[i + 1];
                    alpha = (t1 > t0) ? static_cast<float>((t - t0) / (t1 - t0)) : 0.0f;
                    alpha = std::clamp(alpha, 0.0f, 1.0f);
                    return;
                }
            }
            a=b=&m_Clip.Frames.back();
        }

        static const MotionJointSample* FindJoint(const MotionFrame& frame, const Rig::SemanticRoleKey& key)
        {
            for (const auto& j : frame.Joints) if (j.Joint == key) return &j;
            return nullptr;
        }

        static glm::quat SlerpQ(const glm::quat& qa, const glm::quat& qb, float t)
        {
            glm::quat q0 = N(qa); glm::quat q1 = N(qb);
            if (glm::dot(q0,q1) < 0.0f) q1 = glm::quat(-q1.w,-q1.x,-q1.y,-q1.z);
            return N(glm::slerp(q0,q1,std::clamp(t,0.0f,1.0f)));
        }

        static std::optional<glm::quat> SampleRotation(const MotionFrame& a, const MotionFrame& b, float alpha, const Rig::SemanticRoleKey& key)
        {
            const auto* ja = FindJoint(a, key);
            const auto* jb = FindJoint(b, key);
            const bool ha = (ja && ja->Rotation.has_value() && IsFiniteQuat(*ja->Rotation));
            const bool hb = (jb && jb->Rotation.has_value() && IsFiniteQuat(*jb->Rotation));
            if (ha && hb) return SlerpQ(*ja->Rotation, *jb->Rotation, alpha);
            if (ha) return N(*ja->Rotation);
            if (hb) return N(*jb->Rotation);
            return std::nullopt;
        }

        static std::optional<glm::vec3> SamplePosition(const MotionFrame& a, const MotionFrame& b, float alpha, const Rig::SemanticRoleKey& key)
        {
            const auto* ja = FindJoint(a, key);
            const auto* jb = FindJoint(b, key);
            const bool ha = (ja && ja->Position.has_value() && IsFiniteVec(*ja->Position));
            const bool hb = (jb && jb->Position.has_value() && IsFiniteVec(*jb->Position));
            if (ha && hb) return (*ja->Position) + ((*jb->Position) - (*ja->Position)) * alpha;
            if (ha) return *ja->Position;
            if (hb) return *jb->Position;
            return std::nullopt;
        }

        SemanticMotionSourceResult EvaluateRotationPath(const MotionFrame& a, const MotionFrame& b, float alpha) const
        {
            SemanticMotionSourceResult r;
            if (m_Config.TargetReferenceLocalRotationsByRole.empty())
            {
                r.Error = SemanticMotionSourceError::InvalidSource;
                r.Message = "rotation path requires TargetReferenceLocalRotationsByRole";
                return r;
            }

            // Collect union of joint keys from sampled frames that have rotation.
            std::vector<Rig::SemanticRoleKey> keys;
            auto collect = [&](const MotionFrame& f){
                for (const auto& j : f.Joints)
                {
                    if (!j.Joint.IsValid() || !j.Rotation.has_value()) continue;
                    bool exists=false; for (auto& k:keys) if (k==j.Joint) {exists=true; break;}
                    if (!exists) keys.push_back(j.Joint);
                }
            };
            collect(a); collect(b);

            std::vector<SemanticPoseRetargetRoleInput> inputs;
            inputs.reserve(keys.size());
            for (const auto& key : keys)
            {
                auto q = SampleRotation(a,b,alpha,key);
                if (!q.has_value()) { r.MissingRoles.push_back(key); continue; }

                const std::string roleKey = RoleKeyString(key);
                auto itRef = m_Config.TargetReferenceLocalRotationsByRole.find(roleKey);
                if (itRef == m_Config.TargetReferenceLocalRotationsByRole.end())
                {
                    // No target ref: cannot retarget this role safely.
                    r.MissingRoles.push_back(key);
                    continue;
                }

                SemanticPoseRetargetRoleInput in;
                in.Role = key;
                in.SourceLocalRotation = *q;
                in.HasSourceLocalRotation = true;
                auto itSrc = m_Config.SourceReferenceLocalRotationsByRole.find(roleKey);
                if (itSrc != m_Config.SourceReferenceLocalRotationsByRole.end())
                {
                    in.SourceReferenceLocalRotation = itSrc->second;
                    in.HasSourceReferenceLocalRotation = true;
                }
                else
                {
                    in.SourceReferenceLocalRotation = glm::quat(1,0,0,0); // identity (BVH-like default)
                    in.HasSourceReferenceLocalRotation = true;
                }
                in.TargetReferenceLocalRotation = itRef->second;
                in.HasTargetReferenceLocalRotation = true;
                auto itC = m_Config.AlignmentCompensationByRole.find(roleKey);
                if (itC != m_Config.AlignmentCompensationByRole.end()) { in.AlignmentCompensation = itC->second; in.HasAlignmentCompensation = true; }
                inputs.push_back(in);
            }

            auto built = BuildSemanticPoseFromLocalRotations(inputs);
            r.Pose = std::move(built.Pose);

            // Root passthrough (sampled)
            ApplyRoot(a,b,alpha,r.Pose);

            bool hasErrors = false;
            for (const auto& d : built.Diagnostics)
            {
                if (d.Status != SemanticPoseRetargetStatus::Ok)
                {
                    hasErrors = true;
                }
            }
            // Errors in retarget are reported but pose may still contain valid roles.
            r.Error = SemanticMotionSourceError::None;
            if (hasErrors && r.Pose.GetRotations().empty() && !r.Pose.Root().HasPosition && !r.Pose.Root().HasRotation)
            {
                r.Error = SemanticMotionSourceError::EvaluationFailed;
                r.Message = "rotation retarget produced no valid pose";
            }
            return r;
        }

        SemanticMotionSourceResult EvaluatePositionPath(const MotionFrame& a, const MotionFrame& b, float alpha) const
        {
            SemanticMotionSourceResult r;
            if (m_Config.PositionRoles.empty())
            {
                r.Error = SemanticMotionSourceError::InvalidSource;
                r.Message = "position path requires PositionRoles config";
                return r;
            }
            if (!m_Clip.Capabilities.HasJointPositions)
            {
                // capability says no positions; still try if samples exist, but warn
            }

            std::vector<PositionRetargetRoleInput> inputs;
            inputs.reserve(m_Config.PositionRoles.size());
            for (const auto& pc : m_Config.PositionRoles)
            {
                PositionRetargetRoleInput in;
                in.Role = pc.Role;
                auto p = SamplePosition(a,b,alpha,pc.Role);
                auto c = SamplePosition(a,b,alpha,pc.ChildRole);
                in.HasObservedPosition = p.has_value();
                if (p) in.ObservedPosition = *p;
                in.HasObservedChildPosition = c.has_value();
                if (c) in.ObservedChildPosition = *c;
                in.ReferencePosition = pc.ReferencePosition;
                in.HasReferencePosition = true;
                in.ReferenceChildPosition = pc.ReferenceChildPosition;
                in.HasReferenceChildPosition = true;
                if (pc.HasSecondary)
                {
                    auto s = SamplePosition(a,b,alpha,pc.SecondaryRole);
                    in.HasObservedSecondaryPosition = s.has_value();
                    if (s) in.ObservedSecondaryPosition = *s;
                    in.ReferenceSecondaryPosition = pc.ReferenceSecondaryPosition;
                    in.HasReferenceSecondaryPosition = true;
                }
                in.TargetReferenceLocalRotation = pc.TargetReferenceLocalRotation;
                in.HasTargetReferenceLocalRotation = true;
                in.TargetReferenceGlobalRotation = pc.TargetReferenceGlobalRotation;
                in.HasTargetReferenceGlobalRotation = true;
                in.ParentPoseGlobalRotation = pc.ParentPoseGlobalRotation;
                in.HasParentPoseGlobalRotation = true;
                in.MinConfidence = pc.MinConfidence;
                in.MinDistance = pc.MinDistance;
                in.MinPlaneNormalLength = pc.MinPlaneNormalLength;
                inputs.push_back(in);

                if (!p || !c) r.MissingRoles.push_back(pc.Role);
            }

            auto built = BuildSemanticPoseFromPositions(inputs);
            r.Pose = std::move(built.Pose);
            ApplyRoot(a,b,alpha,r.Pose);

            bool hasErrors = false;
            for (const auto& d : built.Diagnostics)
                if (d.Status != PositionRetargetStatus::Ok) hasErrors = true;
            r.Error = SemanticMotionSourceError::None;
            if (hasErrors && r.Pose.GetRotations().empty() && !r.Pose.Root().HasPosition && !r.Pose.Root().HasRotation)
            {
                r.Error = SemanticMotionSourceError::EvaluationFailed;
                r.Message = "position retarget produced no valid pose";
            }
            return r;
        }

        static void ApplyRoot(const MotionFrame& a, const MotionFrame& b, float alpha, SemanticPose& pose)
        {
            const bool ha = a.Root.has_value();
            const bool hb = b.Root.has_value();
            if (ha && a.Root->Position.has_value() && IsFiniteVec(*a.Root->Position) &&
                hb && b.Root->Position.has_value() && IsFiniteVec(*b.Root->Position))
                pose.SetRootPosition((*a.Root->Position) + ((*b.Root->Position) - (*a.Root->Position)) * alpha);
            else if (ha && a.Root->Position.has_value() && IsFiniteVec(*a.Root->Position)) pose.SetRootPosition(*a.Root->Position);
            else if (hb && b.Root->Position.has_value() && IsFiniteVec(*b.Root->Position)) pose.SetRootPosition(*b.Root->Position);

            if (ha && a.Root->Rotation.has_value() && IsFiniteQuat(*a.Root->Rotation) &&
                hb && b.Root->Rotation.has_value() && IsFiniteQuat(*b.Root->Rotation))
                pose.SetRootRotation(SlerpQ(*a.Root->Rotation, *b.Root->Rotation, alpha));
            else if (ha && a.Root->Rotation.has_value() && IsFiniteQuat(*a.Root->Rotation)) pose.SetRootRotation(N(*a.Root->Rotation));
            else if (hb && b.Root->Rotation.has_value() && IsFiniteQuat(*b.Root->Rotation)) pose.SetRootRotation(N(*b.Root->Rotation));
        }

        std::string m_Id;
        MotionClip m_Clip;
        ImportedMotionSourceConfig m_Config;
    };
}
