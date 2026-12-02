#pragma once

#include "Animation/BoneInspector.hpp"
#include "Assets/Import/ModelImporter.hpp"

#include <glm/glm.hpp>
#include <glm/geometric.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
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

enum class RigAxis
{
    Unknown = 0,
    PositiveX,
    NegativeX,
    PositiveY,
    NegativeY,
    PositiveZ,
    NegativeZ
};

inline const char* ToString(RigAxis axis)
{
    switch (axis)
    {
    case RigAxis::PositiveX: return "+X";
    case RigAxis::NegativeX: return "-X";
    case RigAxis::PositiveY: return "+Y";
    case RigAxis::NegativeY: return "-Y";
    case RigAxis::PositiveZ: return "+Z";
    case RigAxis::NegativeZ: return "-Z";
    default: return "Unknown";
    }
}

enum class RigConfidence
{
    Unknown = 0,
    Low,
    Medium,
    High
};

inline const char* ToString(RigConfidence c)
{
    switch (c)
    {
    case RigConfidence::Low: return "Low";
    case RigConfidence::Medium: return "Medium";
    case RigConfidence::High: return "High";
    default: return "Unknown";
    }
}

enum class RigUnitsGuess
{
    Unknown = 0,
    Meters,
    Centimeters,
    Millimeters,
    Inches,
    Custom
};

inline const char* ToString(RigUnitsGuess u)
{
    switch (u)
    {
    case RigUnitsGuess::Meters: return "Meters";
    case RigUnitsGuess::Centimeters: return "Centimeters";
    case RigUnitsGuess::Millimeters: return "Millimeters";
    case RigUnitsGuess::Inches: return "Inches";
    case RigUnitsGuess::Custom: return "Custom";
    default: return "Unknown";
    }
}

enum class RigHandedness
{
    Unknown = 0,
    LeftHanded,
    RightHanded,
    Ambiguous
};

inline const char* ToString(RigHandedness h)
{
    switch (h)
    {
    case RigHandedness::LeftHanded: return "LeftHanded";
    case RigHandedness::RightHanded: return "RightHanded";
    case RigHandedness::Ambiguous: return "Ambiguous";
    default: return "Unknown";
    }
}

struct RigAxisEvidence
{
    std::string Sample;
    std::string Detail;
};

struct RigAxisInference
{
    RigAxis Axis = RigAxis::Unknown;
    RigConfidence Confidence = RigConfidence::Unknown;
    std::vector<RigAxisEvidence> Evidence;
    // Per-axis accumulated absolute dot scores (X,Y,Z)
    glm::vec3 AxisScores{0.0f};
    std::size_t SampleCount = 0;
};

struct RigUnitsInference
{
    RigUnitsGuess Guess = RigUnitsGuess::Unknown;
    RigConfidence Confidence = RigConfidence::Unknown;
    std::vector<RigAxisEvidence> Evidence;
    float MedianBoneLength = 0.0f;
    float AverageBoneLength = 0.0f;
    float MinBoneLength = 0.0f;
    float MaxBoneLength = 0.0f;
    float BoundingBoxDiagonal = 0.0f;
    glm::vec3 BoundingBoxMin{0.0f};
    glm::vec3 BoundingBoxMax{0.0f};
    std::size_t SampleCount = 0;
};

struct RigHandednessInference
{
    RigHandedness Value = RigHandedness::Unknown;
    RigConfidence Confidence = RigConfidence::Unknown;
    std::vector<RigAxisEvidence> Evidence;
};

struct RigHierarchySummary
{
    std::size_t BoneCount = 0;
    std::size_t NodeCount = 0;
    std::size_t RootBoneCount = 0;
    std::vector<std::string> RootBoneNames;
    std::size_t MaxDepth = 0;
    std::size_t LeafBoneCount = 0;
    std::size_t IntermediateBoneCount = 0;
    std::vector<std::string> RepresentativeChains; // human-readable chain descriptions
    std::vector<RigAxisEvidence> Evidence;
};

struct RigConventions
{
    std::string ModelName;
    std::string SourcePath;
    bool HasSkeleton = false;

    RigAxisInference Up;
    RigAxisInference Forward;
    RigAxisInference Right;
    RigUnitsInference Units;
    RigHandednessInference Handedness;
    RigHierarchySummary Hierarchy;

    std::vector<std::string> Ambiguities;
    std::vector<std::string> Warnings;
    std::vector<std::string> Limitations;
};

