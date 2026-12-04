#pragma once

#include "IMotionExtractionBackend.hpp"

#include <string>

namespace KomaEngine::MotionIO
{
    /// Dummy backend: demonstrates IMotionExtractionBackend contract without real tools.
    /// It does NOT run any external extraction tool; it only produces a synthetic intermediate reference.
    class DummyMotionExtractionBackend final : public IMotionExtractionBackend
    {
    public:
        static constexpr const char* kId = "dummy.motion_extraction";
        static constexpr const char* kFormat = "koma.synthetic.motion";

        std::string_view GetId() const override { return kId; }

        std::vector<std::string> GetSupportedInputTypes() const override
        {
            return {"synthetic-video", "mp4-test"};
        }

        MotionIOResult<MotionExtractionOutput> Extract(
            const MotionExtractionInput& input,
            const MotionExtractionOptions& /*options*/ = {}) const override
        {
            if (input.VideoPath.empty())
            {
                return MotionIOResult<MotionExtractionOutput>::Failure(
                    MotionIOErrorCode::InvalidInput,
                    "VideoPath must not be empty",
                    GetId().data());
            }
            if (input.InputType.empty())
            {
                return MotionIOResult<MotionExtractionOutput>::Failure(
                    MotionIOErrorCode::InvalidInput,
                    "InputType must not be empty",
                    GetId().data());
            }

            bool supported = false;
            for (const auto& t : GetSupportedInputTypes())
                if (t == input.InputType) { supported = true; break; }
            if (!supported)
            {
                return MotionIOResult<MotionExtractionOutput>::Failure(
                    MotionIOErrorCode::InvalidInput,
                    "Unsupported input type: " + input.InputType,
                    GetId().data());
            }

            MotionExtractionOutput out;
            out.IntermediateFilePath = input.VideoPath + ".koma_synth_motion";
            out.BackendId = std::string(GetId());
            out.Format = kFormat;
            return MotionIOResult<MotionExtractionOutput>::Success(std::move(out));
        }
    };
}
