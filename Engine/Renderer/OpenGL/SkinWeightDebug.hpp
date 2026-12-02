#pragma once

#include <glm/vec3.hpp>

#include <algorithm>

namespace KomaEngine
{
    inline glm::vec3 SkinWeightToHeatmapColor(float weight)
    {
        const float t = std::clamp(weight, 0.0f, 1.0f);
        const glm::vec3 blue(0.0f, 0.0f, 1.0f);
        const glm::vec3 cyan(0.0f, 1.0f, 1.0f);
        const glm::vec3 green(0.0f, 1.0f, 0.0f);
        const glm::vec3 yellow(1.0f, 1.0f, 0.0f);
        const glm::vec3 red(1.0f, 0.0f, 0.0f);
        if (t <= 0.25f) return glm::mix(blue, cyan, t / 0.25f);
        if (t <= 0.5f)  return glm::mix(cyan, green, (t - 0.25f) / 0.25f);
        if (t <= 0.75f) return glm::mix(green, yellow, (t - 0.5f) / 0.25f);
        return glm::mix(yellow, red, (t - 0.75f) / 0.25f);
    }
}