class RigConventionAnalyzer
{
public:
    RigConventions Analyze(const Model& model, const std::string& sourcePath = {}) const
    {
        RigConventions rc;
        rc.ModelName = model.Name;
        rc.SourcePath = sourcePath;

        BoneInspector inspector;
        const BoneInspectorResult inspected = inspector.Inspect(model);

        rc.HasSkeleton = inspected.HasSkeleton;
        rc.Hierarchy.BoneCount = inspected.BoneCount;
        rc.Hierarchy.NodeCount = inspected.NodeCount;

        rc.Limitations.push_back("Analysis is read-only and based on bind/rest pose data available in Model/Skeleton/NodeTable.");
        rc.Limitations.push_back("Axis inference uses bone-direction heuristics; it may be ambiguous for non-humanoid, unusual, or sparse rigs.");
        rc.Limitations.push_back("Handedness is not reliably derivable from skeleton bind directions alone; reported conservatively.");
        rc.Limitations.push_back("Units are a heuristic guess from bone lengths/bounds; exact source units may differ.");

        if (!model.SkeletonData || !inspected.HasSkeleton)
        {
            rc.Warnings.push_back("Model has no skeleton; conventions cannot be inferred.");
            rc.Up.Evidence.push_back(RigAxisEvidence{"skeleton", "No skeleton present"});
            rc.Forward.Evidence.push_back(RigAxisEvidence{"skeleton", "No skeleton present"});
            rc.Right.Evidence.push_back(RigAxisEvidence{"skeleton", "No skeleton present"});
            rc.Units.Evidence.push_back(RigAxisEvidence{"skeleton", "No skeleton present"});
            rc.Handedness = {RigHandedness::Unknown, RigConfidence::Unknown, {{"skeleton", "No skeleton present"}}};
            return rc;
        }

        AnalyzeHierarchy(model, inspected, rc);
        AnalyzeAxesAndUnits(model, inspected, rc);
        AnalyzeHandedness(rc);

        return rc;
    }

    std::string BuildReportText(const RigConventions& rc) const
    {
        std::ostringstream oss;
        oss << "KomaEngine Rig Conventions Report\n";
        oss << "================================\n\n";
        oss << "Model: " << rc.ModelName << "\n";
        oss << "Source: " << rc.SourcePath << "\n";
        oss << "HasSkeleton: " << (rc.HasSkeleton ? "yes" : "no") << "\n\n";

        oss << "1. Detected conventions\n";
        oss << "-----------------------\n";
        oss << "Up: " << ToString(rc.Up.Axis) << " (confidence=" << ToString(rc.Up.Confidence)
            << ", samples=" << rc.Up.SampleCount << ", scores[X,Y,Z]=["
            << F(rc.Up.AxisScores.x) << ", " << F(rc.Up.AxisScores.y) << ", " << F(rc.Up.AxisScores.z) << "])\n";
        oss << "Forward: " << ToString(rc.Forward.Axis) << " (confidence=" << ToString(rc.Forward.Confidence)
            << ", samples=" << rc.Forward.SampleCount << ", scores[X,Y,Z]=["
            << F(rc.Forward.AxisScores.x) << ", " << F(rc.Forward.AxisScores.y) << ", " << F(rc.Forward.AxisScores.z) << "])\n";
        oss << "Right: " << ToString(rc.Right.Axis) << " (confidence=" << ToString(rc.Right.Confidence)
            << ", samples=" << rc.Right.SampleCount << ", scores[X,Y,Z]=["
            << F(rc.Right.AxisScores.x) << ", " << F(rc.Right.AxisScores.y) << ", " << F(rc.Right.AxisScores.z) << "])\n";
        oss << "Units: " << ToString(rc.Units.Guess) << " (confidence=" << ToString(rc.Units.Confidence) << ")\n";
        oss << "Handedness: " << ToString(rc.Handedness.Value) << " (confidence=" << ToString(rc.Handedness.Confidence) << ")\n\n";

        oss << "2. Evidence\n";
        oss << "-----------\n";
        WriteEvidence(oss, "Up", rc.Up.Evidence);
        WriteEvidence(oss, "Forward", rc.Forward.Evidence);
        WriteEvidence(oss, "Right", rc.Right.Evidence);
        WriteEvidence(oss, "Units", rc.Units.Evidence);
        WriteEvidence(oss, "Handedness", rc.Handedness.Evidence);
        WriteEvidence(oss, "Hierarchy", rc.Hierarchy.Evidence);
        oss << "\n";

        oss << "3. Hierarchy summary\n";
        oss << "--------------------\n";
        oss << "Bones: " << rc.Hierarchy.BoneCount << "\n";
        oss << "Nodes: " << rc.Hierarchy.NodeCount << "\n";
        oss << "Root bones: " << rc.Hierarchy.RootBoneCount << "\n";
        oss << "Max bone depth: " << rc.Hierarchy.MaxDepth << "\n";
        oss << "Leaf bones: " << rc.Hierarchy.LeafBoneCount << "\n";
        oss << "Intermediate bones: " << rc.Hierarchy.IntermediateBoneCount << "\n";
        oss << "Root bone names:";
        if (rc.Hierarchy.RootBoneNames.empty()) oss << " (none)";
        for (const auto& n : rc.Hierarchy.RootBoneNames) oss << " " << n;
        oss << "\n";
        oss << "Representative chains:\n";
        if (rc.Hierarchy.RepresentativeChains.empty()) oss << "  (none)\n";
        for (const auto& c : rc.Hierarchy.RepresentativeChains) oss << "  - " << c << "\n";
        oss << "\n";

        oss << "4. Ambiguities / warnings\n";
        oss << "-------------------------\n";
        if (rc.Ambiguities.empty()) oss << "Ambiguities: (none)\n";
        for (const auto& a : rc.Ambiguities) oss << "Ambiguity: " << a << "\n";
        if (rc.Warnings.empty()) oss << "Warnings: (none)\n";
        for (const auto& w : rc.Warnings) oss << "Warning: " << w << "\n";
        oss << "\n";

        oss << "5. Limitations\n";
        oss << "--------------\n";
        for (const auto& l : rc.Limitations) oss << "Limitation: " << l << "\n";
        oss << "\nAdditional units evidence:\n";
        oss << "  Median bone length: " << F(rc.Units.MedianBoneLength) << "\n";
        oss << "  Average bone length: " << F(rc.Units.AverageBoneLength) << "\n";
        oss << "  Min bone length: " << F(rc.Units.MinBoneLength) << "\n";
        oss << "  Max bone length: " << F(rc.Units.MaxBoneLength) << "\n";
        oss << "  Bounding box min: [" << F(rc.Units.BoundingBoxMin.x) << ", " << F(rc.Units.BoundingBoxMin.y) << ", " << F(rc.Units.BoundingBoxMin.z) << "]\n";
        oss << "  Bounding box max: [" << F(rc.Units.BoundingBoxMax.x) << ", " << F(rc.Units.BoundingBoxMax.y) << ", " << F(rc.Units.BoundingBoxMax.z) << "]\n";
        oss << "  Bounding box diagonal: " << F(rc.Units.BoundingBoxDiagonal) << "\n";
        oss << "  Bone-length samples: " << rc.Units.SampleCount << "\n";
        oss << "\nEnd of report\n";
        return oss.str();
    }

