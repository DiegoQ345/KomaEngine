#pragma once

#include "Animation/BoneInspector.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Assets/Skeleton.hpp"

#include <glm/geometric.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace KomaEngine
{

enum class SkinWeightDiagnosticSeverity
{
    Valid,
    Warning,
    Suspicious,
    Invalid,
    RequiresVisualInspection
};

inline const char* ToString(SkinWeightDiagnosticSeverity severity)
{
    switch (severity)
    {
    case SkinWeightDiagnosticSeverity::Valid: return "VALID";
    case SkinWeightDiagnosticSeverity::Warning: return "WARNING";
    case SkinWeightDiagnosticSeverity::Suspicious: return "SUSPICIOUS";
    case SkinWeightDiagnosticSeverity::Invalid: return "INVALID";
    case SkinWeightDiagnosticSeverity::RequiresVisualInspection: return "REQUIRES_VISUAL_INSPECTION";
    default: return "UNKNOWN";
    }
}

struct SkinWeightInfluenceRecord
{
    std::size_t SkeletonBoneIndex = kInvalidModelNodeIndex;
    std::string BoneName;
    float Weight = 0.0f;
    bool WeightFinite = false;
    bool WeightPositive = false;
    bool BoneIndexValid = false;
};

struct SkinWeightVertexDiagnostic
{
    std::size_t MeshIndex = 0;
    std::string MeshName;
    std::size_t VertexIndex = 0;
    std::size_t InfluenceCount = 0; // raw influence entries in SkinWeights
    std::size_t ValidInfluenceCount = 0; // finite, >0, valid bone index
    float WeightSum = 0.0f;
    float AbsDiffFromOne = 0.0f;
    bool HasInvalidData = false;
    bool HasNegativeWeight = false;
    bool HasNonFiniteWeight = false;
    bool HasInvalidBoneIndex = false;
    std::vector<SkinWeightInfluenceRecord> Influences;
};

struct SkinWeightMeshSummary
{
    std::size_t MeshIndex = 0;
    std::string MeshName;
    std::size_t VertexCount = 0;
    std::size_t SkinWeightEntryCount = 0;
    std::size_t VerticesWithInfluences = 0;
    std::size_t VerticesWithoutInfluences = 0;
    std::size_t VerticesWithMoreThan4Influences = 0;
    std::size_t VerticesWithSumBelowTolerance = 0;
    std::size_t VerticesWithSumAboveTolerance = 0;
    std::size_t VerticesWithSumNearZero = 0;
    std::size_t VerticesWithinTolerance = 0;
    std::size_t VerticesWithInvalidData = 0;
    std::size_t MaxInfluencesPerVertex = 0;
};

struct SkinWeightBoneDiagnostic
{
    std::size_t BoneIndex = 0;
    std::string BoneName;
    std::size_t MeshesWithBindings = 0;
    std::size_t MeshesWithRealInfluences = 0;
    std::size_t TotalAffectedVertices = 0;
    std::size_t TotalInfluences = 0;
};

struct SkinWeightSuspiciousCandidate
{
    SkinWeightDiagnosticSeverity Severity = SkinWeightDiagnosticSeverity::RequiresVisualInspection;
    std::size_t MeshIndex = 0;
    std::string MeshName;
    std::size_t VertexIndex = 0;
    std::size_t BoneIndex = 0;
    std::string BoneName;
    float Weight = 0.0f;
    bool HasVertexPosition = false;
    glm::vec3 VertexPosition{0.0f};
    bool HasBoneGlobalPosition = false;
    glm::vec3 BoneGlobalPosition{0.0f};
    float DistanceToBone = 0.0f;
    std::string Reason;
};

struct SkinWeightDiagnosticsReport
{
    std::string ModelName;
    std::size_t MeshCount = 0;
    std::size_t SkinnedMeshCount = 0;
    std::size_t BoneCount = 0;
    std::size_t NodeCount = 0;
    float Tolerance = 1e-3f;

    std::size_t TotalVertices = 0;
    std::size_t TotalVerticesWithInfluences = 0;
    std::size_t TotalVerticesWithoutInfluences = 0;
    std::size_t TotalVerticesMoreThan4 = 0;
    std::size_t TotalVerticesSumBelow = 0;
    std::size_t TotalVerticesSumAbove = 0;
    std::size_t TotalVerticesSumNearZero = 0;
    std::size_t TotalVerticesWithinTolerance = 0;
    std::size_t TotalVerticesWithInvalidData = 0;
    std::size_t TotalInfluenceEntries = 0;

    std::vector<SkinWeightMeshSummary> MeshSummaries;
    std::vector<SkinWeightVertexDiagnostic> VerticesWithMoreThan4Influences;
    std::vector<SkinWeightVertexDiagnostic> VerticesWithSumOutOfTolerance;
    std::vector<SkinWeightVertexDiagnostic> VerticesWithInvalidData;
    std::vector<SkinWeightBoneDiagnostic> BonesWithoutRealInfluences;
    std::vector<SkinWeightBoneDiagnostic> BonesWithBindingsButNoRealInfluences;
    std::vector<SkinWeightBoneDiagnostic> BonesWithNoBindingsAndNoRealInfluences;
    std::vector<SkinWeightBoneDiagnostic> AllBoneDiagnostics;
    std::vector<SkinWeightSuspiciousCandidate> SuspiciousCandidates;

    std::vector<std::string> Limitations;
};

struct SkinWeightDiagnosticNavCase
{
    std::string Type;
    std::size_t MeshIndex = kInvalidModelNodeIndex;
    std::size_t BoneIndex = kInvalidModelNodeIndex;
    std::size_t VertexIndex = kInvalidModelNodeIndex;
    std::string BoneName;
    bool HasVertex = false;
    bool HasBindings = false;
    std::size_t MeshesWithBindings = 0;
    std::string Detail;
};

inline std::vector<SkinWeightDiagnosticNavCase> BuildSkinWeightDiagnosticNavCases(const SkinWeightDiagnosticsReport& diagReport)
{
    std::vector<SkinWeightDiagnosticNavCase> cases;
    for (const auto& v : diagReport.VerticesWithMoreThan4Influences)
    {
        std::size_t boneIdx = kInvalidModelNodeIndex;
        std::string boneName;
        if (!v.Influences.empty()) { boneIdx = v.Influences.front().SkeletonBoneIndex; boneName = v.Influences.front().BoneName; }
        cases.push_back({"MORE_THAN_4", v.MeshIndex, boneIdx, v.VertexIndex, boneName, true, false, 0,
            "mesh=" + std::to_string(v.MeshIndex) + " vtx=" + std::to_string(v.VertexIndex) + " n=" + std::to_string(v.InfluenceCount)});
    }
    for (const auto& v : diagReport.VerticesWithSumOutOfTolerance)
    {
        std::size_t boneIdx = kInvalidModelNodeIndex;
        std::string boneName;
        if (!v.Influences.empty()) { boneIdx = v.Influences.front().SkeletonBoneIndex; boneName = v.Influences.front().BoneName; }
        cases.push_back({"SUM_OUT_OF_TOLERANCE", v.MeshIndex, boneIdx, v.VertexIndex, boneName, true, false, 0,
            "mesh=" + std::to_string(v.MeshIndex) + " vtx=" + std::to_string(v.VertexIndex) + " sum=" + std::to_string(v.WeightSum)});
    }
    for (const auto& v : diagReport.VerticesWithInvalidData)
    {
        std::size_t boneIdx = kInvalidModelNodeIndex;
        std::string boneName;
        for (const auto& inf : v.Influences) { if (inf.BoneIndexValid) { boneIdx = inf.SkeletonBoneIndex; boneName = inf.BoneName; break; } }
        cases.push_back({"INVALID_DATA", v.MeshIndex, boneIdx, v.VertexIndex, boneName, true, false, 0,
            "mesh=" + std::to_string(v.MeshIndex) + " vtx=" + std::to_string(v.VertexIndex)});
    }
    for (const auto& b : diagReport.BonesWithoutRealInfluences)
    {
        const bool hasBindings = b.MeshesWithBindings > 0;
        cases.push_back({hasBindings ? "BONE_BINDING_NO_REAL_INFLUENCE" : "BONE_NO_REAL_INFLUENCE",
            kInvalidModelNodeIndex, b.BoneIndex, kInvalidModelNodeIndex, b.BoneName, false, hasBindings, b.MeshesWithBindings,
            "bone='" + b.BoneName + "' idx=" + std::to_string(b.BoneIndex) + " bindings=" + std::to_string(b.MeshesWithBindings)});
    }
    for (const auto& c : diagReport.SuspiciousCandidates)
    {
        cases.push_back({"SUSPICIOUS", c.MeshIndex, c.BoneIndex, c.VertexIndex, c.BoneName, true, false, 0,
            "mesh=" + std::to_string(c.MeshIndex) + " bone=" + c.BoneName + " vtx=" + std::to_string(c.VertexIndex)});
    }
    return cases;
}

class SkinWeightDiagnostics
{
public:
    explicit SkinWeightDiagnostics(float tolerance = 1e-3f)
        : m_Tolerance(tolerance)
    {
    }

    SkinWeightDiagnosticsReport Analyze(const Model& model) const
    {
        SkinWeightDiagnosticsReport report;
        report.ModelName = model.Name;
        report.MeshCount = model.Meshes.size();
        report.BoneCount = model.SkeletonData ? model.SkeletonData->bones.size() : 0;
        report.NodeCount = model.NodeTable.size();
        report.Tolerance = m_Tolerance;
        report.Limitations = {
            "Diagnosis is read-only; no SkinWeights, Skeleton, BoneBinding, or mesh data was modified.",
            "Influence validity for A/B/D uses finite weight > 0 and valid skeleton bone index, consistent with existing Skin Weight queries; invalid data is reported separately.",
            "Weight sum checks use configured tolerance (default 1e-3) on raw influence weights; no normalization is applied.",
            "Section D uses a conservative spatial heuristic: vertex local position vs bone global bind position from NodeTable/Skeleton bind transforms. It does not prove anatomical correctness and may flag normal cross-region deformation. All D candidates are REQUIRES_VISUAL_INSPECTION unless invalid data is involved.",
            "Vertex positions are in mesh local space as stored by Mesh::GetPositions(); no world/animation deformation is applied."
        };

        BoneInspector inspector;
        const BoneInspectorResult inspected = inspector.Inspect(model);
        (void)inspected;

        std::unordered_map<std::size_t, glm::vec3> boneGlobalPositions;
        std::unordered_map<std::size_t, bool> boneHasGlobalPosition;
        if (model.SkeletonData)
        {
            for (std::size_t bi = 0; bi < model.SkeletonData->bones.size(); ++bi)
            {
                if (bi < inspected.Bones.size())
                {
                    const BoneInspectorBoneInfo& info = inspected.Bones[bi];
                    if (info.HasValidNodeIndex && info.HasFiniteTransform)
                    {
                        boneGlobalPositions[bi] = glm::vec3(info.GlobalTransform[3]);
                        boneHasGlobalPosition[bi] = true;
                    }
                    else
                    {
                        boneHasGlobalPosition[bi] = false;
                    }
                }
                else
                {
                    boneHasGlobalPosition[bi] = false;
                }
            }
        }

        // Compute mesh node global transforms (model space) for spatial heuristics.
        std::vector<glm::mat4> meshNodeGlobals(model.Meshes.size(), glm::mat4(1.0f));
        std::vector<bool> meshNodeGlobalValid(model.Meshes.size(), false);
        {
            std::function<void(const ModelNode&, const glm::mat4&)> walk = [&](const ModelNode& node, const glm::mat4& parent) {
                glm::mat4 g = parent * node.LocalTransform;
                for (std::size_t mi : node.MeshIndices)
                {
                    if (mi < meshNodeGlobals.size() && !meshNodeGlobalValid[mi])
                    {
                        meshNodeGlobals[mi] = g;
                        meshNodeGlobalValid[mi] = true;
                    }
                }
                for (const auto& child : node.Children) walk(child, g);
            };
            walk(model.RootNode, glm::mat4(1.0f));
        }

        // Per-mesh analysis
        report.MeshSummaries.reserve(model.Meshes.size());
        for (std::size_t mi = 0; mi < model.Meshes.size(); ++mi)
        {
            const ModelMesh& mesh = model.Meshes[mi];
            const bool skinned = !mesh.SkinWeights.empty() || !mesh.BoneBindings.empty();
            if (skinned) ++report.SkinnedMeshCount;

            SkinWeightMeshSummary ms;
            ms.MeshIndex = mi;
            ms.MeshName = ResolveMeshName(model, mi);
            ms.VertexCount = GetMeshVertexCount(mesh);
            ms.SkinWeightEntryCount = mesh.SkinWeights.size();
            report.TotalVertices += ms.VertexCount;

            std::vector<glm::vec3> positions;
            bool hasPositions = false;
            if (mesh.Mesh)
            {
                positions = mesh.Mesh->GetPositions();
                hasPositions = !positions.empty();
            }

            const std::size_t count = std::min(ms.VertexCount, mesh.SkinWeights.size());
            for (std::size_t vi = 0; vi < ms.VertexCount; ++vi)
            {
                SkinWeightVertexDiagnostic vd;
                vd.MeshIndex = mi;
                vd.MeshName = ms.MeshName;
                vd.VertexIndex = vi;

                if (vi < count)
                {
                    const auto& influences = mesh.SkinWeights[vi];
                    vd.InfluenceCount = influences.size();
                    ms.MaxInfluencesPerVertex = std::max(ms.MaxInfluencesPerVertex, vd.InfluenceCount);

                    float sum = 0.0f;
                    std::size_t validCount = 0;
                    for (const SkinVertexInfluence& inf : influences)
                    {
                        SkinWeightInfluenceRecord rec;
                        rec.SkeletonBoneIndex = inf.boneIndex;
                        rec.Weight = inf.weight;
                        rec.WeightFinite = std::isfinite(inf.weight);
                        rec.WeightPositive = inf.weight > 0.0f;
                        rec.BoneIndexValid = model.SkeletonData && inf.boneIndex < model.SkeletonData->bones.size();
                        if (rec.BoneIndexValid)
                            rec.BoneName = model.SkeletonData->bones[inf.boneIndex].name;
                        else
                            rec.BoneName = "<invalid>";

                        if (!rec.WeightFinite)
                        {
                            vd.HasInvalidData = true;
                            vd.HasNonFiniteWeight = true;
                        }
                        if (rec.WeightFinite && inf.weight < 0.0f)
                        {
                            vd.HasInvalidData = true;
                            vd.HasNegativeWeight = true;
                        }
                        if (!rec.BoneIndexValid)
                        {
                            vd.HasInvalidData = true;
                            vd.HasInvalidBoneIndex = true;
                        }
                        if (rec.WeightFinite && rec.WeightPositive && rec.BoneIndexValid)
                        {
                            sum += inf.weight;
                            ++validCount;
                        }
                        vd.Influences.push_back(rec);
                    }
                    vd.WeightSum = sum;
                    vd.ValidInfluenceCount = validCount;
                    vd.AbsDiffFromOne = std::fabs(sum - 1.0f);

                    if (validCount > 0)
                    {
                        ++ms.VerticesWithInfluences;
                        ++report.TotalVerticesWithInfluences;
                        report.TotalInfluenceEntries += validCount;
                    }
                    else
                    {
                        ++ms.VerticesWithoutInfluences;
                        ++report.TotalVerticesWithoutInfluences;
                    }

                    if (vd.InfluenceCount > 4)
                    {
                        ++ms.VerticesWithMoreThan4Influences;
                        ++report.TotalVerticesMoreThan4;
                        report.VerticesWithMoreThan4Influences.push_back(vd);
                    }

                    if (vd.HasInvalidData)
                    {
                        ++ms.VerticesWithInvalidData;
                        ++report.TotalVerticesWithInvalidData;
                        report.VerticesWithInvalidData.push_back(vd);
                    }

                    // Sum classification: only for vertices with valid influences, or also report no-influence separately.
                    if (validCount == 0)
                    {
                        // no valid influences - counted as without influences; if raw influences exist they may be invalid.
                        // sum near zero is expected; do not classify as sum-out-of-tolerance unless needed. Report in invalid/no-influence context.
                    }
                    else if (std::fabs(sum) <= m_Tolerance)
                    {
                        ++ms.VerticesWithSumNearZero;
                        ++report.TotalVerticesSumNearZero;
                        report.VerticesWithSumOutOfTolerance.push_back(vd);
                    }
                    else if (sum < 1.0f - m_Tolerance)
                    {
                        ++ms.VerticesWithSumBelowTolerance;
                        ++report.TotalVerticesSumBelow;
                        report.VerticesWithSumOutOfTolerance.push_back(vd);
                    }
                    else if (sum > 1.0f + m_Tolerance)
                    {
                        ++ms.VerticesWithSumAboveTolerance;
                        ++report.TotalVerticesSumAbove;
                        report.VerticesWithSumOutOfTolerance.push_back(vd);
                    }
                    else
                    {
                        ++ms.VerticesWithinTolerance;
                        ++report.TotalVerticesWithinTolerance;
                    }

                    // Section D candidates
                    CollectSuspiciousCandidates(model, mi, ms.MeshName, vi, vd, positions, hasPositions,
                        meshNodeGlobals[mi], meshNodeGlobalValid[mi],
                        boneGlobalPositions, boneHasGlobalPosition, report.SuspiciousCandidates);
                }
                else
                {
                    // vertex outside SkinWeights range
                    vd.InfluenceCount = 0;
                    vd.ValidInfluenceCount = 0;
                    vd.WeightSum = 0.0f;
                    vd.AbsDiffFromOne = 1.0f;
                    ++ms.VerticesWithoutInfluences;
                    ++report.TotalVerticesWithoutInfluences;
                }
            }

            report.MeshSummaries.push_back(std::move(ms));
        }

        // Per-bone analysis
        if (model.SkeletonData)
        {
            report.AllBoneDiagnostics.resize(model.SkeletonData->bones.size());
            for (std::size_t bi = 0; bi < model.SkeletonData->bones.size(); ++bi)
            {
                SkinWeightBoneDiagnostic bd;
                bd.BoneIndex = bi;
                bd.BoneName = model.SkeletonData->bones[bi].name;

                std::size_t affectedVertices = 0;
                std::size_t totalInfluences = 0;
                for (std::size_t mi = 0; mi < model.Meshes.size(); ++mi)
                {
                    const ModelMesh& mesh = model.Meshes[mi];
                    bool hasBinding = false;
                    for (const BoneBinding& b : mesh.BoneBindings)
                    {
                        if (b.skeletonBoneIndex == bi) { hasBinding = true; break; }
                    }
                    if (hasBinding) ++bd.MeshesWithBindings;

                    // count real influences
                    std::size_t meshInfluences = 0;
                    const std::size_t vcount = std::min(GetMeshVertexCount(mesh), mesh.SkinWeights.size());
                    for (std::size_t vi = 0; vi < vcount; ++vi)
                    {
                        bool vertexAffected = false;
                        for (const SkinVertexInfluence& inf : mesh.SkinWeights[vi])
                        {
                            if (inf.boneIndex != bi) continue;
                            if (!std::isfinite(inf.weight) || inf.weight <= 0.0f) continue;
                            if (inf.boneIndex >= model.SkeletonData->bones.size()) continue;
                            ++meshInfluences;
                            ++totalInfluences;
                            vertexAffected = true;
                        }
                        if (vertexAffected) ++affectedVertices;
                    }
                    if (meshInfluences > 0) ++bd.MeshesWithRealInfluences;
                }
                bd.TotalAffectedVertices = affectedVertices;
                bd.TotalInfluences = totalInfluences;
                report.AllBoneDiagnostics[bi] = bd;

                if (bd.TotalInfluences == 0)
                {
                    report.BonesWithoutRealInfluences.push_back(bd);
                    if (bd.MeshesWithBindings > 0)
                        report.BonesWithBindingsButNoRealInfluences.push_back(bd);
                    else
                        report.BonesWithNoBindingsAndNoRealInfluences.push_back(bd);
                }
            }
        }

        return report;
    }

    bool WriteReport(const SkinWeightDiagnosticsReport& report, const std::filesystem::path& path) const
    {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        std::ofstream out(path, std::ios::out | std::ios::trunc);
        if (!out.is_open()) return false;
        out << BuildReportText(report);
        return out.good();
    }

    std::string BuildReportText(const SkinWeightDiagnosticsReport& report) const
    {
        std::ostringstream oss;
        oss << "KomaEngine Skin Weight Diagnostics Report\n";
        oss << "=========================================\n\n";
        oss << "Model: " << report.ModelName << "\n";
        oss << "Meshes: " << report.MeshCount << "\n";
        oss << "Skinned meshes: " << report.SkinnedMeshCount << "\n";
        oss << "Bones: " << report.BoneCount << "\n";
        oss << "Nodes: " << report.NodeCount << "\n";
        oss << "Tolerance: " << std::scientific << report.Tolerance << std::fixed << " (" << report.Tolerance << ")\n\n";

        oss << "Classification rules\n";
        oss << "--------------------\n";
        oss << "VALID: within expected criteria (e.g. sum within tolerance, <=4 influences, valid data).\n";
        oss << "WARNING: deserves review (e.g. >4 influences, sum outside tolerance but finite/valid).\n";
        oss << "SUSPICIOUS: possible anomaly requiring inspection (used conservatively).\n";
        oss << "INVALID: invalid numeric data or invalid references (negative, NaN/inf weight, invalid bone index).\n";
        oss << "REQUIRES_VISUAL_INSPECTION: cannot be determined by numeric analysis alone (section D candidates).\n\n";

        oss << "1. Global summary\n";
        oss << "-----------------\n";
        oss << "Total vertices: " << report.TotalVertices << "\n";
        oss << "Vertices with influences: " << report.TotalVerticesWithInfluences << "\n";
        oss << "Vertices without influences: " << report.TotalVerticesWithoutInfluences << "\n";
        oss << "Vertices with >4 influences: " << report.TotalVerticesMoreThan4 << "\n";
        oss << "Vertices with sum below tolerance: " << report.TotalVerticesSumBelow << "\n";
        oss << "Vertices with sum above tolerance: " << report.TotalVerticesSumAbove << "\n";
        oss << "Vertices with sum near zero: " << report.TotalVerticesSumNearZero << "\n";
        oss << "Vertices within tolerance: " << report.TotalVerticesWithinTolerance << "\n";
        oss << "Vertices with invalid data: " << report.TotalVerticesWithInvalidData << "\n";
        oss << "Total valid influence entries: " << report.TotalInfluenceEntries << "\n";
        oss << "Bones without real influences: " << report.BonesWithoutRealInfluences.size() << "\n";
        oss << "Bones with bindings but no real influences: " << report.BonesWithBindingsButNoRealInfluences.size() << "\n";
        oss << "Suspicious/visual-inspection candidates (section D): " << report.SuspiciousCandidates.size() << "\n\n";

        oss << "2. Per-mesh statistics\n";
        oss << "----------------------\n";
        for (const auto& ms : report.MeshSummaries)
        {
            oss << "Mesh " << ms.MeshIndex << " '" << ms.MeshName << "'"
                << " vertices=" << ms.VertexCount
                << " skinEntries=" << ms.SkinWeightEntryCount
                << " withInfluences=" << ms.VerticesWithInfluences
                << " withoutInfluences=" << ms.VerticesWithoutInfluences
                << " >4=" << ms.VerticesWithMoreThan4Influences
                << " sumBelow=" << ms.VerticesWithSumBelowTolerance
                << " sumAbove=" << ms.VerticesWithSumAboveTolerance
                << " sumNearZero=" << ms.VerticesWithSumNearZero
                << " withinTol=" << ms.VerticesWithinTolerance
                << " invalid=" << ms.VerticesWithInvalidData
                << " maxInfluences=" << ms.MaxInfluencesPerVertex
                << "\n";
        }
        oss << "\n";

        oss << "3. Vertices with more than 4 influences\n";
        oss << "---------------------------------------\n";
        if (report.VerticesWithMoreThan4Influences.empty()) oss << "None.\n";
        for (const auto& vd : report.VerticesWithMoreThan4Influences)
        {
            oss << "[WARNING] mesh=" << vd.MeshIndex << " '" << vd.MeshName << "' vertex=" << vd.VertexIndex
                << " influenceCount=" << vd.InfluenceCount << " validInfluenceCount=" << vd.ValidInfluenceCount
                << " weightSum=" << FormatFloat(vd.WeightSum) << "\n";
            WriteInfluences(oss, vd);
        }
        oss << "\n";

        oss << "4. Vertices with weight sum outside tolerance / invalid sums\n";
        oss << "-----------------------------------------------------------\n";
        if (report.VerticesWithSumOutOfTolerance.empty()) oss << "None.\n";
        for (const auto& vd : report.VerticesWithSumOutOfTolerance)
        {
            const char* sev = "WARNING";
            if (vd.HasInvalidData) sev = "INVALID";
            else if (std::fabs(vd.WeightSum) <= report.Tolerance) sev = "WARNING";
            oss << "[" << sev << "] mesh=" << vd.MeshIndex << " '" << vd.MeshName << "' vertex=" << vd.VertexIndex
                << " sum=" << FormatFloat(vd.WeightSum)
                << " diffFrom1=" << FormatFloat(vd.WeightSum - 1.0f)
                << " absDiff=" << FormatFloat(vd.AbsDiffFromOne)
                << " influences=" << vd.InfluenceCount
                << " validInfluences=" << vd.ValidInfluenceCount
                << " invalidData=" << (vd.HasInvalidData ? "yes" : "no")
                << "\n";
            WriteInfluences(oss, vd);
        }
        oss << "\n";

        oss << "5. Vertices with invalid data\n";
        oss << "-----------------------------\n";
        if (report.VerticesWithInvalidData.empty()) oss << "None.\n";
        for (const auto& vd : report.VerticesWithInvalidData)
        {
            oss << "[INVALID] mesh=" << vd.MeshIndex << " '" << vd.MeshName << "' vertex=" << vd.VertexIndex
                << " influences=" << vd.InfluenceCount
                << " negative=" << (vd.HasNegativeWeight ? "yes" : "no")
                << " nonFinite=" << (vd.HasNonFiniteWeight ? "yes" : "no")
                << " invalidBoneIndex=" << (vd.HasInvalidBoneIndex ? "yes" : "no")
                << " sum(valid)=" << FormatFloat(vd.WeightSum)
                << "\n";
            WriteInfluences(oss, vd);
        }
        oss << "\n";

        oss << "6. Bones without real influences\n";
        oss << "--------------------------------\n";
        if (report.BonesWithoutRealInfluences.empty()) oss << "None.\n";
        for (const auto& bd : report.BonesWithoutRealInfluences)
        {
            oss << "[WARNING] boneIndex=" << bd.BoneIndex << " name='" << bd.BoneName << "'"
                << " meshesWithBindings=" << bd.MeshesWithBindings
                << " meshesWithRealInfluences=" << bd.MeshesWithRealInfluences
                << " totalAffectedVertices=" << bd.TotalAffectedVertices
                << " totalInfluences=" << bd.TotalInfluences
                << "\n";
        }
        oss << "\n";

        oss << "7. Bones with bindings but no real influences\n";
        oss << "---------------------------------------------\n";
        if (report.BonesWithBindingsButNoRealInfluences.empty()) oss << "None.\n";
        for (const auto& bd : report.BonesWithBindingsButNoRealInfluences)
        {
            oss << "[WARNING] boneIndex=" << bd.BoneIndex << " name='" << bd.BoneName << "'"
                << " meshesWithBindings=" << bd.MeshesWithBindings
                << " meshesWithRealInfluences=" << bd.MeshesWithRealInfluences
                << " totalAffectedVertices=" << bd.TotalAffectedVertices
                << " totalInfluences=" << bd.TotalInfluences
                << "\n";
        }
        oss << "\n";

        oss << "8. Suspicious / requires visual inspection candidates\n";
        oss << "-----------------------------------------------------\n";
        if (report.SuspiciousCandidates.empty()) oss << "None.\n";
        for (const auto& c : report.SuspiciousCandidates)
        {
            oss << "[" << ToString(c.Severity) << "] mesh=" << c.MeshIndex << " '" << c.MeshName << "'"
                << " vertex=" << c.VertexIndex
                << " boneIndex=" << c.BoneIndex << " bone='" << c.BoneName << "'"
                << " weight=" << FormatFloat(c.Weight);
            if (c.HasVertexPosition)
                oss << " vertexPos=(" << FormatFloat(c.VertexPosition.x) << "," << FormatFloat(c.VertexPosition.y) << "," << FormatFloat(c.VertexPosition.z) << ")";
            if (c.HasBoneGlobalPosition)
                oss << " boneGlobalPos=(" << FormatFloat(c.BoneGlobalPosition.x) << "," << FormatFloat(c.BoneGlobalPosition.y) << "," << FormatFloat(c.BoneGlobalPosition.z) << ")";
            if (c.HasVertexPosition && c.HasBoneGlobalPosition)
                oss << " distance=" << FormatFloat(c.DistanceToBone);
            oss << " reason=\"" << c.Reason << "\"\n";
        }
        oss << "\n";

        oss << "9. Limitations\n";
        oss << "--------------\n";
        for (const auto& l : report.Limitations)
            oss << "- " << l << "\n";
        oss << "\n";
        oss << "End of report\n";
        return oss.str();
    }

private:
    float m_Tolerance = 1e-3f;

    static std::string FormatFloat(float v)
    {
        std::ostringstream oss;
        oss << std::setprecision(8) << std::defaultfloat << v;
        return oss.str();
    }

    static std::size_t GetMeshVertexCount(const ModelMesh& mesh)
    {
        if (!mesh.SkinWeights.empty()) return mesh.SkinWeights.size();
        if (mesh.Mesh) return mesh.Mesh->GetPositions().size();
        return 0;
    }

    static std::string ResolveMeshName(const Model& model, std::size_t meshIndex)
    {
        // ModelMesh has no name; use node names referencing it if possible, else generic.
        for (const auto& nodePtr : model.NodeTable)
        {
            if (!nodePtr) continue;
            for (std::size_t mi : nodePtr->MeshIndices)
            {
                if (mi == meshIndex) return nodePtr->Name;
            }
        }
        return "mesh_" + std::to_string(meshIndex);
    }

    static void WriteInfluences(std::ostringstream& oss, const SkinWeightVertexDiagnostic& vd)
    {
        for (const auto& inf : vd.Influences)
        {
            oss << "  - boneIndex=" << inf.SkeletonBoneIndex
                << " bone='" << inf.BoneName << "'"
                << " weight=" << FormatFloat(inf.Weight)
                << " finite=" << (inf.WeightFinite ? "yes" : "no")
                << " positive=" << (inf.WeightPositive ? "yes" : "no")
                << " boneIndexValid=" << (inf.BoneIndexValid ? "yes" : "no")
                << "\n";
        }
    }

    static bool HasKeyword(const std::string& name, const std::vector<std::string>& keywords)
    {
        std::string lower = name;
        std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        for (const auto& k : keywords)
        {
            if (lower.find(k) != std::string::npos) return true;
        }
        return false;
    }

    void CollectSuspiciousCandidates(
        const Model& model,
        std::size_t meshIndex,
        const std::string& meshName,
        std::size_t vertexIndex,
        const SkinWeightVertexDiagnostic& vd,
        const std::vector<glm::vec3>& positions,
        bool hasPositions,
        const glm::mat4& meshNodeGlobal,
        bool meshNodeGlobalValid,
        const std::unordered_map<std::size_t, glm::vec3>& boneGlobalPositions,
        const std::unordered_map<std::size_t, bool>& boneHasGlobalPosition,
        std::vector<SkinWeightSuspiciousCandidate>& out) const
    {
        if (!model.SkeletonData) return;
        if (vd.ValidInfluenceCount == 0) return;

        glm::vec3 vpos{0.0f};
        bool vposOk = hasPositions && vertexIndex < positions.size();
        if (vposOk)
        {
            vpos = positions[vertexIndex];
            if (meshNodeGlobalValid)
                vpos = glm::vec3(meshNodeGlobal * glm::vec4(vpos, 1.0f));
        }

        // Model-scale reference from bone global bind positions.
        float maxBoneDist = 0.0f;
        glm::vec3 centroid{0.0f};
        std::size_t centroidCount = 0;
        for (const auto& kv : boneGlobalPositions)
        {
            centroid += kv.second;
            ++centroidCount;
        }
        if (centroidCount > 0) centroid /= static_cast<float>(centroidCount);
        for (const auto& kv : boneGlobalPositions)
        {
            maxBoneDist = std::max(maxBoneDist, glm::distance(centroid, kv.second));
        }
        if (maxBoneDist <= 1e-6f) maxBoneDist = 1.0f;

        for (const auto& inf : vd.Influences)
        {
            if (!inf.WeightFinite || !inf.WeightPositive || !inf.BoneIndexValid) continue;

            bool bonePosOk = false;
            glm::vec3 bpos{0.0f};
            auto itPos = boneGlobalPositions.find(inf.SkeletonBoneIndex);
            auto itHas = boneHasGlobalPosition.find(inf.SkeletonBoneIndex);
            if (itPos != boneGlobalPositions.end() && itHas != boneHasGlobalPosition.end() && itHas->second)
            {
                bpos = itPos->second;
                bonePosOk = true;
            }

            bool flagged = false;
            std::string reason;

            // Conservative heuristic 1: very large distance in model space (bind pose).
            if (vposOk && bonePosOk)
            {
                float dist = glm::distance(vpos, bpos);
                if (dist > maxBoneDist * 1.25f && inf.Weight >= 0.10f)
                {
                    flagged = true;
                    reason = "Large model-space distance between vertex (mesh node global transform applied) and bone global bind position (dist=" +
                             FormatFloat(dist) + ", skeletonExtentRef=" + FormatFloat(maxBoneDist) +
                             "). May be normal deformation/bind-space difference/cross-region influence; requires visual inspection.";
                }

                // Conservative heuristic 2: opposite-side lateral limb with meaningful weight.
                if (!flagged)
                {
                    const bool leftBone = HasKeyword(inf.BoneName, {"left","_l",".l"," l"});
                    const bool rightBone = HasKeyword(inf.BoneName, {"right","_r",".r"," r"});
                    const bool limbBone = HasKeyword(inf.BoneName, {"hand","arm","finger","thumb","clavicle","shoulder","leg","thigh","calf","foot","toe"});
                    if (limbBone && (leftBone ^ rightBone) && inf.Weight >= 0.15f)
                    {
                        float boneSide = bpos.x - centroid.x;
                        float vertSide = vpos.x - centroid.x;
                        if (std::fabs(boneSide) > maxBoneDist * 0.10f && std::fabs(vertSide) > maxBoneDist * 0.10f && (boneSide * vertSide < 0.0f))
                        {
                            float sideDist = std::fabs(vertSide - boneSide);
                            if (sideDist > maxBoneDist * 0.35f)
                            {
                                flagged = true;
                                reason = "Lateral limb bone influences a vertex on the opposite side in model-space bind heuristic (sideDist=" +
                                         FormatFloat(sideDist) + "). May be normal or unexpected; requires visual inspection.";
                            }
                        }
                    }
                }
            }

            if (!flagged) continue;

            SkinWeightSuspiciousCandidate c;
            c.Severity = SkinWeightDiagnosticSeverity::RequiresVisualInspection;
            c.MeshIndex = meshIndex;
            c.MeshName = meshName;
            c.VertexIndex = vertexIndex;
            c.BoneIndex = inf.SkeletonBoneIndex;
            c.BoneName = inf.BoneName;
            c.Weight = inf.Weight;
            c.HasVertexPosition = vposOk;
            c.VertexPosition = vpos;
            c.HasBoneGlobalPosition = bonePosOk;
            c.BoneGlobalPosition = bpos;
            c.DistanceToBone = (vposOk && bonePosOk) ? glm::distance(vpos, bpos) : 0.0f;
            c.Reason = reason;
            out.push_back(std::move(c));
        }
    }
};

} // namespace KomaEngine
