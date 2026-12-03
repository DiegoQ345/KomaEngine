#pragma once

#include <string_view>

namespace KomaEngine::Rig
{
    enum class BoneType
    {
        Deform,
        Twist,
        Corrective,
        Helper,
        Secondary,
        Control,
        Ignored,
        Unclassified
    };

    inline std::string_view ToString(BoneType type)
    {
        switch (type)
        {
        case BoneType::Deform: return "Deform";
        case BoneType::Twist: return "Twist";
        case BoneType::Corrective: return "Corrective";
        case BoneType::Helper: return "Helper";
        case BoneType::Secondary: return "Secondary";
        case BoneType::Control: return "Control";
        case BoneType::Ignored: return "Ignored";
        case BoneType::Unclassified: return "Unclassified";
        }
        return "Unknown";
    }

    inline bool IsClassifiedBoneType(BoneType type)
    {
        return type != BoneType::Unclassified;
    }
}