    bool WriteReport(const RigConventions& rc, const std::filesystem::path& path) const
    {
        std::error_code ec;
        std::filesystem::create_directories(path.parent_path(), ec);
        std::ofstream out(path, std::ios::binary);
        if (!out.is_open()) return false;
        const std::string text = BuildReportText(rc);
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        return out.good();
    }

private:
    static bool IsFinite(float v)
    {
        return std::isfinite(v);
    }

    static bool IsFiniteVec(const glm::vec3& v)
    {
        return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
    }

    static std::string F(float v)
    {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(6) << v;
        return oss.str();
    }

    static void WriteEvidence(std::ostringstream& oss, const char* name, const std::vector<RigAxisEvidence>& evidence)
    {
        oss << "[" << name << "]\n";
        if (evidence.empty())
        {
            oss << "  - (no evidence)\n";
            return;
        }
        const std::size_t limit = std::min<std::size_t>(evidence.size(), 24);
        for (std::size_t i = 0; i < limit; ++i)
        {
            oss << "  - " << evidence[i].Sample << ": " << evidence[i].Detail << "\n";
        }
        if (evidence.size() > limit)
            oss << "  - ... (" << (evidence.size() - limit) << " more)\n";
    }

    static std::string Lower(std::string s)
    {
        for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        return s;
    }

    static bool ContainsAny(const std::string& lowerName, const std::vector<std::string>& keywords)
    {
        for (const auto& k : keywords)
            if (lowerName.find(k) != std::string::npos) return true;
        return false;
    }

    static glm::vec3 BoneWorldPos(const BoneInspectorBoneInfo& boneInfo)
    {
        return glm::vec3(boneInfo.GlobalTransform[3]);
    }

    static RigAxis AxisFromVector(const glm::vec3& v)
    {
        const float ax = std::abs(v.x), ay = std::abs(v.y), az = std::abs(v.z);
        if (ax >= ay && ax >= az)
            return v.x >= 0.0f ? RigAxis::PositiveX : RigAxis::NegativeX;
        if (ay >= ax && ay >= az)
            return v.y >= 0.0f ? RigAxis::PositiveY : RigAxis::NegativeY;
        return v.z >= 0.0f ? RigAxis::PositiveZ : RigAxis::NegativeZ;
    }

    static int AxisIndex(RigAxis a)
    {
        switch (a)
        {
        case RigAxis::PositiveX: case RigAxis::NegativeX: return 0;
        case RigAxis::PositiveY: case RigAxis::NegativeY: return 1;
        case RigAxis::PositiveZ: case RigAxis::NegativeZ: return 2;
        default: return -1;
        }
    }

    static int AxisSign(RigAxis a)
    {
        switch (a)
        {
        case RigAxis::PositiveX: case RigAxis::PositiveY: case RigAxis::PositiveZ: return 1;
        case RigAxis::NegativeX: case RigAxis::NegativeY: case RigAxis::NegativeZ: return -1;
        default: return 0;
        }
    }

