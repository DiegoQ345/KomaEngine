#include "Pure/TestSupport.hpp"

#include "Animation/ClipSemanticMotionSource.hpp"
#include "Animation/ConstantSemanticMotionSource.hpp"
#include "Animation/MobilityController.hpp"
#include "Animation/SemanticPose.hpp"
#include "Rig/SemanticRole.hpp"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <limits>
#include <memory>

using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static SemanticRoleKey RK(const char* role, Laterality lat, std::optional<std::uint32_t> idx = std::nullopt)
{
    return SemanticRoleKey(SemanticRole(role), lat, idx);
}
static bool Near(float a, float b, float eps = 1e-4f) { return std::abs(a - b) <= eps; }

static MotionClip MakeSimpleClip()
{
    MotionClip clip;
    clip.Name = "test_clip";
    MotionFrame f0;
    f0.TimestampSeconds = 0.0;
    MotionJointSample j0;
    j0.Joint = RK("Elbow", Laterality::Left);
    j0.Rotation = glm::quat(1,0,0,0); // identity
    f0.Joints.push_back(j0);
    f0.Root = MotionRootSample{};
    f0.Root->Position = glm::vec3(0,0,0);
    clip.Frames.push_back(f0);

    MotionFrame f1;
    f1.TimestampSeconds = 1.0;
    MotionJointSample j1;
    j1.Joint = RK("Elbow", Laterality::Left);
    j1.Rotation = glm::normalize(glm::angleAxis(glm::radians(90.0f), glm::vec3(0,0,1)));
    f1.Joints.push_back(j1);
    f1.Root = MotionRootSample{};
    f1.Root->Position = glm::vec3(10,0,0);
    clip.Frames.push_back(f1);
    return clip;
}

class FailingSource final : public ISemanticMotionSource
{
public:
    explicit FailingSource(std::string id) : m_Id(std::move(id)) {}
    const char* GetSourceId() const override { return m_Id.c_str(); }
    SemanticMotionSourceResult Evaluate(double) const override
    {
        SemanticMotionSourceResult r;
        r.Error = SemanticMotionSourceError::EvaluationFailed;
        r.Message = "boom";
        return r;
    }
private:
    std::string m_Id;
};

// Third source for extensibility test (no changes to MobilityController required)
class OffsetConstantSource final : public ISemanticMotionSource
{
public:
    OffsetConstantSource(std::string id, SemanticRoleKey key, glm::quat q)
        : m_Id(std::move(id)), m_Key(std::move(key)), m_Q(q) {}
    const char* GetSourceId() const override { return m_Id.c_str(); }
    SemanticMotionSourceResult Evaluate(double t) const override
    {
        SemanticMotionSourceResult r;
        if (!std::isfinite(t)) { r.Error = SemanticMotionSourceError::InvalidTime; r.Message="bad time"; return r; }
        r.Pose.SetRotation(m_Key, m_Q);
        r.Error = SemanticMotionSourceError::None;
        return r;
    }
private:
    std::string m_Id;
    SemanticRoleKey m_Key;
    glm::quat m_Q;
};

