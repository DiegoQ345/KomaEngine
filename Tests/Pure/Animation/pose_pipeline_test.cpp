#include "Pure/TestSupport.hpp"

#include "Animation/PosePipeline.hpp"
#include "Animation/PosePipelineAdapters.hpp"
#include "Animation/SemanticConstraints.hpp"
#include "Animation/SemanticPose.hpp"
#include "Rig/SemanticRole.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cmath>
#include <memory>
#include <string>
#include <vector>
#include <iostream>

using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static bool Near(float a, float b, float eps = 1e-5f) { return std::fabs(a - b) <= eps; }
static bool NearMat(const glm::mat4& a, const glm::mat4& b, float eps = 1e-5f)
{
    for (int c = 0; c < 4; ++c) for (int r = 0; r < 4; ++r) if (!Near(a[c][r], b[c][r], eps)) return false;
    return true;
}
static glm::quat QId() { return glm::quat(1,0,0,0); }
static glm::quat QDeg(float deg, glm::vec3 axis) { return glm::normalize(glm::angleAxis(glm::radians(deg), glm::normalize(axis))); }
static glm::mat4 TRS(const glm::vec3& t, const glm::quat& r, const glm::vec3& s)
{
    return glm::translate(glm::mat4(1.0f), t) * glm::mat4_cast(glm::normalize(r)) * glm::scale(glm::mat4(1.0f), s);
}
static SemanticRoleKey RK(const char* role, Laterality lat) { return SemanticRoleKey(SemanticRole(role), lat, std::nullopt); }

static PosePipelineFrame MakeFrame()
{
    PosePipelineFrame f;
    // semantic pose with one known role
    f.semanticPose.SetRotation(RK("Elbow", Laterality::Right), QId());
    // node pose (2 nodes) - known reference
    f.nodeNames = {"Root", "Elbow_R"};
    f.nodeParentIndices = {static_cast<std::size_t>(-1), 0};
    f.referenceNodeLocalTransforms = {
        TRS(glm::vec3(0,0,0), QId(), glm::vec3(1,1,1)),
        TRS(glm::vec3(1,2,3), QId(), glm::vec3(1,1,1))
    };
    f.nodeLocalTransforms = f.referenceNodeLocalTransforms;
    f.hasNodePose = true;
    return f;
}

static std::shared_ptr<FunctionPosePipelineStage> TraceStage(PosePipelineStageId id, std::vector<PosePipelineStageId>* trace)
{
    return std::make_shared<FunctionPosePipelineStage>(id, PosePipelineStageName(id),
        [id, trace](PosePipelineFrame&) -> PosePipelineStageResult {
            trace->push_back(id);
            return {true, false, "ok"};
        });
}

static std::shared_ptr<FunctionPosePipelineStage> AddRotationStage(PosePipelineStageId id, const SemanticRoleKey& role, const glm::quat& delta)
{
    return std::make_shared<FunctionPosePipelineStage>(id, PosePipelineStageName(id),
        [role, delta](PosePipelineFrame& f) -> PosePipelineStageResult {
            // applies delta to semantic role: Qresult = QrefRole(current) * delta (only once)
            auto q = f.semanticPose.GetRotation(role);
            glm::quat base = (q.Status == SemanticPoseRoleStatus::Found && q.LocalDelta) ? *q.LocalDelta : QId();
            f.semanticPose.SetRotation(role, glm::normalize(glm::normalize(base) * glm::normalize(delta)));
            return {true, false, "rotated"};
        });
}

static std::shared_ptr<FunctionPosePipelineStage> AddTranslationStage(PosePipelineStageId id, std::size_t nodeIndex, glm::vec3 delta)
{
    return std::make_shared<FunctionPosePipelineStage>(id, PosePipelineStageName(id),
        [nodeIndex, delta](PosePipelineFrame& f) -> PosePipelineStageResult {
            if (!f.hasNodePose || nodeIndex >= f.nodeLocalTransforms.size())
                return {false, false, "missing node pose"};
            f.nodeLocalTransforms[nodeIndex] = glm::translate(glm::mat4(1.0f), delta) * f.nodeLocalTransforms[nodeIndex];
            return {true, false, "translated"};
        });
}

static std::shared_ptr<FunctionPosePipelineStage> FailStage(PosePipelineStageId id)
{
    return std::make_shared<FunctionPosePipelineStage>(id, PosePipelineStageName(id),
        [](PosePipelineFrame& f) -> PosePipelineStageResult {
            // Attempted mutation MUST NOT happen before returning failure (contract). We don't mutate.
            (void)f;
            return {false, false, "intentional failure"};
        });
}