    static RigAxis MakeAxis(int axisIndex, int sign)
    {
        if (axisIndex == 0) return sign >= 0 ? RigAxis::PositiveX : RigAxis::NegativeX;
        if (axisIndex == 1) return sign >= 0 ? RigAxis::PositiveY : RigAxis::NegativeY;
        if (axisIndex == 2) return sign >= 0 ? RigAxis::PositiveZ : RigAxis::NegativeZ;
        return RigAxis::Unknown;
    }

    static RigConfidence ConfidenceFromRatio(float dominant, float second, std::size_t samples)
    {
        if (samples < 4) return RigConfidence::Low;
        if (dominant <= 1e-6f) return RigConfidence::Unknown;
        const float ratio = (second > 1e-6f) ? (dominant / second) : 999.0f;
        if (ratio >= 2.2f && samples >= 20) return RigConfidence::High;
        if (ratio >= 1.6f && samples >= 8) return RigConfidence::Medium;
        return RigConfidence::Low;
    }

    struct DirectionSample
    {
        std::string From;
        std::string To;
        glm::vec3 Dir{0.0f};
        float Length = 0.0f;
    };

    static std::vector<std::size_t> GetBoneChildren(const BoneInspectorResult& inspected, std::size_t boneIndex)
    {
        std::vector<std::size_t> children;
        if (boneIndex >= inspected.Bones.size()) return children;
        const auto& b = inspected.Bones[boneIndex];
        if (!b.HasValidNodeIndex || b.NodeIndex >= inspected.Nodes.size()) return children;
        for (std::size_t childNode : inspected.Nodes[b.NodeIndex].ChildNodeIndices)
        {
            if (childNode >= inspected.Nodes.size()) continue;
            const auto& cn = inspected.Nodes[childNode];
            if (cn.IsBone && cn.BoneIndex < inspected.Bones.size())
                children.push_back(cn.BoneIndex);
        }
        return children;
    }

    static void AnalyzeHierarchy(const Model& model, const BoneInspectorResult& inspected, RigConventions& rc)
    {
        auto& h = rc.Hierarchy;
        std::size_t maxDepth = 0;
        std::size_t leafCount = 0;
        std::size_t intermediateCount = 0;
        for (std::size_t bi = 0; bi < inspected.Bones.size(); ++bi)
        {
            const auto& b = inspected.Bones[bi];
            if (b.HasValidNodeIndex && b.NodeIndex < inspected.Nodes.size())
                maxDepth = std::max(maxDepth, inspected.Nodes[b.NodeIndex].Depth);
            if (b.ParentBoneIndex < 0)
            {
                ++h.RootBoneCount;
                if (h.RootBoneNames.size() < 16)
                    h.RootBoneNames.push_back(b.Name.empty() ? ("<bone#" + std::to_string(bi) + ">") : b.Name);
            }
            const auto children = GetBoneChildren(inspected, bi);
            if (children.empty()) ++leafCount;
            else ++intermediateCount;
        }
        h.MaxDepth = maxDepth;
        h.LeafBoneCount = leafCount;
        h.IntermediateBoneCount = intermediateCount;
        h.Evidence.push_back(RigAxisEvidence{"counts", "bones=" + std::to_string(h.BoneCount) + " nodes=" + std::to_string(h.NodeCount) +
            " roots=" + std::to_string(h.RootBoneCount) + " maxDepth=" + std::to_string(h.MaxDepth) +
            " leaves=" + std::to_string(h.LeafBoneCount) + " intermediate=" + std::to_string(h.IntermediateBoneCount)});

        // Representative chains: from each root, follow most "main" child by name heuristic, else first child.
        for (std::size_t bi = 0; bi < inspected.Bones.size(); ++bi)
        {
            const auto& b = inspected.Bones[bi];
            if (b.ParentBoneIndex >= 0) continue;
            std::string chain;
            std::size_t cur = bi;
            std::size_t steps = 0;
            while (steps < 32 && cur < inspected.Bones.size())
            {
                const auto& cb = inspected.Bones[cur];
                if (!chain.empty()) chain += " -> ";
                chain += cb.Name.empty() ? ("#" + std::to_string(cur)) : cb.Name;
                auto children = GetBoneChildren(inspected, cur);
                if (children.empty()) break;
                // pick preferred child: spine/chest/neck/head/tail/hip chain names, else largest subtree depth heuristic by name, else first
                std::size_t next = children.front();
                int bestScore = -1;
                for (std::size_t c : children)
                {
                    const std::string ln = Lower(inspected.Bones[c].Name);
                    int score = 0;
                    if (ContainsAny(ln, {"spine","chest","neck","head","pelvis","hip","torso","body","tail"})) score += 10;
                    if (ContainsAny(ln, {"end","twist","ik","nub","effector"})) score -= 5;
                    // prefer continuing vertical-ish main chain later? no, just name heuristic here
                    if (score > bestScore) { bestScore = score; next = c; }
                }
                cur = next;
                ++steps;
            }
            if (!chain.empty())
            {
                if (h.RepresentativeChains.size() < 8)
                    h.RepresentativeChains.push_back(chain);
                h.Evidence.push_back(RigAxisEvidence{"chain", chain});
            }
        }

        if (h.RootBoneCount == 0)
            rc.Warnings.push_back("No root bones detected; hierarchy may be unusual or data incomplete.");
        if (h.RootBoneCount > 1)
            rc.Ambiguities.push_back("Multiple root bones detected (" + std::to_string(h.RootBoneCount) + "); representative chain selection may be partial.");
        (void)model;
    }

