#pragma once

#include "AuxiliaryBone.hpp"
#include "BoneRef.hpp"

#include <cmath>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace KomaEngine::Rig
{
    // 08-171: Secondary motion configuration (no solver/simulation). Data model only.

    enum class SecondaryMotionGroupType : std::uint8_t
    {
        Hair = 0,
        Clothing = 1,
        Cape = 2,
        Tail = 3,
        Accessory = 4
    };

    inline bool IsValidSecondaryMotionGroupType(SecondaryMotionGroupType t)
    {
        switch (t)
        {
            case SecondaryMotionGroupType::Hair:
            case SecondaryMotionGroupType::Clothing:
            case SecondaryMotionGroupType::Cape:
            case SecondaryMotionGroupType::Tail:
            case SecondaryMotionGroupType::Accessory:
                return true;
        }
        return false;
    }

    inline std::string_view ToString(SecondaryMotionGroupType t)
    {
        switch (t)
        {
            case SecondaryMotionGroupType::Hair: return "Hair";
            case SecondaryMotionGroupType::Clothing: return "Clothing";
            case SecondaryMotionGroupType::Cape: return "Cape";
            case SecondaryMotionGroupType::Tail: return "Tail";
            case SecondaryMotionGroupType::Accessory: return "Accessory";
        }
        return "Unknown";
    }

    inline bool ParseSecondaryMotionGroupType(const std::string& s, SecondaryMotionGroupType& out)
    {
        if (s == "Hair") { out = SecondaryMotionGroupType::Hair; return true; }
        if (s == "Clothing") { out = SecondaryMotionGroupType::Clothing; return true; }
        if (s == "Cape") { out = SecondaryMotionGroupType::Cape; return true; }
        if (s == "Tail") { out = SecondaryMotionGroupType::Tail; return true; }
        if (s == "Accessory") { out = SecondaryMotionGroupType::Accessory; return true; }
        return false;
    }

    inline bool SecondaryMotionGroupTypeMatchesAuxiliary(AuxiliaryBoneType aux, SecondaryMotionGroupType group)
    {
        return (aux == AuxiliaryBoneType::Hair && group == SecondaryMotionGroupType::Hair)
            || (aux == AuxiliaryBoneType::Clothing && group == SecondaryMotionGroupType::Clothing)
            || (aux == AuxiliaryBoneType::Cape && group == SecondaryMotionGroupType::Cape)
            || (aux == AuxiliaryBoneType::Tail && group == SecondaryMotionGroupType::Tail)
            || (aux == AuxiliaryBoneType::Accessory && group == SecondaryMotionGroupType::Accessory);
    }

    inline bool IsSecondaryMotionAuxiliaryType(AuxiliaryBoneType aux)
    {
        return aux == AuxiliaryBoneType::Hair || aux == AuxiliaryBoneType::Clothing || aux == AuxiliaryBoneType::Cape
            || aux == AuxiliaryBoneType::Tail || aux == AuxiliaryBoneType::Accessory;
    }

    struct SecondaryMotionJointLimit
    {
        // Cone/angular limit in degrees. 0 = locked (no movement), 180 = unrestricted by this limit.
        float MaxAngleDegrees = 45.0f;
    };

    struct SecondaryMotionChain
    {
        std::string Id;                 // stable chain id within profile context (unique per group recommended)
        std::vector<BoneRef> Bones;     // ordered root->tip, hierarchical BoneRefs
    };

    struct SecondaryMotionGroup
    {
        std::string Id; // stable unique identifier
        SecondaryMotionGroupType Type = SecondaryMotionGroupType::Hair;
        bool Enabled = true;

        // Physical/config parameters (group-global; no per-chain overrides in 08-171).
        // Stiffness: [0,1] (0 = loose, 1 = rigid). Damping: [0,1] (0 = no damping, 1 = fully damped).
        // Gravity: world/local-agnostic vector in config units (finite). Default (0,-9.8,0).
        float Stiffness = 0.5f;
        float Damping = 0.2f;
        float GravityX = 0.0f;
        float GravityY = -9.8f;
        float GravityZ = 0.0f;

        SecondaryMotionJointLimit Limits;
        std::vector<SecondaryMotionChain> Chains;

        bool IsValidConfig() const
        {
            if (Id.empty()) return false;
            if (!IsValidSecondaryMotionGroupType(Type)) return false;
            if (!std::isfinite(Stiffness) || Stiffness < 0.0f || Stiffness > 1.0f) return false;
            if (!std::isfinite(Damping) || Damping < 0.0f || Damping > 1.0f) return false;
            if (!std::isfinite(GravityX) || !std::isfinite(GravityY) || !std::isfinite(GravityZ)) return false;
            if (!std::isfinite(Limits.MaxAngleDegrees) || Limits.MaxAngleDegrees < 0.0f || Limits.MaxAngleDegrees > 180.0f) return false;
            if (Chains.empty()) return false;
            for (const auto& chain : Chains)
            {
                if (chain.Id.empty()) return false;
                if (chain.Bones.empty()) return false;
                for (const auto& b : chain.Bones)
                    if (!b.IsValid()) return false;
                // no duplicate bones inside same chain
                for (std::size_t i = 0; i < chain.Bones.size(); ++i)
                    for (std::size_t j = i + 1; j < chain.Bones.size(); ++j)
                        if (chain.Bones[i] == chain.Bones[j]) return false;
            }
            // no duplicate chain ids within group
            for (std::size_t i = 0; i < Chains.size(); ++i)
                for (std::size_t j = i + 1; j < Chains.size(); ++j)
                    if (Chains[i].Id == Chains[j].Id) return false;
            // no duplicate bone across chains in the same group
            for (std::size_t a = 0; a < Chains.size(); ++a)
                for (std::size_t b = a + 1; b < Chains.size(); ++b)
                    for (const auto& ba : Chains[a].Bones)
                        for (const auto& bb : Chains[b].Bones)
                            if (ba == bb) return false;
            return true;
        }
    };
}
