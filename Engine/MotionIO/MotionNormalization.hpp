#pragma once

#include "MotionIOTypes.hpp"
#include "Animation/MotionClip.hpp"

#include <glm/mat3x3.hpp>
#include <glm/gtc/quaternion.hpp>

#include <string>
#include <vector>

namespace KomaEngine::MotionIO
{
    /// Engine asset/character convention for MotionIO: right-handed, +Y up, +Z asset front, +X right.
    /// Note: camera view forward is -Z (Camera::GetForward), which is a different semantic concept than
    /// asset/character front. CoordinateMetadata::ForwardAxis means asset/character front direction.
    inline Animation::CoordinateMetadata EngineMotionCoordinateConvention()
    {
        using namespace Animation;
        CoordinateMetadata m;
        m.UpAxis = AxisDirection::PositiveY;
        m.ForwardAxis = AxisDirection::PositiveZ;
        m.RightAxis = AxisDirection::PositiveX;
        m.Hand = Handedness::RightHanded;
        m.Space = CoordinateSpace::World;
        m.UpProvenance = MetadataProvenance::ConfirmedByFormat;
        m.ForwardProvenance = MetadataProvenance::ConfirmedByFormat;
        m.RightProvenance = MetadataProvenance::ConfirmedByFormat;
        m.HandProvenance = MetadataProvenance::ConfirmedByFormat;
        m.SpaceProvenance = MetadataProvenance::ConfirmedByFormat;
        return m;
    }

    /// Camera view convention (separate semantic): camera looks along -Z in engine/world space.
    inline Animation::CoordinateMetadata EngineCameraCoordinateConvention()
    {
        using namespace Animation;
        CoordinateMetadata m;
        m.UpAxis = AxisDirection::PositiveY;
        m.ForwardAxis = AxisDirection::NegativeZ;
        m.RightAxis = AxisDirection::PositiveX;
        m.Hand = Handedness::RightHanded;
        m.Space = CoordinateSpace::Camera;
        m.UpProvenance = MetadataProvenance::ConfirmedByFormat;
        m.ForwardProvenance = MetadataProvenance::ConfirmedByFormat;
        m.RightProvenance = MetadataProvenance::ConfirmedByFormat;
        m.HandProvenance = MetadataProvenance::ConfirmedByFormat;
        m.SpaceProvenance = MetadataProvenance::ConfirmedByFormat;
        return m;
    }

    inline Animation::UnitMetadata EngineMotionUnitConvention()
    {
        using namespace Animation;
        UnitMetadata u;
        u.Unit = DistanceUnit::Meters;
        u.MetersPerUnit = 1.0;
        u.UnitProvenance = MetadataProvenance::ConfirmedByFormat;
        u.ScaleProvenance = MetadataProvenance::ConfirmedByFormat;
        return u;
    }

    struct MotionNormalizationOptions
    {
        /// If true, missing/unknown coordinate convention is an error. If false, returns unchanged clip with warning.
        bool RequireKnownCoordinates = true;
        /// If true, missing/unknown unit scale is an error when unit conversion is requested. If false, skip unit scale.
        bool RequireKnownUnits = false;
        /// Convert coordinates (axes/handedness/space basis). Requires known source+target axes/handedness.
        bool NormalizeCoordinates = true;
        /// Convert distance units using MetersPerUnit. Rotations are not scaled.
        bool NormalizeUnits = true;
        /// Target coordinate convention; defaults to engine convention.
        Animation::CoordinateMetadata TargetCoordinates = EngineMotionCoordinateConvention();
        /// Target units; defaults to meters.
        Animation::UnitMetadata TargetUnits = EngineMotionUnitConvention();
        /// Guard: if clip coordinates already match target and normalization was previously applied by this layer, fail.
        /// Caller can also check MotionNormalizationResult::WasAlreadyNormalized.
        bool RejectAlreadyNormalized = true;
    };

    struct MotionNormalizationResult
    {
        Animation::MotionClip Clip;
        std::vector<std::string> Warnings;
        bool CoordinatesNormalized = false;
        bool UnitsNormalized = false;
        bool WasAlreadyNormalized = false;
    };

    /// Builds a 3x3 conversion matrix C such that p_target = C * p_source.
    /// Source/target metadata must have known orthogonal axes and known handedness.
    /// Returns Failure with descriptive error if metadata is insufficient/invalid.
    MotionIOResult<glm::mat3> BuildCoordinateConversionMatrix(
        const Animation::CoordinateMetadata& source,
        const Animation::CoordinateMetadata& target);

    /// Normalizes a MotionClip to target coordinate/unit conventions.
    /// - Positions: p_target = unitScale * C * p_source
    /// - Rotations: R_target = C * R_source * inverse(C), normalized, det(+1) preserved
    /// - Root and joint channels converted consistently.
    /// - No double-application: if clip already marked normalized to same target, fails or reports based on options.
    MotionIOResult<MotionNormalizationResult> NormalizeMotionClip(
        const Animation::MotionClip& clip,
        const MotionNormalizationOptions& options = {});

    /// Convenience: checks if coordinate metadata is fully known and convertible.
    bool HasConvertibleCoordinateMetadata(const Animation::CoordinateMetadata& m);
}
