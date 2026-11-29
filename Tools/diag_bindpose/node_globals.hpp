#pragma once
#include "Assets/Skeleton.hpp"
#include "Engine/Assets/Import/ModelImporter.hpp"
#include <glm/mat4x4.hpp>
#include <memory>
#include <unordered_map>
#include <vector>

struct NodeParentMap
{
    std::unordered_map<const ModelNode*, const ModelNode*> parentOf;
    std::unordered_map<std::size_t, glm::mat4> globalByTableIndex;
};

NodeParentMap BuildNodeParentMapAndGlobals(const Model& model);
