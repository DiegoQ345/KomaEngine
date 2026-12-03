#pragma once

#include "Rig/SkeletonProfile.hpp"
#include "Rig/SkeletonProfileValidator.hpp"

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace KomaEngine::Rig
{
    enum class SkeletonProfileSerializationErrorKind
    {
        None,
        FileNotFound,
        FileReadError,
        FileWriteError,
        MalformedJson,
        EmptyDocument,
        InvalidFormat,
        UnsupportedMajorVersion,
        UnsupportedMinorVersion,
        MissingRequiredField,
        InvalidFieldType,
        UnknownEnumValue,
        InvalidValue,
        InvalidReference,
        UnresolvableRigReference,
        UnresolvableSemanticReference,
        ValidationFailed,
        InternalError
    };

    struct SkeletonProfileSerializationError
    {
        SkeletonProfileSerializationErrorKind Kind = SkeletonProfileSerializationErrorKind::None;
        std::string Message;
        std::string Path; // JSON path / field context
    };

    struct SkeletonProfileSerializationResult
    {
        bool Ok = false;
        std::vector<SkeletonProfileSerializationError> Errors;

        bool HasErrors() const { return !Errors.empty(); }
    };

    template<typename T>
    struct SkeletonProfileLoadResult
    {
        bool Ok = false;
        T Value{};
        std::vector<SkeletonProfileSerializationError> Errors;

        bool HasErrors() const { return !Errors.empty(); }
    };

    struct SkeletonProfileRigResolver
    {
        // Available hierarchical bone paths in the loaded rig. Identity by PathSegments.
        std::vector<BoneRef> AvailableBones;

        bool Contains(const BoneRef& bone) const
        {
            for (const BoneRef& b : AvailableBones)
            {
                if (b == bone)
                    return true;
            }
            return false;
        }
    };

    struct SkeletonProfileSerializationOptions
    {
        // If true, validate references against RigResolver during Load/Deserialize.
        bool ValidateAgainstRig = false;
        SkeletonProfileRigResolver RigResolver{};

        // Optional external required semantic roles for validator.
        SkeletonProfileValidationConfig ValidationConfig{};
        bool RunProfileValidation = true;
    };

    class SkeletonProfileSerializer
    {
    public:
        static constexpr int kSchemaMajor = 1;
        static constexpr int kSchemaMinor = 0;
        static constexpr std::string_view kFormat = "KomaEngine.SkeletonProfile";

        static SkeletonProfileLoadResult<std::string> Serialize(const SkeletonProfile& profile);
        static SkeletonProfileLoadResult<SkeletonProfile> Deserialize(std::string_view jsonText,
                                                                      const SkeletonProfileSerializationOptions& options = {});

        static SkeletonProfileSerializationResult SaveToFile(const SkeletonProfile& profile, const std::filesystem::path& path);
        static SkeletonProfileLoadResult<SkeletonProfile> LoadFromFile(const std::filesystem::path& path,
                                                                        const SkeletonProfileSerializationOptions& options = {});
    };
}
