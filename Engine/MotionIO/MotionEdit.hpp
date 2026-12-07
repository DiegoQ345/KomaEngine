#pragma once

#include "MotionIOTypes.hpp"
#include "Animation/MotionClip.hpp"

#include <glm/vec3.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace KomaEngine::MotionIO
{
    struct MotionEditTrim
    {
        std::size_t StartFrame = 0;
        std::size_t EndFrameInclusive = 0; // inclusive in source frame indexing
        bool Enabled = false;
    };

    struct MotionEditGlobalTransform
    {
        glm::vec3 TranslationOffset{0.0f, 0.0f, 0.0f};
        // Euler degrees, applied as intrinsic XYZ in that explicit order: Rx * Ry * Rz? We'll document clearly.
        // Internally stored also as quaternion for deterministic application.
        glm::vec3 RotationEulerDegrees{0.0f, 0.0f, 0.0f};
        bool HasTranslation = false;
        bool HasRotation = false;
    };

    struct MotionEditMirror
    {
        bool Enabled = false;
        // Plane normal in clip coordinate space. Default X=0 plane (mirror left-right across YZ plane) for engine convention.
        glm::vec3 PlaneNormal{1.0f, 0.0f, 0.0f};
        float PlaneD = 0.0f; // plane: dot(n,p)+d==0
        // Explicit joint mapping for left-right swap. Only applied when both sides exist in mapping.
        std::vector<std::pair<Animation::MotionJointId, Animation::MotionJointId>> SwapPairs;
    };

    struct MotionEditLayer
    {
        std::shared_ptr<const Animation::MotionClip> Source;
        std::string SourcePath; // optional provenance
        std::string SourceSha256; // optional provenance/integrity evidence

        MotionEditTrim Trim;
        MotionEditGlobalTransform GlobalTransform;
        MotionEditMirror Mirror;
        std::vector<std::size_t> IgnoredFrames; // source frame indices
        std::string Notes;
    };

    struct MotionEditApplyOptions
    {
        // If true, trimmed clip timestamps are rebased so first selected frame becomes 0.
        // Default false preserves original timestamps.
        bool RebaseTimestampsToZero = false;
        // If true, ignored frames are removed from output; if false they are kept but marked in metadata is not possible in MotionClip - so we remove only when applying? 
        // We represent ignored frames as excluded on apply.
        bool DropIgnoredFrames = true;
    };

    struct MotionEditApplyResult
    {
        Animation::MotionClip Clip;
        std::vector<std::string> Warnings;
        std::size_t SourceFrameCount = 0;
        std::size_t OutputFrameCount = 0;
        std::size_t IgnoredFrameCount = 0;
    };

    struct MotionEditMirrorReport
    {
        std::size_t SwappedJointCount = 0;
        std::size_t UnmappedJointCount = 0;
        std::vector<std::string> UnmappedJoints;
    };

    MotionIOResult<MotionEditApplyResult> ApplyMotionEditLayer(
        const MotionEditLayer& layer,
        const MotionEditApplyOptions& options = {});

    // Utilities for editor/UI
    MotionIOResult<Animation::MotionClip> TrimMotionClip(
        const Animation::MotionClip& clip,
        std::size_t startFrame,
        std::size_t endFrameInclusive,
        bool rebaseTimestampsToZero = false);

    MotionIOResult<Animation::MotionClip> ApplyGlobalTransformToMotionClip(
        const Animation::MotionClip& clip,
        const glm::vec3& translationOffset,
        const glm::vec3& rotationEulerDegrees,
        bool applyTranslation,
        bool applyRotation);

    MotionIOResult<Animation::MotionClip> MirrorMotionClip(
        const Animation::MotionClip& clip,
        const MotionEditMirror& mirror,
        MotionEditMirrorReport* report = nullptr);

    bool IsMotionEditLayerValid(const MotionEditLayer& layer, std::string* reason = nullptr);

    // SHA-256 utility for source integrity validation (no external deps)
    std::string ComputeSha256File(const std::string& path);
}
