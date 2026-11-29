#include "node_globals.hpp"
#include <functional>

NodeParentMap BuildNodeParentMapAndGlobals(const Model& model)
{
    NodeParentMap map;

    std::function<void(const ModelNode*, const ModelNode*)> walkParent = [&](const ModelNode* n, const ModelNode* p) {
        if (!n)
            return;
        map.parentOf[n] = p;
        for (const auto& ch : n->Children)
            walkParent(&ch, n);
    };
    walkParent(&model.RootNode, nullptr);

    std::unordered_map<const ModelNode*, std::size_t> ptrToIdx;
    for (std::size_t i = 0; i < model.NodeTable.size(); ++i)
    {
        if (model.NodeTable[i])
            ptrToIdx[model.NodeTable[i].get()] = i;
    }

    std::function<void(const ModelNode*, const glm::mat4&)> walkGlobal = [&](const ModelNode* n, const glm::mat4& pg) {
        if (!n)
            return;
        const glm::mat4 g = pg * n->LocalTransform;
        auto it = ptrToIdx.find(n);
        if (it != ptrToIdx.end())
            map.globalByTableIndex[it->second] = g;
        for (const auto& ch : n->Children)
            walkGlobal(&ch, g);
    };
    walkGlobal(&model.RootNode, glm::mat4(1.0f));
    return map;
}
