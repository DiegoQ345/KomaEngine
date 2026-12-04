#pragma once

#include "MotionIOTypes.hpp"
#include "MotionExtractionJob.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace KomaEngine::MotionIO
{
    /// Backend: video -> intermediate motion file. No direct MotionClip return.
    /// Start() provides async/pollable extraction; default wraps sync Extract() for compatibility.
    class IMotionExtractionBackend
    {
    public:
        virtual ~IMotionExtractionBackend() = default;

        virtual std::string_view GetId() const = 0;
        virtual std::vector<std::string> GetSupportedInputTypes() const = 0;

        virtual MotionIOResult<MotionExtractionOutput> Extract(
            const MotionExtractionInput& input,
            const MotionExtractionOptions& options = {}) const = 0;

        /// Optional async extraction. Default: synchronous completion via Extract().
        /// Implementations may override to run in background without blocking caller.
        virtual std::shared_ptr<MotionExtractionJob> Start(
            const MotionExtractionInput& input,
            const MotionExtractionOptions& options = {})
        {
            return std::make_shared<CompletedMotionExtractionJob>(Extract(input, options));
        }
    };
}
