#pragma once

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <string>
#include <vector>

namespace KomaEngine
{
    struct PositionKey
    {
        double Time = 0.0;
        glm::vec3 Value{0.0f};
    };

    struct RotationKey
    {
        double Time = 0.0;
        glm::quat Value{1.0f, 0.0f, 0.0f, 0.0f};
    };

    struct ScaleKey
    {
        double Time = 0.0;
        glm::vec3 Value{1.0f};
    };

    struct AnimationTrack
    {
        std::size_t NodeIndex = static_cast<std::size_t>(-1);
        std::string NodeName;
        std::vector<PositionKey> PositionKeys;
        std::vector<RotationKey> RotationKeys;
        std::vector<ScaleKey> ScaleKeys;
    };

    struct AnimationClip
    {
        std::string Name;
        double Duration = 0.0;
        double TicksPerSecond = 0.0;
        std::vector<AnimationTrack> Tracks;
    };
}
