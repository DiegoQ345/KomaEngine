#pragma once

#include "BoneRef.hpp"
#include "BoneType.hpp"
#include "SemanticRole.hpp"

#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace KomaEngine::Rig
{
    enum class AuxiliaryBoneType
    {
        Twist,
        Corrective,
        Hair,
        Clothing,
        Cape,
        Tail,
        Accessory
    };

    inline std::string_view ToString(AuxiliaryBoneType type)
    {
        switch (type)
        {
        case AuxiliaryBoneType::Twist: return "Twist";
        case AuxiliaryBoneType::Corrective: return "Corrective";
        case AuxiliaryBoneType::Hair: return "Hair";
        case AuxiliaryBoneType::Clothing: return "Clothing";
        case AuxiliaryBoneType::Cape: return "Cape";
        case AuxiliaryBoneType::Tail: return "Tail";
        case AuxiliaryBoneType::Accessory: return "Accessory";
        }
        return "Unknown";
    }

    inline bool IsValidAuxiliaryBoneType(AuxiliaryBoneType type)
    {
        switch (type)
        {
        case AuxiliaryBoneType::Twist:
        case AuxiliaryBoneType::Corrective:
        case AuxiliaryBoneType::Hair:
        case AuxiliaryBoneType::Clothing:
        case AuxiliaryBoneType::Cape:
        case AuxiliaryBoneType::Tail:
        case AuxiliaryBoneType::Accessory:
            return true;
        }
        return false;
    }

    // Compatibility with general BoneType classification.
    // Twist/Corrective auxiliaries are compatible with BoneType::Twist/BoneType::Corrective respectively.
    // Other auxiliary subtypes do not imply/require automatic BoneType changes.
    inline bool IsAuxiliaryBoneTypeCompatibleWithBoneType(AuxiliaryBoneType aux, BoneType boneType)
    {
        if (aux == AuxiliaryBoneType::Twist)
            return boneType == BoneType::Twist;
        if (aux == AuxiliaryBoneType::Corrective)
            return boneType == BoneType::Corrective;
        return true; // Hair/Clothing/Cape/Tail/Accessory: no automatic BoneType constraint
    }

    inline bool AuxiliaryBoneTypeRequiresBoneTypeMatch(AuxiliaryBoneType aux)
    {
        return aux == AuxiliaryBoneType::Twist || aux == AuxiliaryBoneType::Corrective;
    }

    using AuxiliaryBoneReference = std::variant<BoneRef, SemanticRoleKey>;

    struct AuxiliaryBoneClassification
    {
        BoneRef Bone; // identity
        AuxiliaryBoneType Type = AuxiliaryBoneType::Twist;
        std::optional<AuxiliaryBoneReference> Reference; // BoneRef or SemanticRoleKey
        std::optional<std::string> SecondaryGroupId; // stable BodyGroup Id
    };

    enum class AuxiliaryReferenceDiagnosticReason
    {
        MissingReference,
        UnresolvableReference
    };

    struct AuxiliaryReferenceDiagnostic
    {
        BoneRef Bone;
        AuxiliaryBoneType Type = AuxiliaryBoneType::Twist;
        AuxiliaryReferenceDiagnosticReason Reason = AuxiliaryReferenceDiagnosticReason::MissingReference;
    };

    inline std::string_view ToString(AuxiliaryReferenceDiagnosticReason reason)
    {
        switch (reason)
        {
        case AuxiliaryReferenceDiagnosticReason::MissingReference: return "MissingReference";
        case AuxiliaryReferenceDiagnosticReason::UnresolvableReference: return "UnresolvableReference";
        }
        return "Unknown";
    }
}
