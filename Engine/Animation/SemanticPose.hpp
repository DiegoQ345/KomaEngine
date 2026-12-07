#pragma once

#include "Rig/SemanticRole.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace KomaEngine::Animation
{
    // SemanticPose: role-keyed pose representation.
    // - Joint rotations are LOCAL DELTAS relative to a ReferencePose local rotation.
    // - Convention (documented): QposeLocal = QreferenceLocal * Qdelta
    //   therefore Qdelta = inverse(QreferenceLocal) * QposeLocal.
    //   This applies the delta in local space (post-multiply, consistent with engine TRS local composition T*R*S).
    // - No bone/node indices, no BoneRef identity, no skeleton-order dependence.

    struct SemanticPoseRootTransform
    {
        glm::vec3 Position{0.0f, 0.0f, 0.0f};
        glm::quat Rotation{1.0f, 0.0f, 0.0f, 0.0f}; // absolute/global body orientation
        bool HasPosition = false;
        bool HasRotation = false;
    };

    struct SemanticPoseRotation
    {
        Rig::SemanticRoleKey Key;
        glm::quat LocalDelta{1.0f, 0.0f, 0.0f, 0.0f}; // relative to ReferencePose local rotation
    };

    struct SemanticPoseValidationError
    {
        std::string Message;
        std::string Path;
    };

    struct SemanticPoseValidationResult
    {
        std::vector<SemanticPoseValidationError> Errors;
        bool Ok() const { return Errors.empty(); }
    };

    struct SemanticPoseCompareTolerances
    {
        float PositionEpsilon = 1e-4f;
        float RotationDegreesEpsilon = 0.01f;
        float ScaleEpsilon = 1e-4f;
    };

    struct SemanticPoseRotationDiff
    {
        Rig::SemanticRoleKey Key;
        float AngleDegrees = 0.0f;
        bool WithinTolerance = true;
        bool PresentInA = false;
        bool PresentInB = false;
    };

    struct SemanticPoseComparisonResult
    {
        bool Ok = true; // no structural/numeric errors
        bool Equivalent = false;
        std::vector<std::string> Issues;
        std::vector<SemanticPoseRotationDiff> RotationDiffs;
        bool RootPositionCompared = false;
        bool RootRotationCompared = false;
        bool BodyScaleCompared = false;
        float RootPositionDistance = 0.0f;
        float RootRotationDegrees = 0.0f;
        float BodyScaleDelta = 0.0f;
        bool RootPositionWithinTolerance = true;
        bool RootRotationWithinTolerance = true;
        bool BodyScaleWithinTolerance = true;
    };

    enum class SemanticPoseRoleStatus : std::uint8_t
    {
        Found,
        NotPresent,
        InvalidKey
    };

    struct SemanticPoseRotationQuery
    {
        SemanticPoseRoleStatus Status = SemanticPoseRoleStatus::NotPresent;
        const glm::quat* LocalDelta = nullptr;
    };

    class SemanticPose
    {
    public:
        bool SetRotation(const Rig::SemanticRoleKey& key, const glm::quat& localDelta)
        {
            if (!IsValidKey(key)) return false;
            if (!IsValidQuat(localDelta)) return false;
            for (auto& e : m_Rotations) {
                if (e.Key == key) { e.LocalDelta = glm::normalize(localDelta); return true; }
            }
            m_Rotations.push_back({key, glm::normalize(localDelta)});
            return true;
        }

        SemanticPoseRotationQuery GetRotation(const Rig::SemanticRoleKey& key) const
        {
            if (!IsValidKey(key)) return {SemanticPoseRoleStatus::InvalidKey, nullptr};
            for (const auto& e : m_Rotations) {
                if (e.Key == key) return {SemanticPoseRoleStatus::Found, &e.LocalDelta};
            }
            return {SemanticPoseRoleStatus::NotPresent, nullptr};
        }

        bool HasRotation(const Rig::SemanticRoleKey& key) const
        {
            auto q = GetRotation(key);
            return q.Status == SemanticPoseRoleStatus::Found;
        }

        bool RemoveRotation(const Rig::SemanticRoleKey& key)
        {
            if (!IsValidKey(key)) return false;
            for (std::size_t i = 0; i < m_Rotations.size(); ++i) {
                if (m_Rotations[i].Key == key) {
                    m_Rotations.erase(m_Rotations.begin() + static_cast<std::ptrdiff_t>(i));
                    return true;
                }
            }
            return false;
        }

        const std::vector<SemanticPoseRotation>& GetRotations() const { return m_Rotations; }

        void ClearRotations() { m_Rotations.clear(); }

        SemanticPoseRootTransform& Root() { return m_Root; }
        const SemanticPoseRootTransform& Root() const { return m_Root; }

        void SetRootPosition(const glm::vec3& p) { m_Root.Position = p; m_Root.HasPosition = true; }
        void SetRootRotation(const glm::quat& q) { m_Root.Rotation = glm::normalize(q); m_Root.HasRotation = true; }
        void ClearRootPosition() { m_Root.HasPosition = false; m_Root.Position = glm::vec3(0.0f); }
        void ClearRootRotation() { m_Root.HasRotation = false; m_Root.Rotation = glm::quat(1,0,0,0); }

        const std::optional<float>& GetBodyScale() const { return m_BodyScale; }
        bool SetBodyScale(float s)
        {
            if (!std::isfinite(s) || s <= 0.0f) return false;
            m_BodyScale = s;
            return true;
        }
        void ClearBodyScale() { m_BodyScale.reset(); }

        SemanticPoseValidationResult Validate() const
        {
            SemanticPoseValidationResult r;
            // keys + quats + duplicates
            for (std::size_t i = 0; i < m_Rotations.size(); ++i) {
                const auto& e = m_Rotations[i];
                const std::string p = "rotations[" + std::to_string(i) + "]";
                if (!IsValidKey(e.Key)) r.Errors.push_back({"Invalid semantic role key", p + ".key"});
                if (!IsValidQuat(e.LocalDelta)) r.Errors.push_back({"Invalid local delta quaternion (non-finite or not normalizable)", p + ".localDelta"});
                for (std::size_t j = 0; j < i; ++j) {
                    if (m_Rotations[j].Key == e.Key) {
                        r.Errors.push_back({"Duplicate SemanticRoleKey", p + ".key"});
                        break;
                    }
                }
            }

            if (m_Root.HasPosition && !IsFiniteVec(m_Root.Position))
                r.Errors.push_back({"Root position is non-finite", "root.position"});
            if (m_Root.HasRotation && !IsValidQuat(m_Root.Rotation))
                r.Errors.push_back({"Root rotation is invalid", "root.rotation"});
            if (m_BodyScale.has_value() && (!std::isfinite(*m_BodyScale) || *m_BodyScale <= 0.0f))
                r.Errors.push_back({"BodyScale must be finite and > 0", "bodyScale"});

            return r;
        }

        static bool IsValidKey(const Rig::SemanticRoleKey& key) { return key.IsValid(); }
        static bool IsFiniteVec(const glm::vec3& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }
        static bool IsValidQuat(const glm::quat& q)
        {
            if (!std::isfinite(q.w) || !std::isfinite(q.x) || !std::isfinite(q.y) || !std::isfinite(q.z)) return false;
            const float len = glm::length(q);
            return std::isfinite(len) && len > 1e-6f;
        }

    private:
        std::vector<SemanticPoseRotation> m_Rotations;
        SemanticPoseRootTransform m_Root;
        std::optional<float> m_BodyScale;
    };

    inline float SemanticPoseQuatAngleDegrees(const glm::quat& a, const glm::quat& b)
    {
        glm::quat na = glm::normalize(a);
        glm::quat nb = glm::normalize(b);
        float dot = std::abs(glm::dot(na, nb));
        dot = std::clamp(dot, 0.0f, 1.0f);
        float angleRad = 2.0f * std::acos(dot);
        return angleRad * (180.0f / 3.14159265358979323846f);
    }

    // Policy (documented):
    // - Rotations/root rotation: SLERP. Root position: LERP. BodyScale: LERP when present in both.
    // - alpha is clamped to [0,1] and reported via Issues (no silent UB).
    // - Roles in both: interpolated.
    // - Roles only in one side: preserved (no silent discard) and reported via Issues; result contains union.
    // - BodyScale present only in one side: preserved from that side and reported via Issues.
    // - Poses are not modified.
    inline SemanticPose InterpolateSemanticPose(const SemanticPose& a, const SemanticPose& b, float alpha, std::vector<std::string>* issues = nullptr)
    {
        SemanticPose out;
        float t = alpha;
        if (!std::isfinite(t)) {
            if (issues) issues->push_back("alpha is non-finite; clamped to 0");
            t = 0.0f;
        }
        if (t < 0.0f || t > 1.0f) {
            if (issues) issues->push_back("alpha clamped to [0,1]");
            t = std::clamp(t, 0.0f, 1.0f);
        }

        // Union of roles
        for (const auto& ea : a.GetRotations()) {
            const auto qb = b.GetRotation(ea.Key);
            if (qb.Status == SemanticPoseRoleStatus::Found) {
                glm::quat q = glm::slerp(glm::normalize(ea.LocalDelta), glm::normalize(*qb.LocalDelta), t);
                out.SetRotation(ea.Key, glm::normalize(q));
            } else {
                out.SetRotation(ea.Key, ea.LocalDelta);
                if (issues) issues->push_back("role present only in A preserved: " + ea.Key.Role.Key);
            }
        }
        for (const auto& eb : b.GetRotations()) {
            if (!a.HasRotation(eb.Key)) {
                out.SetRotation(eb.Key, eb.LocalDelta);
                if (issues) issues->push_back("role present only in B preserved: " + eb.Key.Role.Key);
            }
        }

        // Root
        if (a.Root().HasPosition && b.Root().HasPosition) {
            out.SetRootPosition(a.Root().Position + (b.Root().Position - a.Root().Position) * t);
        } else if (a.Root().HasPosition) {
            out.SetRootPosition(a.Root().Position);
            if (issues) issues->push_back("root position only in A preserved");
        } else if (b.Root().HasPosition) {
            out.SetRootPosition(b.Root().Position);
            if (issues) issues->push_back("root position only in B preserved");
        }

        if (a.Root().HasRotation && b.Root().HasRotation) {
            out.SetRootRotation(glm::normalize(glm::slerp(glm::normalize(a.Root().Rotation), glm::normalize(b.Root().Rotation), t)));
        } else if (a.Root().HasRotation) {
            out.SetRootRotation(a.Root().Rotation);
            if (issues) issues->push_back("root rotation only in A preserved");
        } else if (b.Root().HasRotation) {
            out.SetRootRotation(b.Root().Rotation);
            if (issues) issues->push_back("root rotation only in B preserved");
        }

        // Body scale
        if (a.GetBodyScale().has_value() && b.GetBodyScale().has_value()) {
            out.SetBodyScale(*a.GetBodyScale() + (*b.GetBodyScale() - *a.GetBodyScale()) * t);
        } else if (a.GetBodyScale().has_value()) {
            out.SetBodyScale(*a.GetBodyScale());
            if (issues) issues->push_back("body scale only in A preserved");
        } else if (b.GetBodyScale().has_value()) {
            out.SetBodyScale(*b.GetBodyScale());
            if (issues) issues->push_back("body scale only in B preserved");
        }

        return out;
    }


    // Rotation composition convention:
    //   QposeLocal = QreferenceLocal * Qdelta
    //   Qdelta     = inverse(normalize(QreferenceLocal)) * normalize(QposeLocal)
    // Qdelta is the local-space rotation delta stored by SemanticPose.
    inline glm::quat MakeSemanticLocalDelta(const glm::quat& referenceLocalRotation, const glm::quat& poseLocalRotation)
    {
        const glm::quat qr = glm::normalize(referenceLocalRotation);
        const glm::quat qp = glm::normalize(poseLocalRotation);
        return glm::normalize(glm::inverse(qr) * qp);
    }

    inline glm::quat ApplySemanticLocalDelta(const glm::quat& referenceLocalRotation, const glm::quat& localDelta)
    {
        const glm::quat qr = glm::normalize(referenceLocalRotation);
        const glm::quat qd = glm::normalize(localDelta);
        return glm::normalize(qr * qd);
    }
    inline SemanticPoseComparisonResult CompareSemanticPose(const SemanticPose& a, const SemanticPose& b,
                                                           const SemanticPoseCompareTolerances& tol = {})
    {
        SemanticPoseComparisonResult r;
        if (!std::isfinite(tol.PositionEpsilon) || tol.PositionEpsilon < 0.0f ||
            !std::isfinite(tol.RotationDegreesEpsilon) || tol.RotationDegreesEpsilon < 0.0f ||
            !std::isfinite(tol.ScaleEpsilon) || tol.ScaleEpsilon < 0.0f) {
            r.Ok = false; r.Equivalent = false; r.Issues.push_back("Invalid tolerances"); return r;
        }

        auto va = a.Validate();
        auto vb = b.Validate();
        if (!va.Ok() || !vb.Ok()) {
            r.Ok = false; r.Equivalent = false; r.Issues.push_back("One or both poses are invalid");
            return r;
        }

        bool allWithin = true;

        // rotations union
        for (const auto& ea : a.GetRotations()) {
            SemanticPoseRotationDiff d;
            d.Key = ea.Key; d.PresentInA = true;
            const auto qb = b.GetRotation(ea.Key);
            if (qb.Status == SemanticPoseRoleStatus::Found) {
                d.PresentInB = true;
                d.AngleDegrees = SemanticPoseQuatAngleDegrees(ea.LocalDelta, *qb.LocalDelta);
                d.WithinTolerance = d.AngleDegrees <= tol.RotationDegreesEpsilon;
            } else {
                d.PresentInB = false; d.WithinTolerance = false;
                d.AngleDegrees = 0.0f;
                r.Issues.push_back("Role missing in B: " + ea.Key.Role.Key);
            }
            if (!d.WithinTolerance) allWithin = false;
            r.RotationDiffs.push_back(d);
        }
        for (const auto& eb : b.GetRotations()) {
            if (a.HasRotation(eb.Key)) continue;
            SemanticPoseRotationDiff d;
            d.Key = eb.Key; d.PresentInA = false; d.PresentInB = true; d.AngleDegrees = 0.0f; d.WithinTolerance = false;
            r.Issues.push_back("Role missing in A: " + eb.Key.Role.Key);
            allWithin = false;
            r.RotationDiffs.push_back(d);
        }

        // root position
        r.RootPositionCompared = a.Root().HasPosition && b.Root().HasPosition;
        if (r.RootPositionCompared) {
            r.RootPositionDistance = glm::length(a.Root().Position - b.Root().Position);
            r.RootPositionWithinTolerance = r.RootPositionDistance <= tol.PositionEpsilon;
            if (!r.RootPositionWithinTolerance) allWithin = false;
        } else if (a.Root().HasPosition != b.Root().HasPosition) {
            r.RootPositionWithinTolerance = false; allWithin = false; r.Issues.push_back("Root position presence differs");
        }

        // root rotation
        r.RootRotationCompared = a.Root().HasRotation && b.Root().HasRotation;
        if (r.RootRotationCompared) {
            r.RootRotationDegrees = SemanticPoseQuatAngleDegrees(a.Root().Rotation, b.Root().Rotation);
            r.RootRotationWithinTolerance = r.RootRotationDegrees <= tol.RotationDegreesEpsilon;
            if (!r.RootRotationWithinTolerance) allWithin = false;
        } else if (a.Root().HasRotation != b.Root().HasRotation) {
            r.RootRotationWithinTolerance = false; allWithin = false; r.Issues.push_back("Root rotation presence differs");
        }

        // body scale
        r.BodyScaleCompared = a.GetBodyScale().has_value() && b.GetBodyScale().has_value();
        if (r.BodyScaleCompared) {
            r.BodyScaleDelta = std::abs(*a.GetBodyScale() - *b.GetBodyScale());
            r.BodyScaleWithinTolerance = r.BodyScaleDelta <= tol.ScaleEpsilon;
            if (!r.BodyScaleWithinTolerance) allWithin = false;
        } else if (a.GetBodyScale().has_value() != b.GetBodyScale().has_value()) {
            r.BodyScaleWithinTolerance = false; allWithin = false; r.Issues.push_back("Body scale presence differs");
        }

        r.Equivalent = allWithin;
        return r;
    }
}
