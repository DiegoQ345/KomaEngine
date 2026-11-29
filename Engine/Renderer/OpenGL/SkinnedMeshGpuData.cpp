#include "SkinnedMeshGpuData.hpp"

#include "Assets/Import/ModelImporter.hpp"
#include "Assets/Skeleton.hpp"
#include "Core/Logger.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace
{
    struct RangeGpu
    {
        std::uint32_t offset;
        std::uint32_t count;
    };

    struct InfluenceGpu
    {
        std::uint32_t paletteIndex;
        float weight;
    };
}

SkinnedMeshGpuData::SkinnedMeshGpuData(const ModelMesh& mesh)
{
    if (!mesh.Mesh)
    {
        return;
    }

    // No skin data
    if (mesh.BoneBindings.empty() || mesh.SkinWeights.empty())
    {
        return;
    }

    const std::size_t vertexCount = mesh.SkinWeights.size();
    if (vertexCount == 0)
    {
        return;
    }

    // Build palette: paletteIndex = index in BoneBindings; paletteSkeletonIndices = BoneBindings[i].skeletonBoneIndex
    m_PaletteSize = mesh.BoneBindings.size();
    m_PaletteSkeletonIndices.clear();
    m_PaletteSkeletonIndices.reserve(m_PaletteSize);
    for (const auto& bb : mesh.BoneBindings)
    {
        m_PaletteSkeletonIndices.push_back(static_cast<std::uint32_t>(bb.skeletonBoneIndex));
    }

    // global skeletonBoneIndex -> local palette index
    std::unordered_map<std::size_t, std::uint32_t> globalToLocal;
    globalToLocal.reserve(m_PaletteSize);
    for (std::uint32_t li = 0; li < static_cast<std::uint32_t>(mesh.BoneBindings.size()); ++li)
    {
        globalToLocal[mesh.BoneBindings[li].skeletonBoneIndex] = li;
    }

    std::vector<RangeGpu> ranges;
    ranges.resize(vertexCount);
    std::vector<InfluenceGpu> influencesFlat;
    influencesFlat.reserve(vertexCount * 4);

    std::size_t totalInf = 0;
    for (std::size_t vi = 0; vi < vertexCount; ++vi)
    {
        const auto& inflList = mesh.SkinWeights[vi];
        const std::uint32_t offset = static_cast<std::uint32_t>(influencesFlat.size());
        if (offset > static_cast<std::uint32_t>(std::numeric_limits<std::uint32_t>::max()))
        {
            Logger::Error("SkinnedMeshGpuData: influence buffer offset overflow");
            Release();
            return;
        }
        std::uint32_t count = 0;
        for (const auto& inf : inflList)
        {
            auto itg = globalToLocal.find(inf.boneIndex);
            if (itg == globalToLocal.end())
            {
                Logger::Warning("SkinnedMeshGpuData: global bone index not found in mesh BoneBindings (skipping influence)");
                continue;
            }
            if (!std::isfinite(inf.weight))
            {
                continue;
            }
            InfluenceGpu g;
            g.paletteIndex = itg->second;
            g.weight = inf.weight;
            influencesFlat.push_back(g);
            count++;
            totalInf++;
        }
        ranges[vi].offset = offset;
        ranges[vi].count = count;
        if (count != static_cast<std::uint32_t>(inflList.size()))
        {
            // Some influences skipped (missing mapping) — but we kept the order of those added
        }
    }
    m_TotalInfluences = totalInf;
    m_VertexCount = vertexCount;

    // Validate ranges
    const std::uint32_t flatSize = static_cast<std::uint32_t>(influencesFlat.size());
    for (std::size_t vi = 0; vi < vertexCount; ++vi)
    {
        if (ranges[vi].offset + ranges[vi].count > flatSize)
        {
            Logger::Error("SkinnedMeshGpuData: invalid range (offset+count > total influences)");
            Release();
            return;
        }
    }
    for (const auto& inf : influencesFlat)
    {
        if (inf.paletteIndex >= m_PaletteSize)
        {
            Logger::Error("SkinnedMeshGpuData: paletteIndex out of range");
            Release();
            return;
        }
    }

    // Create SSBOs
    glGenBuffers(1, &m_RangeSSBO);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_RangeSSBO);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 static_cast<GLsizeiptr>(ranges.size() * sizeof(RangeGpu)),
                 ranges.empty() ? nullptr : ranges.data(),
                 GL_STATIC_DRAW);

    glGenBuffers(1, &m_InfluenceSSBO);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, m_InfluenceSSBO);
    glBufferData(GL_SHADER_STORAGE_BUFFER,
                 static_cast<GLsizeiptr>(influencesFlat.size() * sizeof(InfluenceGpu)),
                 influencesFlat.empty() ? nullptr : influencesFlat.data(),
                 GL_STATIC_DRAW);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, 0);

    if (m_RangeSSBO == 0 || m_InfluenceSSBO == 0)
    {
        Logger::Error("SkinnedMeshGpuData: failed to create SSBOs");
        Release();
    }
}

SkinnedMeshGpuData::~SkinnedMeshGpuData()
{
    Release();
}

SkinnedMeshGpuData::SkinnedMeshGpuData(SkinnedMeshGpuData&& other) noexcept
    : m_RangeSSBO(other.m_RangeSSBO)
    , m_InfluenceSSBO(other.m_InfluenceSSBO)
    , m_VertexCount(other.m_VertexCount)
    , m_TotalInfluences(other.m_TotalInfluences)
    , m_PaletteSize(other.m_PaletteSize)
    , m_PaletteSkeletonIndices(std::move(other.m_PaletteSkeletonIndices))
{
    other.m_RangeSSBO = 0;
    other.m_InfluenceSSBO = 0;
    other.m_VertexCount = 0;
    other.m_TotalInfluences = 0;
    other.m_PaletteSize = 0;
}

SkinnedMeshGpuData& SkinnedMeshGpuData::operator=(SkinnedMeshGpuData&& other) noexcept
{
    if (this != &other)
    {
        Release();
        m_RangeSSBO = other.m_RangeSSBO;
        m_InfluenceSSBO = other.m_InfluenceSSBO;
        m_VertexCount = other.m_VertexCount;
        m_TotalInfluences = other.m_TotalInfluences;
        m_PaletteSize = other.m_PaletteSize;
        m_PaletteSkeletonIndices = std::move(other.m_PaletteSkeletonIndices);
        other.m_RangeSSBO = 0;
        other.m_InfluenceSSBO = 0;
        other.m_VertexCount = 0;
        other.m_TotalInfluences = 0;
        other.m_PaletteSize = 0;
    }
    return *this;
}

void SkinnedMeshGpuData::Release()
{
    if (m_RangeSSBO != 0)
    {
        glDeleteBuffers(1, &m_RangeSSBO);
        m_RangeSSBO = 0;
    }
    if (m_InfluenceSSBO != 0)
    {
        glDeleteBuffers(1, &m_InfluenceSSBO);
        m_InfluenceSSBO = 0;
    }
    m_VertexCount = 0;
    m_TotalInfluences = 0;
    m_PaletteSize = 0;
    m_PaletteSkeletonIndices.clear();
}
