#pragma once

#include <glad/gl.h>

#include <cstddef>
#include <cstdint>
#include <vector>

struct ModelMesh;

class SkinnedMeshGpuData
{
public:
    struct Range
    {
        std::uint32_t offset;
        std::uint32_t count;
    };

    struct Influence
    {
        std::uint32_t paletteIndex;
        float weight;
    };

    SkinnedMeshGpuData() = default;
    explicit SkinnedMeshGpuData(const ModelMesh& mesh);
    ~SkinnedMeshGpuData();

    SkinnedMeshGpuData(const SkinnedMeshGpuData&) = delete;
    SkinnedMeshGpuData& operator=(const SkinnedMeshGpuData&) = delete;

    SkinnedMeshGpuData(SkinnedMeshGpuData&& other) noexcept;
    SkinnedMeshGpuData& operator=(SkinnedMeshGpuData&& other) noexcept;

    bool IsValid() const { return m_RangeSSBO != 0 && m_InfluenceSSBO != 0; }
    GLuint GetRangeSSBO() const { return m_RangeSSBO; }
    GLuint GetInfluenceSSBO() const { return m_InfluenceSSBO; }
    std::size_t GetVertexCount() const { return m_VertexCount; }
    std::size_t GetTotalInfluences() const { return m_TotalInfluences; }
    std::size_t GetPaletteSize() const { return m_PaletteSize; }
    const std::vector<std::uint32_t>& GetPaletteSkeletonIndices() const { return m_PaletteSkeletonIndices; }

    static constexpr GLuint kBindingRanges = 1;
    static constexpr GLuint kBindingInfluences = 2;
    static constexpr GLuint kBindingPalette = 3;

private:
    void Release();

    GLuint m_RangeSSBO = 0;
    GLuint m_InfluenceSSBO = 0;
    std::size_t m_VertexCount = 0;
    std::size_t m_TotalInfluences = 0;
    std::size_t m_PaletteSize = 0;
    std::vector<std::uint32_t> m_PaletteSkeletonIndices;
};
