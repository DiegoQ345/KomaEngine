#pragma once

#include "MotionClip.hpp"

#include <string>
#include <vector>

namespace KomaEngine::Animation
{
    struct MotionValidationError
    {
        std::string Message;
        std::string Path;
    };

    struct MotionValidationResult
    {
        std::vector<MotionValidationError> Errors;

        bool Ok() const { return Errors.empty(); }
        bool HasErrors() const { return !Errors.empty(); }

        void Add(std::string message, std::string path = {})
        {
            Errors.push_back({std::move(message), std::move(path)});
        }
    };

    inline bool HasKnownCoordinateMetadata(const CoordinateMetadata& c)
    {
        return c.UpAxis != AxisDirection::Unknown ||
               c.ForwardAxis != AxisDirection::Unknown ||
               c.RightAxis != AxisDirection::Unknown ||
               c.Hand != Handedness::Unknown;
    }

    inline bool HasKnownUnitMetadata(const UnitMetadata& u)
    {
        return u.Unit != DistanceUnit::Unknown || u.MetersPerUnit.has_value();
    }

    inline MotionValidationResult ValidateMotionJointSample(const MotionJointSample& s, const std::string& path)
    {
        MotionValidationResult r;
        if (!s.Joint.IsValid())
            r.Add("Invalid joint identifier (SemanticRoleKey must have valid role and laterality)", path + ".joint");

        if (s.Position.has_value() && !IsFinite(*s.Position))
            r.Add("Position contains non-finite component", path + ".position");

        if (s.Rotation.has_value() && !IsValidQuaternion(*s.Rotation))
            r.Add("Rotation is invalid (non-finite or zero/near-zero magnitude quaternion)", path + ".rotation");

        if (s.Confidence.has_value() && !IsValidConfidence(*s.Confidence))
            r.Add("Confidence must be finite and within [0,1]", path + ".confidence");

        if (!s.HasAnyData())
            r.Add("Joint sample has no data (position/rotation/confidence all absent)", path);

        return r;
    }

    inline MotionValidationResult ValidateMotionRootSample(const MotionRootSample& root, const std::string& path)
    {
        MotionValidationResult r;
        if (root.Position.has_value() && !IsFinite(*root.Position))
            r.Add("Root position contains non-finite component", path + ".position");
        if (root.Rotation.has_value() && !IsValidQuaternion(*root.Rotation))
            r.Add("Root rotation is invalid (non-finite or zero/near-zero magnitude quaternion)", path + ".rotation");
        if (!root.HasAnyData())
            r.Add("Root sample is present but has no data", path);
        return r;
    }

    inline MotionValidationResult ValidateMotionFrame(const MotionFrame& frame, std::size_t frameIndex)
    {
        MotionValidationResult r;
        const std::string p = "frames[" + std::to_string(frameIndex) + "]";
        if (!std::isfinite(frame.TimestampSeconds))
            r.Add("Timestamp is not finite", p + ".timestampSeconds");

        for (std::size_t i = 0; i < frame.Joints.size(); ++i)
        {
            const std::string jp = p + ".joints[" + std::to_string(i) + "]";
            MotionValidationResult jr = ValidateMotionJointSample(frame.Joints[i], jp);
            for (auto& e : jr.Errors) r.Errors.push_back(std::move(e));

            for (std::size_t k = 0; k < i; ++k)
            {
                if (frame.Joints[i].Joint == frame.Joints[k].Joint)
                {
                    r.Add("Duplicate joint identifier within frame", jp + ".joint");
                    break;
                }
            }
        }

        if (frame.Root.has_value())
        {
            MotionValidationResult rr = ValidateMotionRootSample(*frame.Root, p + ".root");
            for (auto& e : rr.Errors) r.Errors.push_back(std::move(e));
        }

        return r;
    }