    static bool IsMeaningfulDirection(const glm::vec3& d, float minLen)
    {
        if (!IsFiniteVec(d)) return false;
        const float len = glm::length(d);
        return std::isfinite(len) && len > minLen;
    }

    void AnalyzeAxesAndUnits(const Model& /*model*/, const BoneInspectorResult& inspected, RigConventions& rc) const
    {
        std::vector<DirectionSample> dirs;
        dirs.reserve(inspected.Bones.size());
        std::vector<float> boneLengths;
        boneLengths.reserve(inspected.Bones.size());

        glm::vec3 bbMin(std::numeric_limits<float>::max());
        glm::vec3 bbMax(std::numeric_limits<float>::lowest());
        std::size_t posCount = 0;

        for (const auto& b : inspected.Bones)
        {
            if (!b.HasValidNodeIndex || !b.HasFiniteTransform) continue;
            const glm::vec3 p = BoneWorldPos(b);
            if (!IsFiniteVec(p)) continue;
            bbMin = glm::min(bbMin, p);
            bbMax = glm::max(bbMax, p);
            ++posCount;
        }

        if (posCount > 0)
        {
            rc.Units.BoundingBoxMin = bbMin;
            rc.Units.BoundingBoxMax = bbMax;
            rc.Units.BoundingBoxDiagonal = glm::length(bbMax - bbMin);
            rc.Units.Evidence.push_back(RigAxisEvidence{"bounds", "min=[" + F(bbMin.x) + "," + F(bbMin.y) + "," + F(bbMin.z) +
                "] max=[" + F(bbMax.x) + "," + F(bbMax.y) + "," + F(bbMax.z) + "] diag=" + F(rc.Units.BoundingBoxDiagonal)});
        }
        else
        {
            rc.Warnings.push_back("No valid bone world positions available for bounds/axis inference.");
        }

        // Collect directions from parent bone -> child bone
        for (std::size_t bi = 0; bi < inspected.Bones.size(); ++bi)
        {
            const auto& b = inspected.Bones[bi];
            if (b.ParentBoneIndex < 0) continue;
            if (static_cast<std::size_t>(b.ParentBoneIndex) >= inspected.Bones.size()) continue;
            const auto& p = inspected.Bones[static_cast<std::size_t>(b.ParentBoneIndex)];
            if (!b.HasFiniteTransform || !p.HasFiniteTransform) continue;
            const glm::vec3 pb = BoneWorldPos(p);
            const glm::vec3 cb = BoneWorldPos(b);
            if (!IsFiniteVec(pb) || !IsFiniteVec(cb)) continue;
            const glm::vec3 d = cb - pb;
            const float len = glm::length(d);
            if (!std::isfinite(len) || len <= 1e-6f) continue;
            boneLengths.push_back(len);
            dirs.push_back(DirectionSample{p.Name, b.Name, d / len, len});
        }

        ComputeUnits(boneLengths, rc);
        ComputeAxisInferences(dirs, inspected, rc);
    }