int main()
{
    PureTest::Checks c;

    c.Section("08-159 interface: deterministic evaluation / invalid time");
    {
        SemanticPose p;
        p.SetRotation(RK("Hip", Laterality::Left), glm::quat(1,0,0,0));
        ConstantSemanticMotionSource src("const", p);
        auto a = src.Evaluate(0.25);
        auto b = src.Evaluate(0.25);
        c.Check(a.Ok() && b.Ok(), "ok");
        c.Check(a.Pose.HasRotation(RK("Hip", Laterality::Left)), "has role");
        float ang = SemanticPoseQuatAngleDegrees(*a.Pose.GetRotation(RK("Hip", Laterality::Left)).LocalDelta,
                                                 *b.Pose.GetRotation(RK("Hip", Laterality::Left)).LocalDelta);
        c.Check(Near(ang, 0.0f, 0.001f), "deterministic");

        auto bad = src.Evaluate(std::numeric_limits<double>::quiet_NaN());
        c.Check(!bad.Ok(), "invalid time rejected");
    }

    c.Section("08-159 clip source uses existing MotionClip data");
    {
        ClipSemanticMotionSource clipSrc("clip", MakeSimpleClip());
        auto r0 = clipSrc.Evaluate(0.0);
        auto r1 = clipSrc.Evaluate(1.0);
        auto rMid = clipSrc.Evaluate(0.5);
        c.Check(r0.Ok() && r1.Ok() && rMid.Ok(), "evaluations ok");
        auto q0 = r0.Pose.GetRotation(RK("Elbow", Laterality::Left));
        auto q1 = r1.Pose.GetRotation(RK("Elbow", Laterality::Left));
        auto qMid = rMid.Pose.GetRotation(RK("Elbow", Laterality::Left));
        c.Check(q0.Status == SemanticPoseRoleStatus::Found, "t0 found");
        c.Check(q1.Status == SemanticPoseRoleStatus::Found, "t1 found");
        c.Check(qMid.Status == SemanticPoseRoleStatus::Found, "tmid found");
        float angMid = SemanticPoseQuatAngleDegrees(*qMid.LocalDelta, glm::quat(1,0,0,0));
        c.Check(Near(angMid, 45.0f, 0.5f), "clip sampled midpoint ~45deg");
        c.Check(rMid.Pose.Root().HasPosition && Near(rMid.Pose.Root().Position.x, 5.0f, 0.01f), "root lerp");
    }

    c.Section("08-159 acceptance: clip + constant mixed 50/50 = expected");
    {
        // Clip at t=0 gives identity elbow. Constant gives 90deg. 50/50 => 45deg.
        auto clip = std::make_shared<ClipSemanticMotionSource>("clip", MakeSimpleClip());
        SemanticPose constPose;
        constPose.SetRotation(RK("Elbow", Laterality::Left), glm::normalize(glm::angleAxis(glm::radians(90.0f), glm::vec3(0,0,1))));
        constPose.SetRootPosition(glm::vec3(10,0,0));
        auto constant = std::make_shared<ConstantSemanticMotionSource>("const", constPose);

        MobilityController ctrl;
        c.Check(ctrl.AddSource("clip", clip, 0.5f, 0, true), "add clip");
        c.Check(ctrl.AddSource("const", constant, 0.5f, 0, true), "add const");

        auto out = ctrl.Evaluate(0.0); // clip at 0 => identity
        c.Check(out.Ok, "evaluate ok");
        auto q = out.Pose.GetRotation(RK("Elbow", Laterality::Left));
        c.Check(q.Status == SemanticPoseRoleStatus::Found, "role present");
        float ang = SemanticPoseQuatAngleDegrees(*q.LocalDelta, glm::quat(1,0,0,0));
        c.Check(Near(ang, 45.0f, 0.5f), "50/50 blend => 45deg");

        c.Check(out.Pose.Root().HasPosition, "root pos present");
        c.Check(Near(out.Pose.Root().Position.x, 5.0f, 0.01f), "root pos blended 50/50");

        // Determinism
        auto out2 = ctrl.Evaluate(0.0);
        float ang2 = SemanticPoseQuatAngleDegrees(*out2.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, *q.LocalDelta);
        c.Check(Near(ang2, 0.0f, 0.001f), "deterministic");
    }

    c.Section("08-159 weights: 0 / 1 / different / invalid");
    {
        auto clip = std::make_shared<ClipSemanticMotionSource>("clip", MakeSimpleClip()); // t=0 => identity
        SemanticPose constPose;
        constPose.SetRotation(RK("Elbow", Laterality::Left), glm::normalize(glm::angleAxis(glm::radians(90.0f), glm::vec3(0,0,1))));
        auto constant = std::make_shared<ConstantSemanticMotionSource>("const", constPose);

        MobilityController c0;
        c0.AddSource("clip", clip, 1.0f, 0, true);
        c0.AddSource("const", constant, 0.0f, 0, true);
        auto r0 = c0.Evaluate(0.0);
        c.Check(r0.Ok, "ok");
        float ang0 = SemanticPoseQuatAngleDegrees(*r0.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, glm::quat(1,0,0,0));
        c.Check(Near(ang0, 0.0f, 0.5f), "weight 0 => no contribution");

        MobilityController c1;
        c1.AddSource("clip", clip, 0.0f, 0, true);
        c1.AddSource("const", constant, 1.0f, 0, true);
        auto r1 = c1.Evaluate(0.0);
        float ang1 = SemanticPoseQuatAngleDegrees(*r1.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta,
                                                  glm::normalize(glm::angleAxis(glm::radians(90.0f), glm::vec3(0,0,1))));
        c.Check(Near(ang1, 0.0f, 0.5f), "weight 1 => determines result");

        MobilityController c2;
        c2.AddSource("clip", clip, 1.0f, 0, true);
        c2.AddSource("const", constant, 3.0f, 0, true);
        auto r2 = c2.Evaluate(0.0);
        float ang2 = SemanticPoseQuatAngleDegrees(*r2.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, glm::quat(1,0,0,0));
        c.Check(Near(ang2, 67.5f, 0.8f), "weights 1:3 => 67.5deg");

        MobilityController bad;
        c.Check(!bad.AddSource("badneg", clip, -1.0f, 0, true), "negative weight rejected");
        c.Check(!bad.AddSource("badnan", clip, std::numeric_limits<float>::quiet_NaN(), 0, true), "nan weight rejected");
        c.Check(!bad.AddSource("badinf", clip, std::numeric_limits<float>::infinity(), 0, true), "inf weight rejected");
    }

    c.Section("08-159 all disabled / all zero weight");
    {
        auto clip = std::make_shared<ClipSemanticMotionSource>("clip", MakeSimpleClip());
        MobilityController ctrl;
        ctrl.AddSource("clip", clip, 1.0f, 0, false);
        auto r = ctrl.Evaluate(0.0);
        c.Check(r.Ok, "no hard error");
        c.Check(!r.Pose.HasRotation(RK("Elbow", Laterality::Left)), "no pose contribution when disabled");

        MobilityController ctrl2;
        ctrl2.AddSource("clip", clip, 0.0f, 0, true);
        auto r2 = ctrl2.Evaluate(0.0);
        c.Check(!r2.Pose.HasRotation(RK("Elbow", Laterality::Left)), "all zero weight => no contribution");
    }

    c.Section("08-159 layers: same-layer mix and different-layer override order");
    {
        // Layer 0: identity elbow. Layer 1: 90deg elbow. Layer composition => layer 1 overrides.
        auto clip = std::make_shared<ClipSemanticMotionSource>("clip", MakeSimpleClip()); // identity at t=0
        SemanticPose p90;
        p90.SetRotation(RK("Elbow", Laterality::Left), glm::normalize(glm::angleAxis(glm::radians(90.0f), glm::vec3(0,0,1))));
        auto c90 = std::make_shared<ConstantSemanticMotionSource>("c90", p90);

        MobilityController ctrl;
        ctrl.AddSource("base", clip, 1.0f, 0, true);
        ctrl.AddSource("override", c90, 1.0f, 1, true);
        auto r = ctrl.Evaluate(0.0);
        c.Check(r.Ok, "ok");
        float ang = SemanticPoseQuatAngleDegrees(*r.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta,
                                                 glm::normalize(glm::angleAxis(glm::radians(90.0f), glm::vec3(0,0,1))));
        c.Check(Near(ang, 0.0f, 0.5f), "higher layer overrides role");

        // Disable override layer source => base remains
        ctrl.SetEnabled("override", false);
        auto r2 = ctrl.Evaluate(0.0);
        float ang2 = SemanticPoseQuatAngleDegrees(*r2.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, glm::quat(1,0,0,0));
        c.Check(Near(ang2, 0.0f, 0.5f), "disabled layer source falls back to base");
    }

    c.Section("08-159 extensibility: third source without modifying MobilityController");
    {
        auto clip = std::make_shared<ClipSemanticMotionSource>("clip", MakeSimpleClip());
        SemanticPose constPose;
        constPose.SetRotation(RK("Elbow", Laterality::Left), glm::normalize(glm::angleAxis(glm::radians(90.0f), glm::vec3(0,0,1))));
        auto constant = std::make_shared<ConstantSemanticMotionSource>("const", constPose);

        auto third = std::make_shared<OffsetConstantSource>(
            "third", RK("Shoulder", Laterality::Left),
            glm::normalize(glm::angleAxis(glm::radians(30.0f), glm::vec3(1,0,0))));

        MobilityController ctrl;
        ctrl.AddSource("clip", clip, 0.5f, 0, true);
        ctrl.AddSource("const", constant, 0.5f, 0, true);
        ctrl.AddSource("third", third, 1.0f, 1, true); // different layer, no controller change

        auto r = ctrl.Evaluate(0.0);
        c.Check(r.Ok, "ok");
        c.Check(r.Pose.HasRotation(RK("Elbow", Laterality::Left)), "mixed role present");
        c.Check(r.Pose.HasRotation(RK("Shoulder", Laterality::Left)), "third source role present");
        float shoulderAng = SemanticPoseQuatAngleDegrees(*r.Pose.GetRotation(RK("Shoulder", Laterality::Left)).LocalDelta,
                                                         glm::normalize(glm::angleAxis(glm::radians(30.0f), glm::vec3(1,0,0))));
        c.Check(Near(shoulderAng, 0.0f, 0.5f), "third source value preserved");
    }

    c.Section("08-159 invalid source does not corrupt controller");
    {
        auto good = std::make_shared<ConstantSemanticMotionSource>("good", []{
            SemanticPose p; p.SetRotation(RK("Hip", Laterality::Right), glm::quat(1,0,0,0)); return p; }());
        auto bad = std::make_shared<FailingSource>("bad");

        MobilityController ctrl;
        ctrl.AddSource("bad", bad, 1.0f, 0, true);
        ctrl.AddSource("good", good, 1.0f, 0, true);
        auto r = ctrl.Evaluate(0.0);
        c.Check(!r.Ok, "reports error");
        c.Check(r.Pose.HasRotation(RK("Hip", Laterality::Right)), "good source still contributed");
        // controller still usable
        auto r2 = ctrl.Evaluate(1.0);
        c.Check(r2.Pose.HasRotation(RK("Hip", Laterality::Right)), "controller still usable");
    }

    c.Section("08-159 isolation: evaluation does not mutate source data");
    {
        SemanticPose constPose;
        constPose.SetRotation(RK("Knee", Laterality::Left), glm::normalize(glm::angleAxis(glm::radians(30.0f), glm::vec3(1,0,0))));
        auto constant = std::make_shared<ConstantSemanticMotionSource>("const", constPose);
        MobilityController ctrl;
        ctrl.AddSource("const", constant, 1.0f, 0, true);
        auto r = ctrl.Evaluate(0.0);
        // mutate result
        r.Pose.SetRotation(RK("Knee", Laterality::Left), glm::quat(1,0,0,0));
        auto r2 = ctrl.Evaluate(0.0);
        float ang = SemanticPoseQuatAngleDegrees(*r2.Pose.GetRotation(RK("Knee", Laterality::Left)).LocalDelta,
                                                 glm::normalize(glm::angleAxis(glm::radians(30.0f), glm::vec3(1,0,0))));
        c.Check(Near(ang, 0.0f, 0.001f), "source/original not mutated");

        // original pose unchanged
        float angOrig = SemanticPoseQuatAngleDegrees(*constPose.GetRotation(RK("Knee", Laterality::Left)).LocalDelta,
                                                     glm::normalize(glm::angleAxis(glm::radians(30.0f), glm::vec3(1,0,0))));
        c.Check(Near(angOrig, 0.0f, 0.001f), "original pose object unchanged");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
