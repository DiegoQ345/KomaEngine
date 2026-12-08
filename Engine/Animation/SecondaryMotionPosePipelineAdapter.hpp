#pragma once

#include "Animation/PosePipeline.hpp"
#include "Animation/SecondaryMotionSolver.hpp"
#include "Rig/SecondaryMotionGroup.hpp"

#include <vector>

namespace KomaEngine::Animation
{
    // 08-172: Adapter connecting SecondaryMotionSolver to PosePipeline SecondaryMotion slot.
    // Pure (no OpenGL/Renderer/GLFW/Application/Assets).
    //
    // Contract / boundary:
    // - Consumes PosePipelineFrame node pose (nodeLocalTransforms + nodeNames + nodeParentIndices) as primary pose.
    // - Requires frame.hasNodePose and matching node arrays. If missing, returns error (does not mutate frame).
    // - On success replaces frame.nodeLocalTransforms with solver output (primary + secondary). Primary is not accumulated.
    // - Uses external SecondaryMotionState (owned by caller) so simulation state persists across frames.
    // - Delta time is provided explicitly via SetDeltaTimeSeconds() (caller owns timing; pipeline does not duplicate time).
    // - Respects per-group Enabled in config and runtime EnabledOverride in state.
    // - Stage can be disabled via PosePipeline::SetStageEnabled (pass-through, no mutation).
    class SecondaryMotionPosePipelineStage final : public IPosePipelineStage
    {
    public:
        SecondaryMotionPosePipelineStage() = default;
        SecondaryMotionPosePipelineStage(const std::vector<Rig::SecondaryMotionGroup>* groups,
                                         SecondaryMotionState* state,
                                         SecondaryMotionSolver* solver,
                                         float deltaTimeSeconds = 0.0f)
            : m_Groups(groups), m_State(state), m_Solver(solver), m_DeltaTimeSeconds(deltaTimeSeconds) {}

        PosePipelineStageId GetStageId() const override { return PosePipelineStageId::SecondaryMotion; }
        const char* GetName() const override { return "Secondary Motion (SpringDamper Solver)"; }

        void SetGroups(const std::vector<Rig::SecondaryMotionGroup>* groups) { m_Groups = groups; }
        void SetState(SecondaryMotionState* state) { m_State = state; }
        void SetSolver(SecondaryMotionSolver* solver) { m_Solver = solver; }
        void SetDeltaTimeSeconds(float dt) { m_DeltaTimeSeconds = dt; }

        PosePipelineStageResult Execute(PosePipelineFrame& frame) override
        {
            if (m_Groups == nullptr) return {false, false, "secondary motion groups are null"};
            if (m_State == nullptr) return {false, false, "secondary motion state is null"};
            if (m_Solver == nullptr) return {false, false, "secondary motion solver is null"};
            if (!frame.hasNodePose)
                return {false, false, "secondary motion requires frame node pose"};
            if (frame.nodeLocalTransforms.size() != frame.nodeNames.size() ||
                frame.nodeNames.size() != frame.nodeParentIndices.size())
                return {false, false, "secondary motion frame node arrays mismatch"};

            SecondaryMotionSolveResult r = m_Solver->Update(*m_Groups,
                                                             frame.nodeLocalTransforms,
                                                             frame.nodeNames,
                                                             frame.nodeParentIndices,
                                                             m_DeltaTimeSeconds,
                                                             *m_State);
            if (!r.Ok)
                return {false, false, "secondary motion solver failed"};

            frame.nodeLocalTransforms = std::move(r.NodeLocalTransforms);
            return {true, false, "secondary motion applied"};
        }

    private:
        const std::vector<Rig::SecondaryMotionGroup>* m_Groups = nullptr;
        SecondaryMotionState* m_State = nullptr;
        SecondaryMotionSolver* m_Solver = nullptr;
        float m_DeltaTimeSeconds = 0.0f;
    };
}