    static void ComputeUnits(std::vector<float> lengths, RigConventions& rc)
    {
        lengths.erase(std::remove_if(lengths.begin(), lengths.end(), [](float v){ return !std::isfinite(v) || v <= 1e-6f; }), lengths.end());
        rc.Units.SampleCount = lengths.size();
        if (lengths.empty())
        {
            rc.Units.Guess = RigUnitsGuess::Unknown;
            rc.Units.Confidence = RigConfidence::Unknown;
            rc.Units.Evidence.push_back(RigAxisEvidence{"bone lengths", "No valid bone-length samples"});
            rc.Ambiguities.push_back("Units: no valid bone lengths available.");
            return;
        }
        std::sort(lengths.begin(), lengths.end());
        const float minL = lengths.front();
        const float maxL = lengths.back();
        const float median = lengths[lengths.size() / 2];
        double sum = 0.0;
        for (float v : lengths) sum += v;
        const float avg = static_cast<float>(sum / lengths.size());
        rc.Units.MinBoneLength = minL;
        rc.Units.MaxBoneLength = maxL;
        rc.Units.MedianBoneLength = median;
        rc.Units.AverageBoneLength = avg;
        rc.Units.Evidence.push_back(RigAxisEvidence{"bone lengths", "count=" + std::to_string(lengths.size()) + " min=" + F(minL) + " median=" + F(median) + " avg=" + F(avg) + " max=" + F(maxL)});

        // Heuristic: use median bone length and bounding diagonal/height.
        // These ranges are intentionally overlapping and conservative.
        struct Candidate { RigUnitsGuess u; float score; const char* reason; };
        std::vector<Candidate> candidates;
        auto add = [&](RigUnitsGuess u, float score, const char* reason){ candidates.push_back(Candidate{u, score, reason}); };

        // Median bone length heuristics (rough, humanoid-ish)
        if (median >= 0.005f && median <= 0.20f) add(RigUnitsGuess::Meters, 2.0f, "median bone length in typical meter-scale range");
        if (median >= 0.5f && median <= 20.0f) add(RigUnitsGuess::Centimeters, 2.0f, "median bone length in typical centimeter-scale range");
        if (median >= 5.0f && median <= 200.0f) add(RigUnitsGuess::Millimeters, 1.5f, "median bone length in typical millimeter-scale range");
        if (median >= 0.2f && median <= 8.0f) add(RigUnitsGuess::Inches, 1.0f, "median bone length in possible inch-scale range");

        // Bounds heuristic
        const float diag = rc.Units.BoundingBoxDiagonal;
        if (diag > 0.0f)
        {
            if (diag >= 0.5f && diag <= 4.0f) add(RigUnitsGuess::Meters, 2.0f, "bounding diagonal in typical meter-scale range");
            if (diag >= 50.0f && diag <= 400.0f) add(RigUnitsGuess::Centimeters, 2.0f, "bounding diagonal in typical centimeter-scale range");
            if (diag >= 500.0f && diag <= 4000.0f) add(RigUnitsGuess::Millimeters, 1.5f, "bounding diagonal in typical millimeter-scale range");
            if (diag >= 20.0f && diag <= 160.0f) add(RigUnitsGuess::Inches, 1.0f, "bounding diagonal in possible inch-scale range");
        }

        // Aggregate scores
        float scores[5] = {0,0,0,0,0}; // Unknown,Meters,Centimeters,Millimeters,Inches,Custom
        auto idx = [](RigUnitsGuess u)->int{
            switch(u){case RigUnitsGuess::Meters:return 0;case RigUnitsGuess::Centimeters:return 1;case RigUnitsGuess::Millimeters:return 2;case RigUnitsGuess::Inches:return 3;default:return 4;}
        };
        for (const auto& c : candidates)
        {
            const int i = idx(c.u);
            if (i >= 0 && i < 4) scores[i] += c.score;
            rc.Units.Evidence.push_back(RigAxisEvidence{"unit candidate", std::string(ToString(c.u)) + " +" + F(c.score) + " (" + c.reason + ")"});
        }

        int best = 0;
        for (int i = 1; i < 4; ++i) if (scores[i] > scores[best]) best = i;
        int second = -1;
        for (int i = 0; i < 4; ++i) { if (i == best) continue; if (second < 0 || scores[i] > scores[second]) second = i; }

        const float bestScore = scores[best];
        const float secondScore = (second >= 0) ? scores[second] : 0.0f;
        static const RigUnitsGuess guesses[4] = {RigUnitsGuess::Meters, RigUnitsGuess::Centimeters, RigUnitsGuess::Millimeters, RigUnitsGuess::Inches};
        if (bestScore <= 0.0f)
        {
            rc.Units.Guess = RigUnitsGuess::Unknown;
            rc.Units.Confidence = RigConfidence::Unknown;
            rc.Ambiguities.push_back("Units: could not infer from available bone lengths/bounds.");
            return;
        }

        rc.Units.Guess = guesses[best];
        if (bestScore >= 3.5f && (bestScore - secondScore) >= 1.5f) rc.Units.Confidence = RigConfidence::High;
        else if (bestScore >= 2.0f && (bestScore - secondScore) >= 0.5f) rc.Units.Confidence = RigConfidence::Medium;
        else rc.Units.Confidence = RigConfidence::Low;

        if (rc.Units.Confidence == RigConfidence::Low)
            rc.Ambiguities.push_back("Units: heuristic guess is low confidence; overlapping scales possible (best=" + std::string(ToString(rc.Units.Guess)) + ", second=" + (second>=0?ToString(guesses[second]):"none") + ").");
    }

