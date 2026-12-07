#pragma once

#include "Rig/SemanticRole.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace KomaEngine::Animation
{
    // --- Coordinate / unit metadata ---
    // Explicit unknown states: never assume Y-up, Z-forward, meters, or handedness.

    enum class AxisDirection : std::uint8_t
    {
        Unknown = 0,
        PositiveX,
        NegativeX,
        PositiveY,
        NegativeY,
        PositiveZ,
        NegativeZ
    };

    enum class Handedness : std::uint8_t
    {
        Unknown = 0,
        LeftHanded,
        RightHanded
    };

    enum class DistanceUnit : std::uint8_t
    {
        Unknown = 0,
        Meters,
        Centimeters,
        Millimeters,
        Inches,
        Feet,
        Custom
    };

    enum class CoordinateSpace : std::uint8_t
    {
        Unknown = 0,
        World,
        Rig,
        Camera
    };

    enum class MetadataProvenance : std::uint8_t
    {
        Unknown = 0,
        ConfirmedByFormat,
        ExplicitUser,
        EstimatedByRigConventions
    };

    struct CoordinateMetadata
    {
        AxisDirection UpAxis = AxisDirection::Unknown;
        AxisDirection ForwardAxis = AxisDirection::Unknown;
        AxisDirection RightAxis = AxisDirection::Unknown;
        Handedness Hand = Handedness::Unknown;
        CoordinateSpace Space = CoordinateSpace::Unknown;
        MetadataProvenance UpProvenance = MetadataProvenance::Unknown;
        MetadataProvenance ForwardProvenance = MetadataProvenance::Unknown;
        MetadataProvenance RightProvenance = MetadataProvenance::Unknown;
        MetadataProvenance HandProvenance = MetadataProvenance::Unknown;
        MetadataProvenance SpaceProvenance = MetadataProvenance::Unknown;

        bool HasKnownAxes() const
        {
            return UpAxis != AxisDirection::Unknown &&
                   ForwardAxis != AxisDirection::Unknown &&
                   RightAxis != AxisDirection::Unknown;
        }
    };

    struct UnitMetadata
    {
        DistanceUnit Unit = DistanceUnit::Unknown;
        // MetersPerUnit: scale to convert one distance unit of this clip to meters.
        // Unknown when Unit==Unknown or when custom scale is not provided.
        std::optional<double> MetersPerUnit;
        MetadataProvenance UnitProvenance = MetadataProvenance::Unknown;
        MetadataProvenance ScaleProvenance = MetadataProvenance::Unknown;
        // Explicit normalization state guards (08-146). Do not infer from numeric values alone.
        bool NormalizedToMeters = false;
        bool BodyScaleApplied = false;
    };

    // --- Motion capabilities ---
    // Capabilities describe what the source provides globally.
    // A field missing in a specific sample/frame does NOT change global capabilities.

    struct MotionCapabilities
    {
        bool HasTimestamps = false;
        bool HasJointPositions = false;
        bool HasJointRotations = false;
        bool HasRootPosition = false;
        bool HasRootRotation = false;
        bool HasConfidence = false;
        bool HasCoordinateMetadata = false;
        bool HasUnitMetadata = false;
    };

    // --- Joint/root samples ---

    using MotionJointId = KomaEngine::Rig::SemanticRoleKey;

    struct MotionJointSample
    {
        MotionJointId Joint;
        std::optional<glm::vec3> Position;  // 3D position, source-space/semantic as declared by metadata
        std::optional<glm::quat> Rotation;  // local rotation
        std::optional<float> Confidence;    // normalized [0,1]

        bool HasAnyData() const
        {
            return Position.has_value() || Rotation.has_value() || Confidence.has_value();
        }
    };

    struct MotionRootSample
    {
        std::optional<glm::vec3> Position;
        std::optional<glm::quat> Rotation;

        bool HasAnyData() const
        {
            return Position.has_value() || Rotation.has_value();
        }
    };

    struct MotionFrame
    {
        double TimestampSeconds = 0.0; // real time, finite
        std::vector<MotionJointSample> Joints;
        std::optional<MotionRootSample> Root;
    };

    struct MotionClip
    {
        std::string Name;
        std::vector<MotionFrame> Frames;
        CoordinateMetadata Coordinates;
        UnitMetadata Units;
        MotionCapabilities Capabilities;
    };

    inline bool IsFinite(const glm::vec3& v)
    {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    }

    inline bool IsFinite(const glm::quat& q)
    {
        return std::isfinite(q.w) && std::isfinite(q.x) && std::isfinite(q.y) && std::isfinite(q.z);
    }

    inline bool IsValidQuaternion(const glm::quat& q)
    {
        if (!IsFinite(q)) return false;
        const float len2 = q.w * q.w + q.x * q.x + q.y * q.y + q.z * q.z;
        return std::isfinite(len2) && len2 > 1e-8f;
    }

    inline bool IsValidConfidence(float c)
    {
        return std::isfinite(c) && c >= 0.0f && c <= 1.0f;
    }
}
