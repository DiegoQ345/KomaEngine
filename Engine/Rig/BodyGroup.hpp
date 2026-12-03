#pragma once

#include "BoneRef.hpp"

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace KomaEngine::Rig
{
    struct BodyGroup
    {
        std::string Id;    // Stable identifier. Must not change on rename.
        std::string Name;  // Editable visible name.
        std::vector<BoneRef> Bones;

        BodyGroup() = default;
        BodyGroup(std::string id, std::string name)
            : Id(std::move(id)), Name(std::move(name))
        {
        }
    };

    namespace BodyGroups
    {
        inline constexpr std::string_view Torso = "Torso";
        inline constexpr std::string_view Head = "Head";
        inline constexpr std::string_view LeftArm = "LeftArm";
        inline constexpr std::string_view RightArm = "RightArm";
        inline constexpr std::string_view LeftLeg = "LeftLeg";
        inline constexpr std::string_view RightLeg = "RightLeg";
        inline constexpr std::string_view Hands = "Hands";
        inline constexpr std::string_view Feet = "Feet";
        inline constexpr std::string_view Accessories = "Accessories";

        inline std::vector<BodyGroup> CreateBaseGroups()
        {
            return {
                BodyGroup{std::string(Torso), "Torso"},
                BodyGroup{std::string(Head), "Head"},
                BodyGroup{std::string(LeftArm), "Left Arm"},
                BodyGroup{std::string(RightArm), "Right Arm"},
                BodyGroup{std::string(LeftLeg), "Left Leg"},
                BodyGroup{std::string(RightLeg), "Right Leg"},
                BodyGroup{std::string(Hands), "Hands"},
                BodyGroup{std::string(Feet), "Feet"},
                BodyGroup{std::string(Accessories), "Accessories"},
            };
        }

        inline std::vector<std::string_view> BaseGroupIds()
        {
            return {Torso, Head, LeftArm, RightArm, LeftLeg, RightLeg, Hands, Feet, Accessories};
        }
    }
}