    void ComputeAxisInferences(const std::vector<DirectionSample>& dirs, const BoneInspectorResult& inspected, RigConventions& rc) const
    {
        if (dirs.empty())
        {
            rc.Up = {RigAxis::Unknown, RigConfidence::Unknown, {{"axes","No valid parent->child bone directions"}} , {}, 0};
            rc.Forward = rc.Up;
            rc.Right = rc.Up;
            rc.Ambiguities.push_back("Axes: no valid bone directions available.");
            return;
        }

        // Split directions into "vertical/stem-like" and "lateral/limb-like" by bone names.
        glm::vec3 stemAbs{0.0f}, stemSigned{0.0f};
        glm::vec3 lateralAbs{0.0f}, lateralSigned{0.0f};
        glm::vec3 allAbs{0.0f}, allSigned{0.0f};
        std::size_t stemCount = 0, lateralCount = 0;

        auto accumulate = [](glm::vec3& absS, glm::vec3& signedS, const glm::vec3& dir){
            absS.x += std::abs(dir.x); absS.y += std::abs(dir.y); absS.z += std::abs(dir.z);
            signedS += dir;
        };

        for (const auto& d : dirs)
        {
            accumulate(allAbs, allSigned, d.Dir);
            const std::string from = Lower(d.From);
            const std::string to = Lower(d.To);
            const bool stem = ContainsAny(from, {"spine","chest","neck","head","pelvis","hip","root","torso","body","uppertorso","lowertorso"}) ||
                              ContainsAny(to, {"spine","chest","neck","head","pelvis","hip","torso","body","uppertorso","lowertorso"});
            const bool lateral = ContainsAny(from, {"clavicle","shoulder","arm","upperarm","forearm","hand","finger","thumb","leg","thigh","calf","foot","toe"}) ||
                                 ContainsAny(to, {"clavicle","shoulder","arm","upperarm","forearm","hand","finger","thumb","leg","thigh","calf","foot","toe"});
            if (stem) { accumulate(stemAbs, stemSigned, d.Dir); ++stemCount; }
            if (lateral && !stem) { accumulate(lateralAbs, lateralSigned, d.Dir); ++lateralCount; }

            if (rc.Up.Evidence.size() < 12)
                rc.Up.Evidence.push_back(RigAxisEvidence{"dir", d.From + "->" + d.To + " dir=[" + F(d.Dir.x) + "," + F(d.Dir.y) + "," + F(d.Dir.z) + "] len=" + F(d.Length)});
        }

        const bool useStem = stemCount >= 4;
        glm::vec3 upAbs = useStem ? stemAbs : allAbs;
        glm::vec3 upSigned = useStem ? stemSigned : allSigned;
        std::size_t upSamples = useStem ? stemCount : dirs.size();
        rc.Up.AxisScores = upAbs;
        rc.Up.SampleCount = upSamples;
        rc.Up.Axis = DominantAxisSigned(upSigned);
        if (rc.Up.Axis == RigAxis::Unknown) rc.Up.Axis = DominantAxisSigned(upAbs);
        rc.Up.Confidence = ConfidenceFromScores(upAbs, upSamples);
        rc.Up.Evidence.push_back(RigAxisEvidence{"up source", useStem ? ("stem-like bone directions (" + std::to_string(stemCount) + ")") : ("all bone directions (" + std::to_string(dirs.size()) + ") fallback")});

        // Forward: try to infer from front/back-like names; conservative fallback to remaining axis.
        glm::vec3 forwardAbs{0.0f}, forwardSigned{0.0f};
        std::size_t forwardCount = 0;
        for (const auto& d : dirs)
        {
            const std::string to = Lower(d.To);
            const std::string from = Lower(d.From);
            const bool forwardish = ContainsAny(to, {"front","forward","nose","face"}) || ContainsAny(from, {"front","forward"});
            if (forwardish)
            {
                forwardAbs.x += std::abs(d.Dir.x); forwardAbs.y += std::abs(d.Dir.y); forwardAbs.z += std::abs(d.Dir.z);
                forwardSigned += d.Dir;
                ++forwardCount;
            }
        }
        if (forwardCount >= 2)
        {
            rc.Forward.AxisScores = forwardAbs;
            rc.Forward.SampleCount = forwardCount;
            rc.Forward.Axis = DominantAxisSigned(forwardSigned);
            if (rc.Forward.Axis == RigAxis::Unknown) rc.Forward.Axis = DominantAxisSigned(forwardAbs);
            rc.Forward.Confidence = ConfidenceFromScores(forwardAbs, forwardCount);
            rc.Forward.Evidence.push_back(RigAxisEvidence{"forward source", "name-based forward/front bone directions (" + std::to_string(forwardCount) + ")"});
        }
        else
        {
            // choose axis not used by Up, prefer Z then X then Y as common forward in many rigs, but mark as ambiguous/low.
            const int upIdx = AxisIndex(rc.Up.Axis);
            int fIdx = -1;
            for (int cand : {2, 0, 1}) { if (cand != upIdx) { fIdx = cand; break; } }
            if (fIdx < 0) fIdx = 2;
            rc.Forward.Axis = MakeAxis(fIdx, 1);
            rc.Forward.Confidence = RigConfidence::Low;
            rc.Forward.SampleCount = 0;
            rc.Forward.AxisScores = glm::vec3(0.0f);
            rc.Forward.Evidence.push_back(RigAxisEvidence{"forward source", "No reliable forward evidence; guessed as remaining axis " + std::string(ToString(rc.Forward.Axis)) + " (low confidence)"});
            rc.Ambiguities.push_back("Forward axis has no reliable directional evidence; reported as low-confidence guess and should be visually/semantically verified.");
        }

        // Right: derive from Up/Forward if possible, else from lateral scores.
        if (rc.Up.Axis != RigAxis::Unknown && rc.Forward.Axis != RigAxis::Unknown && AxisIndex(rc.Up.Axis) != AxisIndex(rc.Forward.Axis))
        {
            // build unit vectors
            auto axisVec = [](RigAxis a)->glm::vec3{
                switch(a){
                case RigAxis::PositiveX:return {1,0,0};case RigAxis::NegativeX:return {-1,0,0};
                case RigAxis::PositiveY:return {0,1,0};case RigAxis::NegativeY:return {0,-1,0};
                case RigAxis::PositiveZ:return {0,0,1};case RigAxis::NegativeZ:return {0,0,-1};
                default:return {0,0,0};}
            };
            // Conventional: Right = cross(Forward, Up) in right-handed? Depends; keep conservative and report as derived, ambiguous.
            const glm::vec3 upV = axisVec(rc.Up.Axis);
            const glm::vec3 fV = axisVec(rc.Forward.Axis);
            const glm::vec3 rV = glm::cross(fV, upV);
            rc.Right.Axis = AxisFromVector(rV);
            rc.Right.Confidence = RigConfidence::Low;
            rc.Right.SampleCount = lateralCount;
            rc.Right.AxisScores = lateralAbs;
            rc.Right.Evidence.push_back(RigAxisEvidence{"right source", "Derived from cross(Forward,Up)=" + std::string(ToString(rc.Right.Axis)) + "; handedness/convention ambiguous"});
            rc.Ambiguities.push_back("Right axis derived from Forward/Up cross product; sign/convention may depend on handedness and should be visually verified.");
        }
        else
        {
            glm::vec3 rightAbs = lateralCount >= 4 ? lateralAbs : allAbs;
            glm::vec3 rightSigned = lateralCount >= 4 ? lateralSigned : allSigned;
            rc.Right.AxisScores = rightAbs;
            rc.Right.SampleCount = lateralCount >= 4 ? lateralCount : dirs.size();
            rc.Right.Axis = DominantAxisSigned(rightSigned);
            if (rc.Right.Axis == RigAxis::Unknown) rc.Right.Axis = DominantAxisSigned(rightAbs);
            rc.Right.Confidence = ConfidenceFromScores(rightAbs, rc.Right.SampleCount);
            rc.Ambiguities.push_back("Right axis inferred from lateral directions; sign/convention may be ambiguous.");
        }

        // If Up confidence low or axes collide, add ambiguity.
        if (AxisIndex(rc.Up.Axis) == AxisIndex(rc.Forward.Axis))
        {
            rc.Ambiguities.push_back("Up and Forward resolved to same axis; convention ambiguous.");
            rc.Forward.Confidence = RigConfidence::Low;
        }
        if (AxisIndex(rc.Right.Axis) == AxisIndex(rc.Up.Axis) || AxisIndex(rc.Right.Axis) == AxisIndex(rc.Forward.Axis))
        {
            rc.Ambiguities.push_back("Right axis collides with Up/Forward; convention ambiguous.");
            rc.Right.Confidence = RigConfidence::Low;
        }

        // Evidence for stem/lateral counts
        rc.Up.Evidence.push_back(RigAxisEvidence{"samples", "stem=" + std::to_string(stemCount) + " lateral=" + std::to_string(lateralCount) + " all=" + std::to_string(dirs.size())});
        (void)inspected;
    }

