#pragma once

#include "IMotionSourceAdapter.hpp"
#include "BvhImport.hpp"

namespace KomaEngine::MotionIO
{
    class BvhMotionSourceAdapter final : public IMotionSourceAdapter
    {
    public:
        static constexpr const char* kId = "bvh.motion_source";

        explicit BvhMotionSourceAdapter(BvhImportOptions options = {}) : m_Options(std::move(options)) {}

        std::string_view GetId() const override { return kId; }

        std::vector<std::string> GetSupportedSourceTypes() const override { return {"bvh"}; }

        Animation::MotionCapabilities GetCapabilities(const MotionSourceInput& /*input*/) const override
        {
            Animation::MotionCapabilities c{};
            c.HasTimestamps = true;
            c.HasJointPositions = true; // BVH may have position channels; conservative declaration
            c.HasJointRotations = true;
            c.HasRootPosition = true;
            c.HasRootRotation = true;
            c.HasConfidence = false;
            c.HasCoordinateMetadata = false;
            c.HasUnitMetadata = false;
            return c;
        }

        MotionIOResult<MotionSourceOutput> Read(const MotionSourceInput& input) const override
        {
            if (input.Path.empty())
                return MotionIOResult<MotionSourceOutput>::Failure(MotionIOErrorCode::InvalidInput, "BVH path is empty", GetId().data());
            auto r = ImportBvhFile(input.Path, m_Options);
            if (!r.Ok())
                return MotionIOResult<MotionSourceOutput>::Failure(r.Error.Code, r.Error.Message, r.Error.Context);
            MotionSourceOutput out;
            out.Clip = std::move(r.Value.Clip);
            out.Capabilities = out.Clip.Capabilities;
            return MotionIOResult<MotionSourceOutput>::Success(std::move(out));
        }

        /// Rich read with intermediate BVH, unmapped nodes and warnings.
        MotionIOResult<BvhImportResult> ReadDetailed(const MotionSourceInput& input) const
        {
            if (input.Path.empty())
                return MotionIOResult<BvhImportResult>::Failure(MotionIOErrorCode::InvalidInput, "BVH path is empty", GetId().data());
            return ImportBvhFile(input.Path, m_Options);
        }

        const BvhImportOptions& GetOptions() const { return m_Options; }

    private:
        BvhImportOptions m_Options;
    };
}
