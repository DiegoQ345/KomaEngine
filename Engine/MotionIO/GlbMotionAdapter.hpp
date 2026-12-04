#pragma once

#include "MotionIOTypes.hpp"
#include "MotionNormalization.hpp"
#include "Animation/MotionClip.hpp"
#include "Assets/Animation.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace KomaEngine::MotionIO
{
    struct GlbMotionImportOptions
    {
        /// Explicit node name -> SemanticRoleKey mapping. No automatic inference.
        std::map<std::string, Animation::MotionJointId> NodeNameToJointId;
        /// Explicit node index -> SemanticRoleKey mapping (stable when names are duplicated).
        std::map<size_t, Animation::MotionJointId> NodeIndexToJointId;
        /// Optional explicit root node name. If set, that node's position/rotation channels become MotionClip.Root.
        /// If not set, no root motion is extracted (even if a node is named "Root"/"Hips").
        std::optional<std::string> RootNodeName;
        /// Optional explicit root node index. Takes precedence over RootNodeName when set.
        std::optional<size_t> RootNodeIndex;
        /// Clip index to import from Model.Animations. Default 0 (convenience for callers).
        size_t ClipIndex = 0;
        /// If true, sets glTF-convention coordinate/unit metadata (RH, +Y up, +Z asset front, meters (glTF)).
        /// This is format-confirmed for glTF/GLB; only disable if you know the source differs.
        bool SetGltfCoordinateMetadata = true;
        /// Optional post-import normalization. Not applied when absent.
        std::optional<MotionNormalizationOptions> Normalization;
    };

    struct GlbMotionImportResult
    {
        Animation::MotionClip Clip;
        std::vector<std::string> UnmappedNodes;
        std::vector<std::string> Warnings;
        size_t ImportedTrackCount = 0;
        size_t SkippedTrackCount = 0;
    };

    /// Converts an already-imported Asset AnimationClip (from ModelImporter/Assimp) to MotionClip.
    /// Does NOT perform file I/O or Assimp parsing.
    MotionIOResult<GlbMotionImportResult> ImportGlbAnimationClip(
        const KomaEngine::AnimationClip& sourceClip,
        const GlbMotionImportOptions& options = {});
}
