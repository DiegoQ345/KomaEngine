#pragma once

#include "MotionIOTypes.hpp"
#include "MotionNormalization.hpp"
#include "Animation/MotionClip.hpp"

#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace KomaEngine::MotionIO
{
    struct NpzArray
    {
        std::string DType; // e.g. "<f4", "<f8", "<i4", "<i8", "|b1", "<U33"
        std::vector<size_t> Shape;
        std::vector<uint8_t> Data; // raw bytes in file order
        bool FortranOrder = false;
    };

    struct NpzDocument
    {
        std::map<std::string, NpzArray> Arrays;
    };

    struct MotionNpzImportOptions
    {
        bool AllowMissingOptionalMetadata = true;
        /// Optional post-import normalization. Not applied when absent.
        std::optional<MotionNormalizationOptions> Normalization;
    };

    struct MotionNpzImportResult
    {
        KomaEngine::Animation::MotionClip Clip;
        std::vector<std::string> Warnings; // info loss / non-fatal notes
    };

    MotionIOResult<NpzDocument> ReadNpzDocument(const std::string& path);
    MotionIOResult<MotionNpzImportResult> ImportMotionClipFromNpz(const std::string& path, const MotionNpzImportOptions& options = {});
}