    inline MotionValidationResult ValidateMotionClip(const MotionClip& clip)
    {
        MotionValidationResult r;
        if (clip.Name.empty())
            r.Add("MotionClip name must not be empty", "name");

        // Metadata/capability coherence
        if (clip.Capabilities.HasCoordinateMetadata && !HasKnownCoordinateMetadata(clip.Coordinates))
        {
            // Allowed: source declares metadata capability but values may be unknown? No - capability says source provides metadata.
            // We allow unknown values as explicit state, but capability should be coherent with presence of metadata fields.
            // Keep permissive: unknown is representable.
        }
        if (clip.Capabilities.HasUnitMetadata && !HasKnownUnitMetadata(clip.Units) && clip.Units.Unit == DistanceUnit::Unknown && !clip.Units.MetersPerUnit.has_value())
        {
            // explicit unknown is representable
        }

        if (clip.Units.MetersPerUnit.has_value())
        {
            const double mpu = *clip.Units.MetersPerUnit;
            if (!std::isfinite(mpu) || mpu <= 0.0)
                r.Add("Units.MetersPerUnit must be finite and > 0 when present", "units.metersPerUnit");
        }

        bool anyJointPos = false, anyJointRot = false, anyConf = false, anyRootPos = false, anyRootRot = false;
        double prevTs = 0.0;
        bool hasPrev = false;

        for (std::size_t i = 0; i < clip.Frames.size(); ++i)
        {
            MotionValidationResult fr = ValidateMotionFrame(clip.Frames[i], i);
            for (auto& e : fr.Errors) r.Errors.push_back(std::move(e));

            const double ts = clip.Frames[i].TimestampSeconds;
            if (std::isfinite(ts))
            {
                if (hasPrev && !(ts > prevTs))
                    r.Add("Frame timestamps must be strictly increasing", "frames[" + std::to_string(i) + "].timestampSeconds");
                prevTs = ts;
                hasPrev = true;
            }

            for (const auto& j : clip.Frames[i].Joints)
            {
                if (j.Position.has_value()) anyJointPos = true;
                if (j.Rotation.has_value()) anyJointRot = true;
                if (j.Confidence.has_value()) anyConf = true;
            }
            if (clip.Frames[i].Root.has_value())
            {
                if (clip.Frames[i].Root->Position.has_value()) anyRootPos = true;
                if (clip.Frames[i].Root->Rotation.has_value()) anyRootRot = true;
            }
        }

        if (clip.Capabilities.HasTimestamps)
        {
            if (clip.Frames.empty())
                r.Add("Capabilities declare timestamps but clip has no frames", "capabilities.hasTimestamps");
        }

        // Capabilities must not claim data that never appears? No - capability is global source declaration.
        // But if capability is false while data appears, that's inconsistent.
        if (anyJointPos && !clip.Capabilities.HasJointPositions)
            r.Add("Clip contains joint positions but capabilities.hasJointPositions is false", "capabilities.hasJointPositions");
        if (anyJointRot && !clip.Capabilities.HasJointRotations)
            r.Add("Clip contains joint rotations but capabilities.hasJointRotations is false", "capabilities.hasJointRotations");
        if (anyRootPos && !clip.Capabilities.HasRootPosition)
            r.Add("Clip contains root position but capabilities.hasRootPosition is false", "capabilities.hasRootPosition");
        if (anyRootRot && !clip.Capabilities.HasRootRotation)
            r.Add("Clip contains root rotation but capabilities.hasRootRotation is false", "capabilities.hasRootRotation");
        if (anyConf && !clip.Capabilities.HasConfidence)
            r.Add("Clip contains confidence values but capabilities.hasConfidence is false", "capabilities.hasConfidence");

        // The inverse: capability true but data absent in all frames is allowed? "Capacidad disponible" means source provides it;
        // partial absence is allowed. A clip with capability true but no samples at all is suspicious but not necessarily invalid for an empty clip?
        // We'll be permissive: don't reject capability true with no data, as this is a data-model contract.

        return r;
    }
}
