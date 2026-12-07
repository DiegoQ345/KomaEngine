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

    // ---------------------------------------------------------------------
    // 08-146: Units, body scale, temporal resampling
    // Responsibilities are separated; callers may compose them explicitly.
    // ---------------------------------------------------------------------

    struct MotionUnitNormalizationOptions
    {
        /// Target unit. 08-146 requires unifying to meters.
        Animation::DistanceUnit TargetUnit = Animation::DistanceUnit::Meters;
        /// Target MetersPerUnit. For meters, 1.0.
        double TargetMetersPerUnit = 1.0;
        /// If true, unknown/invalid source units are an error when conversion is required.
        bool RequireKnownUnits = true;
        /// Guard against accidental double conversion.
        bool RejectAlreadyNormalized = true;
    };

    struct MotionUnitNormalizationResult
    {
        Animation::MotionClip Clip;
        std::vector<std::string> Warnings;
        bool UnitsNormalized = false;
        bool WasAlreadyNormalized = false;
        double AppliedScale = 1.0;
    };

    enum class MotionBodyScaleMode : std::uint8_t
    {
        KnownHeight = 0,
        SegmentLength = 1,
    };

    struct MotionBodyScaleOptions
    {
        MotionBodyScaleMode Mode = MotionBodyScaleMode::KnownHeight;
        // KnownHeight: factor = TargetHeight / SourceHeight
        double SourceHeight = 0.0;
        double TargetHeight = 0.0;
        // SegmentLength: factor = TargetLength / SourceLength
        double SourceLength = 0.0;
        double TargetLength = 0.0;
        /// Guard against accidental double application.
        bool RejectAlreadyApplied = true;
    };

    struct MotionBodyScaleResult
    {
        Animation::MotionClip Clip;
        std::vector<std::string> Warnings;
        bool ScaleApplied = false;
        bool WasAlreadyApplied = false;
        double AppliedScale = 1.0;
    };

    enum class MotionMissingSamplePolicy : std::uint8_t
    {
        /// Conservative: if a channel/joint sample is missing in any required source keyframe,
        /// do not fabricate it in the output frame. Report it.
        PreserveAbsence = 0,
    };

    struct MotionResampleOptions
    {
        double TargetFramesPerSecond = 30.0;
        /// Policy for missing joint/channel data during resampling.
        MotionMissingSamplePolicy MissingSamplePolicy = MotionMissingSamplePolicy::PreserveAbsence;
        /// Tolerance for duration/frame-count checks in diagnostics (seconds).
        double DurationToleranceSeconds = 1.0 / 30.0;
    };

    struct MotionResampleResult
    {
        Animation::MotionClip Clip;
        std::vector<std::string> Warnings;
        bool Resampled = false;
        std::size_t InputFrameCount = 0;
        std::size_t OutputFrameCount = 0;
        std::size_t InterpolatedSampleCount = 0;
        std::size_t MissingSampleCount = 0;
        double InputDurationSeconds = 0.0;
        double OutputDurationSeconds = 0.0;
    };

    /// Converts spatial positions/root translations to target units (08-146 default: meters).
    /// Does not modify rotations, confidence, or timestamps.
    MotionIOResult<MotionUnitNormalizationResult> NormalizeMotionUnits(
        const Animation::MotionClip& clip,
        const MotionUnitNormalizationOptions& options = {});

    /// Applies an explicit body scale factor to spatial positions/root translations.
    /// Does not modify rotations, confidence, timestamps, skeleton, bind pose, or weights.
    MotionIOResult<MotionBodyScaleResult> NormalizeMotionBodyScale(
        const Animation::MotionClip& clip,
        const MotionBodyScaleOptions& options);

    /// Resamples a MotionClip to a constant FPS timeline using deterministic interpolation.
    /// - Positions/root position: linear interpolation
    /// - Rotations/root rotation: SLERP (normalized, validated)
    /// - Confidence: linear interpolation clamped to [0,1]
    /// No extrapolation outside available interval. Missing channels are not fabricated.
    MotionIOResult<MotionResampleResult> ResampleMotionClip(
        const Animation::MotionClip& clip,
        const MotionResampleOptions& options = {});

    // ---------------------------------------------------------------------
    // 08-147: Cleanup / correction
    // ---------------------------------------------------------------------

    enum class MotionSmoothFilter : std::uint8_t
    {
        OneEuro = 0,
        ButterworthLowPass2 = 1,
    };

    struct MotionSmoothOptions
    {
        MotionSmoothFilter Filter = MotionSmoothFilter::OneEuro;
        // One Euro
        double MinCutoff = 1.0;         // Hz
        double Beta = 0.0;              // speed coefficient
        double DerivativeCutoff = 1.0;  // Hz
        double NominalFrequencyHz = 0.0; // optional fallback; 0 => derive from timestamps
        double MinConfidence = 0.0;     // samples below threshold are not used as filter observations
        // Butterworth (2nd order low-pass)
        double CutoffHz = 2.0;
        double SampleRateHz = 0.0;      // 0 => infer from median dt if uniform
        double MaxIrregularDtRatio = 0.05; // for Butterworth uniformity check
        // Common
        bool SmoothPositions = true;
        bool SmoothRootPosition = true;
        bool SmoothRotations = true;
        bool SmoothRootRotation = true;
        std::vector<Animation::MotionJointId> SelectedJoints; // empty => all joints present
    };

    struct MotionSmoothResult
    {
        Animation::MotionClip Clip;
        std::vector<std::string> Warnings;
        bool Smoothed = false;
        std::size_t FilteredSamples = 0;
        std::size_t SkippedLowConfidenceSamples = 0;
    };

    struct MotionGapFillOptions
    {
        double MinConfidence = 0.5;
        double MaxGapDurationSeconds = 0.2;
        std::vector<Animation::MotionJointId> SelectedJoints; // empty => all
        bool FillStartGaps = false;
        bool FillEndGaps = false;
        bool FillPositions = true;
        bool FillRotations = true;
    };

    struct MotionGapFillResult
    {
        Animation::MotionClip Clip;
        std::vector<std::string> Warnings;
        bool Filled = false;
        std::size_t ReconstructedSamples = 0;
        std::size_t UnfilledGaps = 0;
    };

    enum class MotionOutlierPolicy : std::uint8_t
    {
        DetectOnly = 0,
        MarkInvalid = 1,
        InterpolateIfPossible = 2,
    };

    struct MotionOutlierOptions
    {
        MotionOutlierPolicy Policy = MotionOutlierPolicy::DetectOnly;
        double MaxPositionVelocity = 0.0;   // 0 => disabled
        double MaxPositionAcceleration = 0.0; // 0 => disabled
        double MaxLocalPositionDistance = 0.0; // 0 => disabled
        double RobustMadThreshold = 0.0; // 0 => disabled, typical 3-5
        double MaxAngularVelocityRadPerSec = 0.0; // 0 => disabled
        std::size_t LocalWindow = 2;
        std::vector<Animation::MotionJointId> SelectedJoints; // empty => all
    };

    struct MotionOutlierResult
    {
        Animation::MotionClip Clip;
        std::vector<std::string> Warnings;
        bool Detected = false;
        std::size_t OutliersDetected = 0;
        std::size_t OutliersTreated = 0;
    };

    struct MotionQualityMetrics
    {
        double AccelerationStdDev = 0.0; // jitter metric (main): std dev of acceleration magnitude over valid samples
        double MeanAcceleration = 0.0;
        double MaxDisplacement = 0.0;
        double RmsDisplacement = 0.0;
        std::size_t OriginalValidSamples = 0;
        std::size_t ReconstructedSamples = 0;
        std::size_t OutliersDetected = 0;
        std::size_t OutliersTreated = 0;
    };

    struct MotionQualityComparison
    {
        MotionQualityMetrics Before;
        MotionQualityMetrics After;
        double JitterReductionRatio = 0.0; // (before-after)/before
    };

    MotionIOResult<MotionSmoothResult> SmoothMotionClip(
        const Animation::MotionClip& clip,
        const MotionSmoothOptions& options = {});

    MotionIOResult<MotionGapFillResult> FillLowConfidenceGaps(
        const Animation::MotionClip& clip,
        const MotionGapFillOptions& options = {});

    MotionIOResult<MotionOutlierResult> RejectMotionOutliers(
        const Animation::MotionClip& clip,
        const MotionOutlierOptions& options = {});

    /// Computes jitter/displacement metrics against an optional reference clip.
    /// Jitter metric (08-147): standard deviation of acceleration magnitude computed from real timestamps.
    MotionQualityMetrics ComputeMotionQualityMetrics(
        const Animation::MotionClip& clip,
        const Animation::MotionClip* reference = nullptr);
}
