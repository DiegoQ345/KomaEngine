#pragma once

#include "BoneRef.hpp"
#include "BoneType.hpp"

#include <cmath>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace KomaEngine::Rig
{
    struct AuxiliaryBoneWeight
    {
        BoneRef Bone;
        BoneType Type = BoneType::Twist; // Twist or Corrective
        float Weight = 0.0f;
    };

    struct DeformationChainSegment
    {
        BoneRef StartBone;
        BoneRef EndBone;
        std::vector<AuxiliaryBoneWeight> Auxiliaries;
    };

    struct DeformationChain
    {
        std::string Id;   // stable identifier
        std::string Name; // descriptive
        std::vector<BoneRef> MainBones; // ordered root->leaf along hierarchy
        std::vector<DeformationChainSegment> Segments; // between consecutive main bones
    };

    namespace DeformationChainRules
    {
        inline constexpr float kWeightSumTolerance = 1e-4f;

        inline bool IsStrictDescendantOf(const BoneRef& descendant, const BoneRef& ancestor)
        {
            if (!descendant.IsValid() || !ancestor.IsValid())
                return false;
            const auto& d = descendant.PathSegments;
            const auto& a = ancestor.PathSegments;
            if (d.size() <= a.size())
                return false;
            for (std::size_t i = 0; i < a.size(); ++i)
            {
                if (d[i] != a[i])
                    return false;
            }
            return true;
        }

        inline bool IsStrictAncestorOf(const BoneRef& ancestor, const BoneRef& descendant)
        {
            return IsStrictDescendantOf(descendant, ancestor);
        }

        inline bool IsOnDirectPath(const BoneRef& node, const BoneRef& start, const BoneRef& end)
        {
            // Node must be on the direct hierarchical path between start and end:
            // start < node < end by path prefix.
            return IsStrictDescendantOf(node, start) && IsStrictDescendantOf(end, node);
        }

        inline bool IsValidAuxiliaryType(BoneType type)
        {
            return type == BoneType::Twist || type == BoneType::Corrective;
        }

        inline bool IsFiniteWeight(float w)
        {
            return std::isfinite(w);
        }
    }
}