    static RigAxis DominantAxisSigned(const glm::vec3& signedScores)
    {
        const float ax = std::abs(signedScores.x);
        const float ay = std::abs(signedScores.y);
        const float az = std::abs(signedScores.z);
        if (ax <= 1e-6f && ay <= 1e-6f && az <= 1e-6f) return RigAxis::Unknown;
        if (ax >= ay && ax >= az) return signedScores.x >= 0.0f ? RigAxis::PositiveX : RigAxis::NegativeX;
        if (ay >= ax && ay >= az) return signedScores.y >= 0.0f ? RigAxis::PositiveY : RigAxis::NegativeY;
        return signedScores.z >= 0.0f ? RigAxis::PositiveZ : RigAxis::NegativeZ;
    }

    static RigConfidence ConfidenceFromScores(const glm::vec3& scores, std::size_t samples)
    {
        float vals[3] = {scores.x, scores.y, scores.z};
        std::sort(std::begin(vals), std::end(vals), std::greater<float>());
        return ConfidenceFromRatio(vals[0], vals[1], samples);
    }

    static void AnalyzeHandedness(RigConventions& rc)
    {
        // Conservative: skeleton bind directions alone are insufficient to determine handedness reliably.
        rc.Handedness.Value = RigHandedness::Ambiguous;
        rc.Handedness.Confidence = RigConfidence::Low;
        rc.Handedness.Evidence.push_back(RigAxisEvidence{"policy", "Handedness is not inferred from skeleton bind directions alone; marked Ambiguous/Low."});
        rc.Handedness.Evidence.push_back(RigAxisEvidence{"note", "A reliable determination requires coordinate-system/import convention evidence beyond this analysis."});
        rc.Ambiguities.push_back("Handedness marked Ambiguous (Low confidence): insufficient reliable evidence from bind-pose skeleton directions alone.");
    }
};

} // namespace KomaEngine
