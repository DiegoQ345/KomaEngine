#pragma once

#include "IMotionSourceAdapter.hpp"
#include "Animation/MotionValidation.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

namespace KomaEngine::MotionIO
{
    /// Dummy adapter: converts synthetic intermediate source to canonical MotionClip.
    class DummyMotionSourceAdapter final : public IMotionSourceAdapter
    {
    public:
        static constexpr const char* kId = "dummy.motion_source";
        static constexpr const char* kSourceType = "koma.synthetic.motion";

        std::string_view GetId() const override { return kId; }

        std::vector<std::string> GetSupportedSourceTypes() const override
        {
            return {kSourceType};
        }

        Animation::MotionCapabilities GetCapabilities(const MotionSourceInput& input) const override
        {
            Animation::MotionCapabilities caps{};
            if (IsSupported(input))
            {
                caps.HasTimestamps = true;
                caps.HasJointPositions = true;
                caps.HasJointRotations = false;
                caps.HasRootPosition = true;
                caps.HasRootRotation = false;
                caps.HasConfidence = true;
                caps.HasCoordinateMetadata = true;
                caps.HasUnitMetadata = true;
            }
            return caps;
        }

        MotionIOResult<MotionSourceOutput> Read(const MotionSourceInput& input) const override
        {
            if (input.Path.empty())
            {
                return MotionIOResult<MotionSourceOutput>::Failure(
                    MotionIOErrorCode::InvalidInput, "Input path must not be empty", GetId().data());
            }
            if (!IsSupported(input))
            {
                return MotionIOResult<MotionSourceOutput>::Failure(
                    MotionIOErrorCode::InvalidInput,
                    "Unsupported synthetic source: " + input.SourceType,
                    GetId().data());
            }
            if (input.Path.find("unavailable") != std::string::npos)
            {
                return MotionIOResult<MotionSourceOutput>::Failure(
                    MotionIOErrorCode::IntermediateFileUnavailable,
                    "Intermediate file unavailable: " + input.Path,
                    GetId().data());
            }
            if (input.Path.find("badclip") != std::string::npos)
            {
                return MotionIOResult<MotionSourceOutput>::Failure(
                    MotionIOErrorCode::InvalidMotionClip,
                    "Adapter produced invalid MotionClip (simulated)",
                    GetId().data());
            }

            MotionSourceOutput out;
            out.Clip = MakeSyntheticClip(input.Path);
            out.Capabilities = GetCapabilities(input);
            out.Clip.Capabilities = out.Capabilities;

            auto vr = Animation::ValidateMotionClip(out.Clip);
            if (!vr.Ok())
            {
                return MotionIOResult<MotionSourceOutput>::Failure(
                    MotionIOErrorCode::InvalidMotionClip,
                    "Adapter produced invalid MotionClip: " + vr.Errors.front().Message,
                    GetId().data());
            }
            if (out.Clip.Capabilities.HasJointPositions != out.Capabilities.HasJointPositions ||
                out.Clip.Capabilities.HasRootPosition != out.Capabilities.HasRootPosition)
            {
                return MotionIOResult<MotionSourceOutput>::Failure(
                    MotionIOErrorCode::InternalError,
                    "Capabilities mismatch",
                    GetId().data());
            }

            return MotionIOResult<MotionSourceOutput>::Success(std::move(out));
        }

    private:
        static bool IsSupported(const MotionSourceInput& input)
        {
            return input.SourceType == kSourceType || input.Path.ends_with(".koma_synth_motion");
        }

        static Animation::MotionClip MakeSyntheticClip(const std::string& sourcePath)
        {
            using namespace KomaEngine::Rig;
            Animation::MotionClip clip;
            clip.Name = "dummy_synthetic_clip";
            clip.Coordinates.UpAxis = Animation::AxisDirection::PositiveY;
            clip.Coordinates.ForwardAxis = Animation::AxisDirection::PositiveZ;
            clip.Coordinates.RightAxis = Animation::AxisDirection::PositiveX;
            clip.Coordinates.Hand = Animation::Handedness::RightHanded;
            clip.Units.Unit = Animation::DistanceUnit::Meters;
            clip.Units.MetersPerUnit = 1.0;

            for (int i = 0; i < 3; ++i)
            {
                Animation::MotionFrame f;
                f.TimestampSeconds = i * 0.5;
                Animation::MotionJointSample js;
                js.Joint = {SemanticRoles::Wrist, Laterality::Left, std::nullopt};
                js.Position = glm::vec3(static_cast<float>(i), 1.0f, 0.0f);
                js.Confidence = 1.0f - (i * 0.1f);
                f.Joints.push_back(js);
                f.Root = Animation::MotionRootSample{glm::vec3(0.0f, 0.0f, static_cast<float>(i) * 0.1f), std::nullopt};
                clip.Frames.push_back(std::move(f));
            }
            (void)sourcePath;
            return clip;
        }
    };
}
