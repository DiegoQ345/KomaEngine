#pragma once

#include "Animation/SemanticPose.hpp"

#include <glm/mat4x4.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace KomaEngine::Animation
{
    // 08-170: PosePipeline — fixed-order pose processing orchestration.
    // Pure (no OpenGL/Renderer/GLFW/Assets). Stages operate on PosePipelineFrame.
    // The pipeline does not own domain systems; it orchestrates injected stage objects.

    enum class PosePipelineStageId : std::uint8_t
    {
        SourcesLayers      = 0,
        ArtisticModifiers  = 1,
        IKConstraints      = 2,
        Deformation        = 3,
        SecondaryMotion    = 4,
        Attachments        = 5,
        FinalPose          = 6,
        Count              = 7
    };

    inline const char* PosePipelineStageName(PosePipelineStageId id)
    {
        switch (id)
        {
            case PosePipelineStageId::SourcesLayers:     return "Sources/Layers";
            case PosePipelineStageId::ArtisticModifiers: return "Artistic Modifiers";
            case PosePipelineStageId::IKConstraints:     return "IK/Constraints";
            case PosePipelineStageId::Deformation:       return "Deformation";
            case PosePipelineStageId::SecondaryMotion:   return "Secondary Motion";
            case PosePipelineStageId::Attachments:       return "Attachments";
            case PosePipelineStageId::FinalPose:         return "Final Pose";
            default:                                     return "Unknown";
        }
    }

    inline constexpr std::array<PosePipelineStageId, 7> PosePipelineFixedOrder()
    {
        return {
            PosePipelineStageId::SourcesLayers,
            PosePipelineStageId::ArtisticModifiers,
            PosePipelineStageId::IKConstraints,
            PosePipelineStageId::Deformation,
            PosePipelineStageId::SecondaryMotion,
            PosePipelineStageId::Attachments,
            PosePipelineStageId::FinalPose
        };
    }

    inline constexpr std::size_t PosePipelineStageIndex(PosePipelineStageId id)
    {
        return static_cast<std::size_t>(id);
    }

    // Data contract flowing through the pipeline.
    // - semanticPose: role-keyed semantic pose (used by semantic stages 1-3).
    // - nodeLocalTransforms/referenceNodeLocalTransforms/nodeParentIndices: rig/node pose (used by 4-7).
    //   When hasNodePose is true, nodeLocalTransforms is the current local pose for the node hierarchy
    //   (indexed by NodeTable DFS order, same convention as DeformableRigPose/ReferencePose).
    // - No GL/Assets/Model pointers. Adapters that need Model capture it externally.
    struct PosePipelineFrame
    {
        SemanticPose semanticPose;
        std::vector<glm::mat4> nodeLocalTransforms;
        std::vector<glm::mat4> referenceNodeLocalTransforms;
        std::vector<std::size_t> nodeParentIndices;
        std::vector<std::string> nodeNames;
        bool hasNodePose = false;

        void ClearNodePose()
        {
            nodeLocalTransforms.clear();
            referenceNodeLocalTransforms.clear();
            nodeParentIndices.clear();
            nodeNames.clear();
            hasNodePose = false;
        }
    };

    struct PosePipelineStageResult
    {
        bool Ok = true;
        bool Skipped = false; // true when stage was disabled or no-op pass-through
        std::string Message;
    };

    struct PosePipelineStageDiagnostic
    {
        PosePipelineStageId Stage = PosePipelineStageId::SourcesLayers;
        std::string StageName;
        bool Enabled = true;
        bool Executed = false;
        bool Skipped = false;
        bool Ok = true;
        std::string Message;
    };

    struct PosePipelineResult
    {
        PosePipelineFrame Frame;
        std::vector<PosePipelineStageDiagnostic> StageDiagnostics;
        bool Ok = true;
        bool Completed = false; // true only when pipeline finished (all required stages ok)

        bool StageExecuted(PosePipelineStageId id) const
        {
            for (const auto& d : StageDiagnostics)
                if (d.Stage == id) return d.Executed;
            return false;
        }
        bool StageSkipped(PosePipelineStageId id) const
        {
            for (const auto& d : StageDiagnostics)
                if (d.Stage == id) return d.Skipped;
            return false;
        }
        const PosePipelineStageDiagnostic* FindDiagnostic(PosePipelineStageId id) const
        {
            for (const auto& d : StageDiagnostics)
                if (d.Stage == id) return &d;
            return nullptr;
        }
    };

    // Stage interface. Implementations may capture external systems (adapters) but must not
    // mutate the input frame on failure; on success they write the stage output into frame.
    class IPosePipelineStage
    {
    public:
        virtual ~IPosePipelineStage() = default;
        virtual PosePipelineStageId GetStageId() const = 0;
        virtual const char* GetName() const { return PosePipelineStageName(GetStageId()); }
        virtual PosePipelineStageResult Execute(PosePipelineFrame& frame) = 0;
    };

    // Simple function-backed stage for adapters/tests.
    class FunctionPosePipelineStage final : public IPosePipelineStage
    {
    public:
        using Fn = std::function<PosePipelineStageResult(PosePipelineFrame&)>;
        FunctionPosePipelineStage(PosePipelineStageId id, std::string name, Fn fn)
            : m_Id(id), m_Name(std::move(name)), m_Fn(std::move(fn)) {}
        PosePipelineStageId GetStageId() const override { return m_Id; }
        const char* GetName() const override { return m_Name.c_str(); }
        PosePipelineStageResult Execute(PosePipelineFrame& frame) override
        {
            if (!m_Fn) return {false, false, "stage function is null"};
            return m_Fn(frame);
        }
    private:
        PosePipelineStageId m_Id;
        std::string m_Name;
        Fn m_Fn;
    };

    class PosePipeline
    {
    public:
        PosePipeline()
        {
            for (std::size_t i = 0; i < m_Enabled.size(); ++i) m_Enabled[i] = true;
        }

        void SetStageEnabled(PosePipelineStageId id, bool enabled)
        {
            m_Enabled[PosePipelineStageIndex(id)] = enabled;
        }
        bool IsStageEnabled(PosePipelineStageId id) const
        {
            return m_Enabled[PosePipelineStageIndex(id)];
        }

        // Registers/replaces the stage for its declared id. Registration order does NOT affect execution order.
        void SetStage(std::shared_ptr<IPosePipelineStage> stage)
        {
            if (!stage) return;
            const std::size_t idx = PosePipelineStageIndex(stage->GetStageId());
            if (idx >= m_Stages.size()) return;
            m_Stages[idx] = std::move(stage);
        }

        void ClearStage(PosePipelineStageId id)
        {
            m_Stages[PosePipelineStageIndex(id)] = nullptr;
        }

        const std::shared_ptr<IPosePipelineStage>& GetStage(PosePipelineStageId id) const
        {
            return m_Stages[PosePipelineStageIndex(id)];
        }

        // Executes in fixed order. A disabled stage or missing stage is a pass-through (no mutation).
        // On stage failure, pipeline stops and returns Ok=false with diagnostics; frame contains the last
        // successfully produced frame (the failing stage must not mutate on failure).
        PosePipelineResult Execute(const PosePipelineFrame& input) const
        {
            PosePipelineResult result;
            result.Frame = input; // copy: original input is not mutated
            result.Ok = true;
            result.Completed = false;

            for (PosePipelineStageId id : PosePipelineFixedOrder())
            {
                const std::size_t idx = PosePipelineStageIndex(id);
                PosePipelineStageDiagnostic diag;
                diag.Stage = id;
                diag.StageName = PosePipelineStageName(id);
                diag.Enabled = m_Enabled[idx];
                diag.Executed = false;
                diag.Skipped = false;
                diag.Ok = true;

                const auto& stage = m_Stages[idx];
                if (!diag.Enabled)
                {
                    diag.Skipped = true;
                    diag.Executed = false;
                    diag.Message = "disabled (pass-through)";
                    result.StageDiagnostics.push_back(std::move(diag));
                    continue;
                }
                if (!stage)
                {
                    // No implementation connected: explicit pass-through. Not an error.
                    diag.Skipped = true;
                    diag.Executed = false;
                    diag.Message = "no stage connected (pass-through)";
                    result.StageDiagnostics.push_back(std::move(diag));
                    continue;
                }

                // Execute. Stage contract: do not mutate frame on failure.
                PosePipelineStageResult sr = stage->Execute(result.Frame);
                diag.Executed = true;
                diag.Skipped = sr.Skipped;
                diag.Ok = sr.Ok;
                diag.Message = sr.Message;
                result.StageDiagnostics.push_back(std::move(diag));

                if (!sr.Ok)
                {
                    result.Ok = false;
                    result.Completed = false;
                    return result; // stop; frame is last good state (stage must not have mutated on failure)
                }
            }

            result.Ok = true;
            result.Completed = true;
            return result;
        }

    private:
        std::array<bool, static_cast<std::size_t>(PosePipelineStageId::Count)> m_Enabled{};
        std::array<std::shared_ptr<IPosePipelineStage>, static_cast<std::size_t>(PosePipelineStageId::Count)> m_Stages{};
    };
}
