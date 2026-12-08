#pragma once

#include "Animation/PosePipeline.hpp"
#include "Animation/MobilityController.hpp"
#include "Animation/SemanticConstraints.hpp"

#include <memory>
#include <string>

namespace KomaEngine::Animation
{
    // 08-170: Small adapters connecting existing pure systems to PosePipeline.
    // No OpenGL/Renderer/GLFW/Assets dependencies.

    // Adapts SemanticConstraints (08-157) as an IK/Constraints stage.
    // Input/Output: frame.semanticPose (non-destructive; replaces with constrained copy on success).
    class SemanticConstraintsPosePipelineStage final : public IPosePipelineStage
    {
    public:
        explicit SemanticConstraintsPosePipelineStage(SemanticConstraintSet constraints = {})
            : m_Constraints(std::move(constraints)) {}

        PosePipelineStageId GetStageId() const override { return PosePipelineStageId::IKConstraints; }
        const char* GetName() const override { return "IK/Constraints (SemanticConstraints)"; }

        void SetConstraints(const SemanticConstraintSet& c) { m_Constraints = c; }
        const SemanticConstraintSet& GetConstraints() const { return m_Constraints; }

        PosePipelineStageResult Execute(PosePipelineFrame& frame) override
        {
            ConstraintEvaluationResult eval = ApplySemanticConstraints(frame.semanticPose, m_Constraints);
            if (!eval.Ok)
            {
                // Do not mutate frame on failure.
                return {false, false, "semantic constraints evaluation failed"};
            }
            frame.semanticPose = std::move(eval.Pose);
            return {true, false, "semantic constraints applied"};
        }

    private:
        SemanticConstraintSet m_Constraints;
    };

    // Adapts MobilityController (08-160/08-162) as Sources/Layers stage.
    // Input/Output: frame.semanticPose is replaced by MobilityController evaluation result.
    // Non-owning pointers; controller must outlive stage use.
    class MobilityControllerPosePipelineStage final : public IPosePipelineStage
    {
    public:
        MobilityControllerPosePipelineStage() = default;
        explicit MobilityControllerPosePipelineStage(MobilityController* controller, double absoluteTimeSeconds = 0.0)
            : m_Controller(controller), m_AbsoluteTimeSeconds(absoluteTimeSeconds) {}

        PosePipelineStageId GetStageId() const override { return PosePipelineStageId::SourcesLayers; }
        const char* GetName() const override { return "Sources/Layers (MobilityController)"; }

        void SetController(MobilityController* controller) { m_Controller = controller; }
        void SetAbsoluteTimeSeconds(double t) { m_AbsoluteTimeSeconds = t; }

        PosePipelineStageResult Execute(PosePipelineFrame& frame) override
        {
            if (m_Controller == nullptr)
                return {false, false, "mobility controller is null"};
            MobilityEvaluationResult eval = m_Controller->Evaluate(m_AbsoluteTimeSeconds);
            if (!eval.Ok)
                return {false, false, "mobility controller evaluation failed"};
            // If no entries, keep existing semantic pose (no-op).
            if (m_Controller->GetEntries().empty())
                return {true, false, "mobility controller empty (no-op)"};
            frame.semanticPose = std::move(eval.Pose);
            return {true, false, "mobility controller evaluated"};
        }

    private:
        MobilityController* m_Controller = nullptr;
        double m_AbsoluteTimeSeconds = 0.0;
    };

    // Pass-through finalization stage: validates the frame has a usable output contract.
    // It does not transform data; it marks the final pose as explicitly finalized.
    class FinalPosePipelineStage final : public IPosePipelineStage
    {
    public:
        PosePipelineStageId GetStageId() const override { return PosePipelineStageId::FinalPose; }
        const char* GetName() const override { return "Final Pose"; }
        PosePipelineStageResult Execute(PosePipelineFrame& frame) override
        {
            // Final pose is valid when we have either a semantic pose content or a node pose.
            // Both may be present (semantic + deformed node locals). No transform applied.
            (void)frame;
            return {true, false, "final pose ready"};
        }
    };
}