int main()
{
    PureTest::Checks c;

    c.Section("170-A - fixed order (registration/config does not change order)");
    {
        PosePipeline pipeline;
        std::vector<PosePipelineStageId> trace;
        // Register out of order on purpose
        pipeline.SetStage(TraceStage(PosePipelineStageId::FinalPose, &trace));
        pipeline.SetStage(TraceStage(PosePipelineStageId::Deformation, &trace));
        pipeline.SetStage(TraceStage(PosePipelineStageId::SourcesLayers, &trace));
        pipeline.SetStage(TraceStage(PosePipelineStageId::Attachments, &trace));
        pipeline.SetStage(TraceStage(PosePipelineStageId::IKConstraints, &trace));
        pipeline.SetStage(TraceStage(PosePipelineStageId::SecondaryMotion, &trace));
        pipeline.SetStage(TraceStage(PosePipelineStageId::ArtisticModifiers, &trace));

        auto r = pipeline.Execute(MakeFrame());
        c.Check(r.Ok, "ok");
        c.Check(r.Completed, "completed");
        const auto expected = PosePipelineFixedOrder();
        c.Check(trace.size() == expected.size(), "all 7 executed");
        bool orderOk = (trace.size() == expected.size());
        for (std::size_t i = 0; i < expected.size() && i < trace.size(); ++i)
            orderOk = orderOk && (trace[i] == expected[i]);
        c.Check(orderOk, "execution order is fixed official order");
    }

    c.Section("170-B - disabled stage is pass-through (per stage)");
    {
        const auto order = PosePipelineFixedOrder();
        for (std::size_t disabled = 0; disabled < order.size(); ++disabled)
        {
            PosePipeline pipeline;
            std::vector<PosePipelineStageId> trace;
            for (auto id : order) pipeline.SetStage(TraceStage(id, &trace));
            pipeline.SetStageEnabled(order[disabled], false);

            PosePipelineFrame input = MakeFrame();
            auto r = pipeline.Execute(input);
            c.Check(r.Ok, "ok when stage disabled");
            c.Check(r.Completed, "completed");
            // disabled not executed
            bool executed = false;
            for (auto id : trace) if (id == order[disabled]) executed = true;
            c.Check(!executed, (std::string("disabled stage not executed: ") + PosePipelineStageName(order[disabled])).c_str());
            c.Check(trace.size() == order.size() - 1, "6 stages executed");
            // pass-through: frame unchanged vs input
            c.Check(NearMat(r.Frame.nodeLocalTransforms[0], input.nodeLocalTransforms[0]), "node0 unchanged");
            c.Check(NearMat(r.Frame.nodeLocalTransforms[1], input.nodeLocalTransforms[1]), "node1 unchanged");
            const auto diag = r.FindDiagnostic(order[disabled]);
            c.Check(diag != nullptr && diag->Skipped && !diag->Executed, "diagnostic marks skipped");
        }
    }

    c.Section("170-C - known transform applied exactly once (rotation + translation)");
    {
        // Rotation: apply 30deg around Z on elbow role at ArtisticModifiers stage.
        {
            PosePipeline pipeline;
            auto role = RK("Elbow", Laterality::Right);
            glm::quat delta = QDeg(30.0f, glm::vec3(0,0,1));
            pipeline.SetStage(AddRotationStage(PosePipelineStageId::ArtisticModifiers, role, delta));
            // other stages absent (pass-through)
            PosePipelineFrame input = MakeFrame();
            input.semanticPose.SetRotation(role, QId());
            auto r = pipeline.Execute(input);
            c.Check(r.Ok, "ok");
            auto q = r.Frame.semanticPose.GetRotation(role);
            c.Check(q.Status == SemanticPoseRoleStatus::Found, "role present");
            glm::quat expected = glm::normalize(delta); // base identity * delta
            float ang = std::fabs(SemanticPoseQuatAngleDegrees(*q.LocalDelta, expected));
            c.Check(ang <= 1e-3f, "rotation applied exactly once (matches expected)");
            // ensure not double-applied
            glm::quat doubleApplied = glm::normalize(glm::normalize(delta) * glm::normalize(delta));
            float angDouble = std::fabs(SemanticPoseQuatAngleDegrees(*q.LocalDelta, doubleApplied));
            c.Check(angDouble > 1.0f, "rotation not applied twice");
        }
        // Translation: apply +X 0.5 on node 1 at SecondaryMotion stage.
        {
            PosePipeline pipeline;
            pipeline.SetStage(AddTranslationStage(PosePipelineStageId::SecondaryMotion, 1, glm::vec3(0.5f, 0.0f, 0.0f)));
            PosePipelineFrame input = MakeFrame();
            auto r = pipeline.Execute(input);
            c.Check(r.Ok, "ok");
            glm::mat4 expected = glm::translate(glm::mat4(1.0f), glm::vec3(0.5f,0,0)) * input.nodeLocalTransforms[1];
            c.Check(NearMat(r.Frame.nodeLocalTransforms[1], expected, 1e-5f), "translation applied exactly once");
            // node 0 unchanged
            c.Check(NearMat(r.Frame.nodeLocalTransforms[0], input.nodeLocalTransforms[0], 1e-5f), "other node unchanged");
            // not double
            glm::mat4 doubleT = glm::translate(glm::mat4(1.0f), glm::vec3(1.0f,0,0)) * input.nodeLocalTransforms[1];
            c.Check(!NearMat(r.Frame.nodeLocalTransforms[1], doubleT, 1e-4f), "translation not applied twice");
        }
    }

    c.Section("170-D - determinism (same input twice, no accumulation)");
    {
        PosePipeline pipeline;
        auto role = RK("Elbow", Laterality::Right);
        pipeline.SetStage(AddRotationStage(PosePipelineStageId::SourcesLayers, role, QDeg(20.0f, glm::vec3(0,1,0))));
        pipeline.SetStage(AddTranslationStage(PosePipelineStageId::Deformation, 1, glm::vec3(0,0.1f,0)));
        pipeline.SetStage(std::make_shared<FinalPosePipelineStage>());

        PosePipelineFrame input = MakeFrame();
        auto r1 = pipeline.Execute(input);
        auto r2 = pipeline.Execute(input);
        c.Check(r1.Ok && r2.Ok, "ok");
        c.Check(r1.Completed && r2.Completed, "completed");
        c.Check(NearMat(r1.Frame.nodeLocalTransforms[1], r2.Frame.nodeLocalTransforms[1], 1e-6f), "node transform deterministic");
        auto q1 = r1.Frame.semanticPose.GetRotation(role);
        auto q2 = r2.Frame.semanticPose.GetRotation(role);
        c.Check(q1.Status == SemanticPoseRoleStatus::Found && q2.Status == SemanticPoseRoleStatus::Found, "role found");
        c.Check(std::fabs(SemanticPoseQuatAngleDegrees(*q1.LocalDelta, *q2.LocalDelta)) <= 1e-5f, "semantic deterministic");
        // no accumulation: run again on fresh input gives same as before (not same as running on output)
        auto r3 = pipeline.Execute(input);
        c.Check(NearMat(r3.Frame.nodeLocalTransforms[1], r1.Frame.nodeLocalTransforms[1], 1e-6f), "no accumulation across runs");
    }

    c.Section("170-E - input not mutated");
    {
        PosePipeline pipeline;
        auto role = RK("Elbow", Laterality::Right);
        pipeline.SetStage(AddRotationStage(PosePipelineStageId::ArtisticModifiers, role, QDeg(45.0f, glm::vec3(1,0,0))));
        pipeline.SetStage(AddTranslationStage(PosePipelineStageId::SecondaryMotion, 0, glm::vec3(3,0,0)));

        PosePipelineFrame input = MakeFrame();
        PosePipelineFrame snapshot = input; // copy for comparison
        auto r = pipeline.Execute(input);
        c.Check(r.Ok, "ok");
        // input unchanged
        c.Check(NearMat(input.nodeLocalTransforms[0], snapshot.nodeLocalTransforms[0], 1e-6f), "input node0 unchanged");
        c.Check(NearMat(input.nodeLocalTransforms[1], snapshot.nodeLocalTransforms[1], 1e-6f), "input node1 unchanged");
        auto qIn = input.semanticPose.GetRotation(role);
        auto qSnap = snapshot.semanticPose.GetRotation(role);
        c.Check(qIn.Status == SemanticPoseRoleStatus::Found && qSnap.Status == SemanticPoseRoleStatus::Found, "roles present");
        c.Check(std::fabs(SemanticPoseQuatAngleDegrees(*qIn.LocalDelta, *qSnap.LocalDelta)) <= 1e-6f, "input semantic unchanged");
        // result is different
        c.Check(!NearMat(r.Frame.nodeLocalTransforms[0], input.nodeLocalTransforms[0], 1e-4f), "result changed");
    }

    c.Section("170-F - error reported, stage identified, no successful result");
    {
        PosePipeline pipeline;
        std::vector<PosePipelineStageId> trace;
        pipeline.SetStage(TraceStage(PosePipelineStageId::SourcesLayers, &trace));
        pipeline.SetStage(TraceStage(PosePipelineStageId::ArtisticModifiers, &trace));
        pipeline.SetStage(FailStage(PosePipelineStageId::IKConstraints)); // fails
        pipeline.SetStage(TraceStage(PosePipelineStageId::Deformation, &trace));

        auto r = pipeline.Execute(MakeFrame());
        c.Check(!r.Ok, "pipeline reports failure");
        c.Check(!r.Completed, "not completed");
        const auto* d = r.FindDiagnostic(PosePipelineStageId::IKConstraints);
        c.Check(d != nullptr, "failing stage diagnostic present");
        c.Check(d && d->Executed && !d->Ok, "failing stage marked executed+not ok");
        c.Check(d && d->Message.find("intentional failure") != std::string::npos, "failure message propagated");
        // stages after failure not executed
        c.Check(!r.StageExecuted(PosePipelineStageId::Deformation), "stage after failure not executed");
        c.Check(r.StageExecuted(PosePipelineStageId::SourcesLayers), "stage before failure executed");
        c.Check(r.StageExecuted(PosePipelineStageId::ArtisticModifiers), "stage before failure executed");
    }

    c.Section("170-G - partial active stages: order/continuity/result");
    {
        PosePipeline pipeline;
        std::vector<PosePipelineStageId> trace;
        auto role = RK("Elbow", Laterality::Right);
        // Active: Sources/Layers, IK/Constraints, FinalPose. Others disabled.
        pipeline.SetStage(std::make_shared<FunctionPosePipelineStage>(PosePipelineStageId::SourcesLayers, "src",
            [&](PosePipelineFrame& f) -> PosePipelineStageResult {
                trace.push_back(PosePipelineStageId::SourcesLayers);
                f.semanticPose.SetRotation(role, QDeg(10.0f, glm::vec3(0,0,1)));
                return {true,false,"src"};
            }));
        pipeline.SetStage(TraceStage(PosePipelineStageId::ArtisticModifiers, &trace));
        pipeline.SetStage(std::make_shared<FunctionPosePipelineStage>(PosePipelineStageId::IKConstraints, "ik",
            [&](PosePipelineFrame& f) -> PosePipelineStageResult {
                trace.push_back(PosePipelineStageId::IKConstraints);
                // verify it saw Sources/Layers output (10deg)
                auto q = f.semanticPose.GetRotation(role);
                if (q.Status != SemanticPoseRoleStatus::Found) return {false,false,"missing role"};
                float ang = SemanticPoseQuatAngleDegrees(*q.LocalDelta, QDeg(10.0f, glm::vec3(0,0,1)));
                if (ang > 1e-3f) return {false,false,"did not receive previous stage output"};
                f.semanticPose.SetRotation(role, QDeg(25.0f, glm::vec3(0,0,1)));
                return {true,false,"ik"};
            }));
        pipeline.SetStage(TraceStage(PosePipelineStageId::Deformation, &trace));
        pipeline.SetStage(TraceStage(PosePipelineStageId::SecondaryMotion, &trace));
        pipeline.SetStage(TraceStage(PosePipelineStageId::Attachments, &trace));
        pipeline.SetStage(std::make_shared<FunctionPosePipelineStage>(PosePipelineStageId::FinalPose, "final",
            [&](PosePipelineFrame& f) -> PosePipelineStageResult {
                trace.push_back(PosePipelineStageId::FinalPose);
                auto q = f.semanticPose.GetRotation(role);
                if (q.Status != SemanticPoseRoleStatus::Found) return {false,false,"missing"};
                float ang = SemanticPoseQuatAngleDegrees(*q.LocalDelta, QDeg(25.0f, glm::vec3(0,0,1)));
                if (ang > 1e-3f) return {false,false,"final did not receive ik output"};
                return {true,false,"final"};
            }));

        pipeline.SetStageEnabled(PosePipelineStageId::ArtisticModifiers, false);
        pipeline.SetStageEnabled(PosePipelineStageId::Deformation, false);
        pipeline.SetStageEnabled(PosePipelineStageId::SecondaryMotion, false);
        pipeline.SetStageEnabled(PosePipelineStageId::Attachments, false);

        auto r = pipeline.Execute(MakeFrame());
        c.Check(r.Ok && r.Completed, "ok/completed");
        std::vector<PosePipelineStageId> expectedTrace = {
            PosePipelineStageId::SourcesLayers,
            PosePipelineStageId::IKConstraints,
            PosePipelineStageId::FinalPose
        };
        c.Check(trace == expectedTrace, "only active stages executed in fixed order");
        c.Check(r.StageSkipped(PosePipelineStageId::ArtisticModifiers), "artistic skipped");
        c.Check(r.StageSkipped(PosePipelineStageId::Deformation), "deformation skipped");
        c.Check(r.StageSkipped(PosePipelineStageId::SecondaryMotion), "secondary skipped");
        c.Check(r.StageSkipped(PosePipelineStageId::Attachments), "attachments skipped");
        auto q = r.Frame.semanticPose.GetRotation(role);
        c.Check(q.Status == SemanticPoseRoleStatus::Found, "role present");
        c.Check(std::fabs(SemanticPoseQuatAngleDegrees(*q.LocalDelta, QDeg(25.0f, glm::vec3(0,0,1)))) <= 1e-3f, "final value is IK stage output");
    }

    c.Section("Integration - real SemanticConstraints adapter as IK/Constraints stage");
    {
        PosePipeline pipeline;
        auto role = RK("Elbow", Laterality::Right);
        // Source stage sets an over-limit rotation.
        pipeline.SetStage(std::make_shared<FunctionPosePipelineStage>(PosePipelineStageId::SourcesLayers, "src",
            [&](PosePipelineFrame& f) -> PosePipelineStageResult {
                f.semanticPose.SetRotation(role, QDeg(90.0f, glm::vec3(1,0,0))); // 90deg
                return {true,false,"src"};
            }));

        SemanticConstraintSet constraints;
        AngularLimitConstraint limit;
        limit.Role = role;
        limit.Axis = glm::vec3(1,0,0);
        limit.MinDegrees = -45.0f;
        limit.MaxDegrees = 45.0f;
        limit.Weight = 1.0f;
        limit.Enabled = true;
        constraints.AngularLimits.push_back(limit);
        pipeline.SetStage(std::make_shared<SemanticConstraintsPosePipelineStage>(constraints));
        pipeline.SetStage(std::make_shared<FinalPosePipelineStage>());

        PosePipelineFrame input = MakeFrame();
        auto r = pipeline.Execute(input);
        c.Check(r.Ok && r.Completed, "ok");
        auto q = r.Frame.semanticPose.GetRotation(role);
        c.Check(q.Status == SemanticPoseRoleStatus::Found, "role present");
        float ang = SemanticPoseQuatAngleDegrees(*q.LocalDelta, QDeg(45.0f, glm::vec3(1,0,0)));
        c.Check(ang <= 1.5f, "constraint clamped to 45deg (real system)");
        // ensure it was clamped (not 90)
        float ang90 = SemanticPoseQuatAngleDegrees(*q.LocalDelta, QDeg(90.0f, glm::vec3(1,0,0)));
        c.Check(ang90 > 10.0f, "not left at 90deg");
    }

    c.Section("Integration - real MobilityController adapter as Sources/Layers stage (empty controller no-op)");
    {
        MobilityController mobility;
        // empty controller should be no-op (keep existing semantic pose)
        PosePipeline pipeline;
        pipeline.SetStage(std::make_shared<MobilityControllerPosePipelineStage>(&mobility, 0.016f));
        pipeline.SetStage(std::make_shared<FinalPosePipelineStage>());

        PosePipelineFrame input = MakeFrame();
        input.semanticPose.SetRotation(RK("Elbow", Laterality::Right), QDeg(12.0f, glm::vec3(0,0,1)));
        auto snap = input;
        auto r = pipeline.Execute(input);
        c.Check(r.Ok && r.Completed, "ok");
        auto q = r.Frame.semanticPose.GetRotation(RK("Elbow", Laterality::Right));
        auto qSnap = snap.semanticPose.GetRotation(RK("Elbow", Laterality::Right));
        c.Check(q.Status == SemanticPoseRoleStatus::Found && qSnap.Status == SemanticPoseRoleStatus::Found, "present");
        c.Check(std::fabs(SemanticPoseQuatAngleDegrees(*q.LocalDelta, *qSnap.LocalDelta)) <= 1e-5f, "empty controller keeps input pose");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed > 0 ? 1 : 0;
}
