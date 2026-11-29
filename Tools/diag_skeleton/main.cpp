#include <assimp/Importer.hpp>
#include <assimp/postprocess.h>
#include <assimp/scene.h>

#include <filesystem>
#include <iostream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

static void CountNodes(const aiNode* n, size_t& count)
{
    if (!n) return;
    ++count;
    for (unsigned i = 0; i < n->mNumChildren; ++i) CountNodes(n->mChildren[i], count);
}

static const aiNode* FindNodeByName(const aiNode* root, const std::string& name)
{
    if (!root) return nullptr;
    if (root->mName.length > 0 && std::string(root->mName.C_Str()) == name) return root;
    for (unsigned i = 0; i < root->mNumChildren; ++i)
    {
        const aiNode* r = FindNodeByName(root->mChildren[i], name);
        if (r) return r;
    }
    return nullptr;
}

static void CollectAncestorNamesToRoot(const aiNode* node, std::vector<std::string>& out)
{
    // collect from node upward is not directly stored; easier: search path by DFS not trivial.
    // We'll compute by walking down from root? Simpler: store parent map not available. Use DFS path.
}

static bool FindPathTo(const aiNode* cur, const std::string& target, std::vector<const aiNode*>& path)
{
    if (!cur) return false;
    path.push_back(cur);
    if (cur->mName.length > 0 && std::string(cur->mName.C_Str()) == target) return true;
    for (unsigned i = 0; i < cur->mNumChildren; ++i)
    {
        if (FindPathTo(cur->mChildren[i], target, path)) return true;
    }
    path.pop_back();
    return false;
}

int main(int argc, char** argv)
{
    std::filesystem::path p = "Assets/Models/Yanagi/Yanagi.fbx";
    if (argc > 1) p = argv[1];
    Assimp::Importer imp;
    const aiScene* scene = imp.ReadFile(
        p.string(),
        aiProcess_Triangulate | aiProcess_GenNormals | aiProcess_JoinIdenticalVertices |
        aiProcess_CalcTangentSpace | aiProcess_ValidateDataStructure);
    if (!scene || !scene->mRootNode)
    {
        std::cerr << "FAIL: " << (imp.GetErrorString() ? imp.GetErrorString() : "no scene") << "\n";
        return 1;
    }
    size_t nodeCount = 0;
    CountNodes(scene->mRootNode, nodeCount);
    std::cout << "File: " << p.string() << "\n";
    std::cout << "Nodes (total traversed): " << nodeCount << "\n";
    std::cout << "Meshes: " << scene->mNumMeshes << "\n";
    std::cout << "Materials: " << scene->mNumMaterials << "\n\n";

    std::unordered_set<std::string> uniqueBoneNames;
    std::unordered_map<std::string, int> boneNameToMaxWeights;
    size_t meshesWithBones = 0;
    for (unsigned mi = 0; mi < scene->mNumMeshes; ++mi)
    {
        const aiMesh* m = scene->mMeshes[mi];
        if (m->mNumBones == 0) continue;
        meshesWithBones++;
        std::cout << "Mesh[" << mi << "] name='" << (m->mName.length ? m->mName.C_Str() : "") << "' bones=" << m->mNumBones << "\n";
        for (unsigned bi = 0; bi < m->mNumBones; ++bi)
        {
            const aiBone* b = m->mBones[bi];
            std::string bn = b->mName.C_Str() ? b->mName.C_Str() : "";
            uniqueBoneNames.insert(bn);
            boneNameToMaxWeights[bn] = std::max(boneNameToMaxWeights[bn], (int)b->mNumWeights);
            // print first few only to keep short
            if (bi < 3 || bi + 1 == m->mNumBones)
            {
                bool nodeFound = FindNodeByName(scene->mRootNode, bn) != nullptr;
                std::cout << "  bone[" << bi << "] name='" << bn << "' weights=" << b->mNumWeights
                          << " offsetMat=" << (b->mOffsetMatrix.IsIdentity() ? "IDENTITY?" : "set")
                          << " nodeFound=" << (nodeFound ? "yes" : "no") << "\n";
            }
            else if (bi == 3)
            {
                std::cout << "  ...\n";
            }
        }
    }
    std::cout << "\nMeshes with bones: " << meshesWithBones << "\n";
    std::cout << "Unique bone names (count): " << uniqueBoneNames.size() << "\n";
    // list all unique bone names sorted-ish not required; print sample
    int printed = 0;
    for (const auto& bn : uniqueBoneNames)
    {
        if (printed++ < 40)
        {
            auto it = boneNameToMaxWeights.find(bn);
            int mw = (it != boneNameToMaxWeights.end()) ? it->second : 0;
            std::cout << "  - " << bn << " (maxWeightsSeen=" << mw << ")\n";
        }
    }
    if (uniqueBoneNames.size() > 40) std::cout << "  ... (" << (uniqueBoneNames.size() - 40) << " more)\n";

    // Check parent chain: for first 5 bones, find path depth
    int shown = 0;
    for (const auto& bn : uniqueBoneNames)
    {
        if (shown++ >= 5) break;
        std::vector<const aiNode*> path;
        if (FindPathTo(scene->mRootNode, bn, path))
        {
            std::cout << "Path for bone '" << bn << "' (depth nodes=" << path.size() << "): ";
            for (size_t i = 0; i < path.size(); ++i)
            {
                const char* nm = (path[i]->mName.length ? path[i]->mName.C_Str() : "(anon)");
                std::cout << nm << (i + 1 < path.size() ? " -> " : "");
            }
            std::cout << "\n";
        }
        else
        {
            std::cout << "Path for bone '" << bn << "': NOT FOUND as aiNode\n";
        }
    }
    return 0;
}