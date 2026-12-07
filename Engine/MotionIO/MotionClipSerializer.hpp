#pragma once

#include "MotionIOTypes.hpp"
#include "Animation/MotionClip.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace KomaEngine::MotionIO
{
    struct MotionClipDocument
    {
        Animation::MotionClip Clip;
        // Provenance (optional but preserved when present)
        std::string SourceFormat; // logical format identifier (e.g. "bvh","glb","npz","motionextract")
        std::string SourcePath;   // logical/original path at capture time; may no longer exist
        std::string SourceSha256Hex; // SHA-256 hex of original source file; empty if unknown
    };

    struct MotionClipFormatInfo
    {
        static constexpr char kMagic[8] = {'K','O','M','A','M','O','T','\0'};
        static constexpr std::uint32_t kFormatVersion = 1;
        static constexpr std::uint32_t kSchemaVersion = 1;
        static constexpr std::uint32_t kMaxNameBytes = 4096;
        static constexpr std::uint32_t kMaxFrames = 2'000'000;
        static constexpr std::uint32_t kMaxJointsPerFrame = 4096;
        static constexpr std::uint32_t kMaxStringBytes = 16 * 1024;
        static constexpr std::uint32_t kMaxSha256HexBytes = 128;
    };

    struct MotionClipSaveOptions
    {
        // When true, compute and store SHA-256 of SourcePath if SourceSha256Hex is empty and SourcePath exists.
        bool ComputeSourceHashIfMissing = false;
        // Overwrite destination atomically (temp+replace). If false and file exists, fail.
        bool OverwriteExisting = true;
    };

    struct MotionClipLoadOptions
    {
        bool ValidateClip = true;
        // If true and SourceSha256Hex is present and SourcePath exists on disk, verify hash matches.
        bool VerifySourceHashIfPossible = false;
        // If true, missing source file is an error when VerifySourceHashIfPossible is true.
        bool RequireSourceFileForHashVerification = false;
    };

    struct MotionClipSaveResult
    {
        std::filesystem::path Path;
        std::uint64_t BytesWritten = 0;
        std::string SourceSha256Hex;
    };

    struct MotionClipLoadResult
    {
        MotionClipDocument Document;
        std::uint32_t FormatVersion = 0;
        std::uint32_t SchemaVersion = 0;
        std::vector<std::string> Warnings;
        bool SourceHashVerified = false;
    };

    // Serialize to bytes (deterministic). Does not mutate input.
    MotionIOResult<std::vector<std::uint8_t>> SerializeMotionClipDocument(const MotionClipDocument& document);

    // Deserialize from bytes. Transactional: returns error or full document.
    MotionIOResult<MotionClipLoadResult> DeserializeMotionClipDocument(const std::uint8_t* data, std::size_t size,
                                                                       const MotionClipLoadOptions& options = {});

    // Atomic save: write temp then replace. On failure, existing destination is preserved.
    MotionIOResult<MotionClipSaveResult> SaveMotionClipDocument(const MotionClipDocument& document,
                                                                const std::filesystem::path& path,
                                                                const MotionClipSaveOptions& options = {});

    // Load from file.
    MotionIOResult<MotionClipLoadResult> LoadMotionClipDocument(const std::filesystem::path& path,
                                                                const MotionClipLoadOptions& options = {});

    std::string_view MotionClipFormatMagic();
    std::uint32_t MotionClipFormatVersion();
}
