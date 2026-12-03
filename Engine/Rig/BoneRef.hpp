#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace KomaEngine::Rig
{
    /// Independent reference to a bone in a hierarchy.
    /// Identity is defined exclusively by the hierarchical path segments.
    /// DisplayName is informational only and is not used for identity.
    struct BoneRef
    {
        /// Hierarchical path segments, from root to target bone.
        /// Example: {"Root", "Spine", "LeftArm"}.
        /// Each segment is one hierarchy level name. Empty segments are invalid.
        std::vector<std::string> PathSegments;

        /// Informative name for readability/diagnostics. Not an identity key.
        std::string DisplayName;

        BoneRef() = default;

        BoneRef(std::vector<std::string> pathSegments, std::string displayName = {})
            : PathSegments(std::move(pathSegments))
            , DisplayName(std::move(displayName))
        {
        }

        static BoneRef FromPathString(std::string_view path, char separator = '/', std::string displayName = {})
        {
            BoneRef ref;
            ref.DisplayName = std::move(displayName);
            if (path.empty())
                return ref;

            std::size_t start = 0;
            while (start <= path.size())
            {
                const std::size_t pos = path.find(separator, start);
                const std::size_t len = (pos == std::string_view::npos) ? (path.size() - start) : (pos - start);
                ref.PathSegments.emplace_back(path.substr(start, len));
                if (pos == std::string_view::npos)
                    break;
                start = pos + 1;
            }
            return ref;
        }

        bool IsValid() const
        {
            if (PathSegments.empty())
                return false;
            for (const std::string& segment : PathSegments)
            {
                if (segment.empty())
                    return false;
            }
            return true;
        }

        std::string ToPathString(char separator = '/') const
        {
            std::string out;
            for (std::size_t i = 0; i < PathSegments.size(); ++i)
            {
                if (i > 0)
                    out.push_back(separator);
                out += PathSegments[i];
            }
            return out;
        }

        const std::string& LeafName() const
        {
            static const std::string kEmpty;
            if (PathSegments.empty())
                return kEmpty;
            return PathSegments.back();
        }

        friend bool operator==(const BoneRef& a, const BoneRef& b)
        {
            return a.PathSegments == b.PathSegments;
        }

        friend bool operator!=(const BoneRef& a, const BoneRef& b)
        {
            return !(a == b);
        }
    };
}
