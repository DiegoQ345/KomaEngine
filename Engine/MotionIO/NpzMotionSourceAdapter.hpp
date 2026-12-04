#pragma once

#include "IMotionSourceAdapter.hpp"
#include "MotionNpzImport.hpp"
#include "Animation/MotionValidation.hpp"

namespace KomaEngine::MotionIO
{
    class NpzMotionSourceAdapter final : public IMotionSourceAdapter
    {
    public:
        static constexpr const char* kId = "npz.motion_source";

        std::string_view GetId() const override { return kId; }

        std::vector<std::string> GetSupportedSourceTypes() const override
        {
            return {"koma.motionextract.mediapipe_pose.npz", "npz"};
        }

        Animation::MotionCapabilities GetCapabilities(const MotionSourceInput& /*input*/) const override
        {
            Animation::MotionCapabilities c{};
            c.HasTimestamps = true;
            c.HasJointPositions = true;
            c.HasJointRotations = false;
            c.HasRootPosition = false;
            c.HasRootRotation = false;
            c.HasConfidence = true;
            c.HasCoordinateMetadata = true;
            c.HasUnitMetadata = true;
            return c;
        }

        MotionIOResult<MotionSourceOutput> Read(const MotionSourceInput& input) const override
        {
            if (input.Path.empty())
                return MotionIOResult<MotionSourceOutput>::Failure(MotionIOErrorCode::InvalidInput, "NPZ path is empty", GetId().data());
            auto r = ImportMotionClipFromNpz(input.Path);
            if (!r.Ok())
                return MotionIOResult<MotionSourceOutput>::Failure(r.Error.Code, r.Error.Message, r.Error.Context);
            MotionSourceOutput out;
            out.Clip = std::move(r.Value.Clip);
            out.Capabilities = out.Clip.Capabilities;
            auto vr = Animation::ValidateMotionClip(out.Clip);
            if (!vr.Ok())
                return MotionIOResult<MotionSourceOutput>::Failure(MotionIOErrorCode::InvalidMotionClip, "Imported MotionClip failed validation: " + vr.Errors.front().Message, GetId().data());
            return MotionIOResult<MotionSourceOutput>::Success(std::move(out));
        }
    };
}
