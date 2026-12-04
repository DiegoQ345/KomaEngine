#pragma once

#include "MotionIOTypes.hpp"
#include "Animation/MotionClip.hpp"

#include <string>
#include <string_view>
#include <vector>

namespace KomaEngine::MotionIO
{
    struct MotionSourceInput
    {
        std::string Path;       // File path or source identifier (contract-defined)
        std::string SourceType; // Optional type hint (e.g. "bvh", "synthetic")
    };

    struct MotionSourceOutput
    {
        Animation::MotionClip Clip;
        Animation::MotionCapabilities Capabilities; // must be coherent with Clip
    };

    /// Adapter: stored/source motion -> canonical MotionClip.
    /// Does not perform real-time extraction from raw video; that is IMotionExtractionBackend's responsibility.
    class IMotionSourceAdapter
    {
    public:
        virtual ~IMotionSourceAdapter() = default;

        virtual std::string_view GetId() const = 0;
        virtual std::vector<std::string> GetSupportedSourceTypes() const = 0;

        /// Returns capabilities the source provides. Must not invent data.
        virtual Animation::MotionCapabilities GetCapabilities(const MotionSourceInput& input) const = 0;

        /// Reads/adapts a source into a canonical MotionClip.
        virtual MotionIOResult<MotionSourceOutput> Read(const MotionSourceInput& input) const = 0;
    };
}
