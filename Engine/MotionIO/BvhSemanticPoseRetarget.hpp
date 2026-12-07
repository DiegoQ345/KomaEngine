#pragma once

#include "Animation/SemanticPose.hpp"
#include "Animation/SemanticPoseRetargeter.hpp"
#include "BvhImport.hpp"
#include "BvhTypes.hpp"
#include "MotionIOTypes.hpp"
#include "SourceProfile.hpp"

#include <glm/gtc/quaternion.hpp>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace KomaEngine::MotionIO
{
    // 08-152: BVH -> SemanticPose local-rotation retargeting helper.
    //
    // Scope:
    // - Uses BVH local rotation channels (Euler, declared order) as source local rotations.
    // - Source reference/rest local rotation for BVH joints is identity (BVH rest pose = zero channel rotations).
    // - Maps source joints to semantic roles via SourceProfile OBSERVED mappings only.
    // - Does NOT retarget Proxy/Derived role mappings as rotations (no reliable local rotation source).
    // - Target reference local rotations must be provided explicitly by caller (from destination ReferencePose,
    //   resolved externally). This keeps the helper independent of Model/Skeleton/Bone indices.
    //
    // Limitations:
    // - No root translation retargeting (can be added separately).
    // - No global transform conversion here; caller is responsible for any coordinate normalization
    //   before/after as appropriate. BVH local Euler->quat uses the BVH channel convention as parsed.
    // - Roles without observed mapping, without rotation channels, or without target reference are skipped with diagnostics.

    struct BvhSemanticPoseRetargetOptions
    {
        // If true, skip roles whose SourceProfile provenance is not Observed.
        bool ObservedMappingsOnly = true;
        // Optional per-role alignment compensation C (source-rest-local -> target-rest-local).
        std::unordered_map<std::string, glm::quat> AlignmentCompensationByRoleKey;
    };

    struct BvhSemanticPoseRetargetResult
    {
        Animation::SemanticPose Pose;
        std::vector<Animation::SemanticPoseRetargetDiagnostic> Diagnostics;
        std::vector<std::string> Warnings;
        std::uint32_t ConvertedCount = 0;
        std::uint32_t SkippedCount = 0;
    };

    inline const BvhNode* FindBvhNodeForMapping(const BvhClip& clip, const SourceJointMapping& mapping)
    {
        const auto& j = mapping.Joint;
        if (j.SourceIndex.has_value())
        {
            const size_t idx = static_cast<size_t>(*j.SourceIndex);
            if (idx < clip.Nodes.size())
            {
                const BvhNode& n = clip.Nodes[idx];
                // If name is also present, require match for safety.
                if (j.Name.empty() || n.Name == j.Name)
                    return &n;
            }
        }
        if (!j.Name.empty())
        {
            for (const auto& n : clip.Nodes)
                if (n.Name == j.Name) return &n;
        }
        if (!j.OriginalPath.empty())
        {
            for (const auto& n : clip.Nodes)
                if (n.Name == j.OriginalPath) return &n;
        }
        return nullptr;
    }

    inline bool BvhNodeHasRotationChannels(const BvhNode& node)
    {
        for (auto ch : node.Channels)
            if (IsRotationChannel(ch)) return true;
        return false;
    }

    inline std::optional<glm::quat> SampleBvhNodeLocalRotation(const BvhClip& clip, const BvhNode& node, std::uint32_t frameIndex)
    {
        if (frameIndex >= clip.FrameCount) return std::nullopt;
        if (node.ChannelOffset < 0 || node.Channels.empty()) return std::nullopt;
        if (!BvhNodeHasRotationChannels(node)) return std::nullopt;
        const size_t base = static_cast<size_t>(frameIndex) * static_cast<size_t>(clip.ChannelCount);
        const size_t off = static_cast<size_t>(node.ChannelOffset);
        if (base + off + node.Channels.size() > clip.FrameData.size()) return std::nullopt;
        const float* values = clip.FrameData.data() + base + off;
        glm::quat q = BvhEulerToQuat(node.Channels, values, node.Channels.size());
        if (!std::isfinite(q.w) || !std::isfinite(q.x) || !std::isfinite(q.y) || !std::isfinite(q.z)) return std::nullopt;
        const float len = glm::length(q);
        if (!std::isfinite(len) || len <= 1e-6f) return std::nullopt;
        return glm::normalize(q);
    }

    // Target reference rotations are keyed by SemanticRoleKey string form ("Role|Laterality|Index").
    inline BvhSemanticPoseRetargetResult RetargetBvhFrameToSemanticPose(
        const BvhClip& clip,
        std::uint32_t frameIndex,
        const SourceProfile& sourceProfile,
        const std::unordered_map<std::string, glm::quat>& targetReferenceLocalRotationsByRole,
        const BvhSemanticPoseRetargetOptions& options = {})
    {
        BvhSemanticPoseRetargetResult out;
        if (frameIndex >= clip.FrameCount)
        {
            out.Warnings.push_back("Frame index out of range");
            return out;
        }

        // Build retarget inputs from observed mappings.
        std::vector<Animation::SemanticPoseRetargetRoleInput> inputs;
        inputs.reserve(sourceProfile.Mappings.size());

        for (const auto& mapping : sourceProfile.Mappings)
        {
            if (!mapping.Role.has_value()) continue;
            const auto& role = *mapping.Role;

            if (options.ObservedMappingsOnly && mapping.Provenance != SourceMappingProvenance::Observed)
            {
                out.Diagnostics.push_back({Animation::SemanticPoseRetargetStatus::MissingSourceRotation, role,
                    "Skipped non-observed mapping (proxy/derived not retargeted as local rotation)"});
                ++out.SkippedCount;
                continue;
            }

            // Only retarget mappings that actually correspond to direct observed role mappings.
            if (mapping.Provenance == SourceMappingProvenance::Proxy)
            {
                out.Diagnostics.push_back({Animation::SemanticPoseRetargetStatus::MissingSourceRotation, role,
                    "Skipped proxy mapping for rotation retargeting"});
                ++out.SkippedCount;
                continue;
            }

            const BvhNode* node = FindBvhNodeForMapping(clip, mapping);
            if (node == nullptr)
            {
                out.Diagnostics.push_back({Animation::SemanticPoseRetargetStatus::MissingSourceRotation, role,
                    "BVH node not found for mapped source joint"});
                ++out.SkippedCount;
                continue;
            }
            if (!BvhNodeHasRotationChannels(*node))
            {
                out.Diagnostics.push_back({Animation::SemanticPoseRetargetStatus::MissingSourceRotation, role,
                    "BVH node has no rotation channels; role left unassigned"});
                ++out.SkippedCount;
                continue;
            }

            auto qSource = SampleBvhNodeLocalRotation(clip, *node, frameIndex);
            if (!qSource.has_value())
            {
                out.Diagnostics.push_back({Animation::SemanticPoseRetargetStatus::InvalidSourceRotation, role,
                    "Failed to sample/normalize BVH local rotation"});
                ++out.SkippedCount;
                continue;
            }

            const std::string roleKey = role.Role.Key + "|" + std::string(Rig::ToString(role.Lat)) + "|" + (role.Index.has_value() ? std::to_string(*role.Index) : std::string("none"));
            auto itRef = targetReferenceLocalRotationsByRole.find(roleKey);
            if (itRef == targetReferenceLocalRotationsByRole.end())
            {
                out.Diagnostics.push_back({Animation::SemanticPoseRetargetStatus::MissingTargetReference, role,
                    "Missing target reference local rotation for role"});
                ++out.SkippedCount;
                continue;
            }

            Animation::SemanticPoseRetargetRoleInput in;
            in.Role = role;
            in.SourceLocalRotation = *qSource;
            in.HasSourceLocalRotation = true;
            in.SourceReferenceLocalRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f); // BVH rest
            in.HasSourceReferenceLocalRotation = true;
            in.TargetReferenceLocalRotation = itRef->second;
            in.HasTargetReferenceLocalRotation = true;

            auto itC = options.AlignmentCompensationByRoleKey.find(roleKey);
            if (itC != options.AlignmentCompensationByRoleKey.end())
            {
                in.AlignmentCompensation = itC->second;
                in.HasAlignmentCompensation = true;
            }

            inputs.push_back(in);
        }

        auto built = Animation::BuildSemanticPoseFromLocalRotations(inputs);
        out.Pose = std::move(built.Pose);
        out.Diagnostics.insert(out.Diagnostics.end(), built.Diagnostics.begin(), built.Diagnostics.end());
        for (const auto& d : built.Diagnostics)
        {
            if (d.Status == Animation::SemanticPoseRetargetStatus::Ok) ++out.ConvertedCount;
        }

        // Note: derived/proxy semantic assignments in SourceProfile are intentionally not converted to rotations.
        if (!sourceProfile.DerivedMappings.empty())
        {
            out.Warnings.push_back("SourceProfile derived/proxy role assignments were not converted to local rotations (no reliable local orientation source).");
        }

        return out;
    }
}
