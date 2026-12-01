#pragma once

#include "AnimationArtisticParameters.hpp"
#include "AnimationCurve.hpp"
#include "Pose.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <cstddef>
#include <vector>

struct AnticipationOffset
{
    std::size_t BoneIndex = KomaEngine::kInvalidModelNodeIndex;
    glm::vec3 TranslationOffset{0.0f};
    glm::quat RotationOffset{1.0f, 0.0f, 0.0f, 0.0f};
};

class AnticipationModifier
{
public:
    bool SetOffset(const AnticipationOffset& offset)
    {
        if (!IsValidOffset(offset))
            return false;

        AnticipationOffset normalized = offset;
        normalized.RotationOffset = glm::normalize(normalized.RotationOffset);
        for (AnticipationOffset& existing : m_Offsets)
        {
            if (existing.BoneIndex == normalized.BoneIndex)
            {
                existing = normalized;
                return true;
            }
        }
        m_Offsets.push_back(normalized);
        return true;
    }

    bool UpdateOffset(std::size_t boneIndex, const AnticipationOffset& offset)
    {
        if (offset.BoneIndex != boneIndex || !IsValidOffset(offset))
            return false;
        AnticipationOffset normalized = offset;
        normalized.RotationOffset = glm::normalize(normalized.RotationOffset);
        for (AnticipationOffset& existing : m_Offsets)
        {
            if (existing.BoneIndex == boneIndex)
            {
                existing = normalized;
                return true;
            }
        }
        return false;
    }

    bool RemoveOffset(std::size_t boneIndex)
    {
        for (auto it = m_Offsets.begin(); it != m_Offsets.end(); ++it)
        {
            if (it->BoneIndex == boneIndex)
            {
                m_Offsets.erase(it);
                return true;
            }
        }
        return false;
    }

    void Clear()
    {
        m_Offsets.clear();
    }

    std::size_t GetOffsetCount() const { return m_Offsets.size(); }

    const std::vector<AnticipationOffset>& GetOffsets() const { return m_Offsets; }

    bool Evaluate(
        const KomaEngine::Skeleton& skeleton,
        const Pose& reference,
        const AnimationCurve& curve,
        const AnimationArtisticParameters& parameters,
        double normalizedTime,
        Pose& out
    ) const
    {
        if (!parameters.IsValid() || !std::isfinite(normalizedTime) ||
            normalizedTime < 0.0 || normalizedTime > 1.0)
            return false;
        if (!reference.HasSkeleton() || reference.GetBoneCount() != skeleton.bones.size())
            return false;
        if (!HasFiniteBindTransforms(skeleton))
            return false;

        float curveValue = 0.0f;
        if (!curve.Evaluate(normalizedTime, curveValue) || !std::isfinite(curveValue))
            return false;

        const double weight = static_cast<double>(curveValue) *
            static_cast<double>(parameters.GetAnticipation());
        if (!std::isfinite(weight) || weight < 0.0)
            return false;

        for (const AnticipationOffset& offset : m_Offsets)
        {
            if (!IsValidBoneIndex(skeleton, offset.BoneIndex))
                return false;
        }

        Pose result;
        if (!result.CaptureBindPose(skeleton))
            return false;

        for (std::size_t boneIndex = 0; boneIndex < skeleton.bones.size(); ++boneIndex)
        {
            glm::mat4 referenceLocal;
            if (!reference.GetLocalTransform(boneIndex, referenceLocal) || !IsFiniteMatrix(referenceLocal))
                return false;

            glm::mat4 outputLocal = referenceLocal;
            const AnticipationOffset* offset = FindOffset(boneIndex);
            if (offset != nullptr)
                outputLocal = ApplyOffset(referenceLocal, *offset, static_cast<float>(weight));

            if (!IsFiniteMatrix(outputLocal) || !result.SetLocalTransform(boneIndex, outputLocal))
                return false;
        }

        out = result;
        return true;
    }

private:
    static bool IsFiniteVec3(const glm::vec3& value)
    {
        return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
    }

    static bool IsUsableQuaternion(const glm::quat& value)
    {
        return std::isfinite(value.w) && std::isfinite(value.x) &&
               std::isfinite(value.y) && std::isfinite(value.z) &&
               glm::length(value) > 1e-8f;
    }

    static bool IsFiniteMatrix(const glm::mat4& value)
    {
        for (int c = 0; c < 4; ++c)
            for (int r = 0; r < 4; ++r)
                if (!std::isfinite(value[c][r])) return false;
        return true;
    }

    static bool HasFiniteBindTransforms(const KomaEngine::Skeleton& skeleton)
    {
        for (const KomaEngine::Bone& bone : skeleton.bones)
        {
            if (!IsFiniteMatrix(bone.localBindTransform))
                return false;
        }
        return true;
    }

    static bool IsValidBoneIndex(const KomaEngine::Skeleton& skeleton, std::size_t boneIndex)
    {
        return boneIndex != KomaEngine::kInvalidModelNodeIndex && boneIndex < skeleton.bones.size();
    }

    static bool IsValidOffset(const AnticipationOffset& offset)
    {
        return IsValidBoneIndexPlaceholder(offset.BoneIndex) &&
               IsFiniteVec3(offset.TranslationOffset) &&
               IsUsableQuaternion(offset.RotationOffset);
    }

    static bool IsValidBoneIndexPlaceholder(std::size_t boneIndex)
    {
        return boneIndex != KomaEngine::kInvalidModelNodeIndex;
    }

    static glm::quat ShortestArc(const glm::quat& target)
    {
        glm::quat normalized = glm::normalize(target);
        const glm::quat identity{1.0f, 0.0f, 0.0f, 0.0f};
        if (glm::dot(identity, normalized) < 0.0f)
            return glm::quat(-normalized.w, -normalized.x, -normalized.y, -normalized.z);
        return normalized;
    }

    static glm::mat4 ApplyOffset(
        const glm::mat4& referenceLocal,
        const AnticipationOffset& offset,
        float weight
    )
    {
        const glm::vec3 scaledTranslation = offset.TranslationOffset * weight;
        const glm::quat weightedRotation = glm::slerp(
            glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
            ShortestArc(offset.RotationOffset),
            weight
        );
        const glm::mat4 offsetTransform =
            glm::translate(glm::mat4(1.0f), scaledTranslation) *
            glm::mat4_cast(glm::normalize(weightedRotation));
        return referenceLocal * offsetTransform;
    }

    const AnticipationOffset* FindOffset(std::size_t boneIndex) const
    {
        for (const AnticipationOffset& offset : m_Offsets)
        {
            if (offset.BoneIndex == boneIndex)
                return &offset;
        }
        return nullptr;
    }

    std::vector<AnticipationOffset> m_Offsets;
};
