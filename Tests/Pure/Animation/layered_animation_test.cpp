#include "Pure/TestSupport.hpp"

#include "Animation/AnimationBlender.hpp"
#include "Animation/ConstantSemanticMotionSource.hpp"
#include "Animation/MobilityController.hpp"
#include "Animation/SemanticBodyMask.hpp"
#include "Animation/SemanticPose.hpp"
#include "Rig/SemanticRole.hpp"

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>
#include <cmath>

using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static SemanticRoleKey RK(const char* role, Laterality lat, std::optional<std::uint32_t> idx = std::nullopt)
{
    return SemanticRoleKey(SemanticRole(role), lat, idx);
}
static bool Near(float a, float b, float eps = 1e-2f) { return std::abs(a-b) <= eps; }
static glm::quat QId() { return glm::quat(1,0,0,0); }
static glm::quat QAxisDeg(float deg, glm::vec3 axis) { return glm::normalize(glm::angleAxis(glm::radians(deg), glm::normalize(axis))); }
static float Deg(const glm::quat& a, const glm::quat& b = QId()) { return SemanticPoseQuatAngleDegrees(a,b); }

static SemanticPose MakeFullBodyPose(float elbowDeg)
{
    SemanticPose p;
    // base full body (simple representative set)
    p.SetRotation(RK("Hip", Laterality::Left), QAxisDeg(10.0f,{1,0,0}));
    p.SetRotation(RK("Knee", Laterality::Left), QAxisDeg(20.0f,{1,0,0}));
    p.SetRotation(RK("Ankle", Laterality::Left), QAxisDeg(5.0f,{1,0,0}));
    p.SetRotation(RK("Hip", Laterality::Right), QAxisDeg(-10.0f,{1,0,0}));
    p.SetRotation(RK("Knee", Laterality::Right), QAxisDeg(15.0f,{1,0,0}));
    p.SetRotation(RK("Ankle", Laterality::Right), QAxisDeg(-5.0f,{1,0,0}));
    p.SetRotation(RK("Spine", Laterality::Center), QAxisDeg(3.0f,{0,1,0}));
    p.SetRotation(RK("Head", Laterality::Center), QAxisDeg(2.0f,{0,1,0}));
    p.SetRotation(RK("Shoulder", Laterality::Left), QAxisDeg(15.0f,{0,0,1}));
    p.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(elbowDeg,{0,0,1}));
    p.SetRotation(RK("Wrist", Laterality::Left), QAxisDeg(1.0f,{0,0,1}));
    p.SetRotation(RK("Shoulder", Laterality::Right), QAxisDeg(-15.0f,{0,0,1}));
    p.SetRotation(RK("Elbow", Laterality::Right), QAxisDeg(-elbowDeg,{0,0,1}));
    p.SetRotation(RK("Wrist", Laterality::Right), QAxisDeg(-1.0f,{0,0,1}));
    p.SetRootPosition(glm::vec3(0,1,0));
    p.SetRootRotation(QAxisDeg(0.0f,{0,1,0}));
    return p;
}

int main()
{
    PureTest::Checks c;

    c.Section("A - Override 50/50 (elbow 0 -> 90 = 45)");
    {
        SemanticPose base; base.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(0.0f,{0,0,1}));
        SemanticPose layer; layer.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(90.0f,{0,0,1}));
        auto out = BlendSemanticPoseOverride(base, layer, 0.5f, SemanticBodyMask::FullBody());
        auto q = out.GetRotation(RK("Elbow", Laterality::Left));
        c.Check(q.Status == SemanticPoseRoleStatus::Found, "found");
        c.Check(Near(Deg(*q.LocalDelta), 45.0f, 0.1f), "45 degrees");
    }

    c.Section("B - Right arm mask only affects right arm");
    {
        SemanticPose base = MakeFullBodyPose(0.0f);
        // layer tries to animate both arms and legs
        SemanticPose layer;
        layer.SetRotation(RK("Shoulder", Laterality::Right), QAxisDeg(80.0f,{0,0,1}));
        layer.SetRotation(RK("Elbow", Laterality::Right), QAxisDeg(90.0f,{0,0,1}));
        layer.SetRotation(RK("Wrist", Laterality::Right), QAxisDeg(30.0f,{0,0,1}));
        layer.SetRotation(RK("Shoulder", Laterality::Left), QAxisDeg(80.0f,{0,0,1}));
        layer.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(90.0f,{0,0,1}));
        layer.SetRotation(RK("Knee", Laterality::Left), QAxisDeg(99.0f,{1,0,0}));
        layer.SetRotation(RK("Knee", Laterality::Right), QAxisDeg(99.0f,{1,0,0}));
        layer.SetRotation(RK("Hip", Laterality::Left), QAxisDeg(99.0f,{1,0,0}));
        layer.SetRotation(RK("Spine", Laterality::Center), QAxisDeg(99.0f,{0,1,0}));
        layer.SetRotation(RK("Head", Laterality::Center), QAxisDeg(99.0f,{0,1,0}));

        auto mask = SemanticBodyMask::FromGroups({SemanticBodyGroup::RightArm});
        auto out = BlendSemanticPoseOverride(base, layer, 1.0f, mask);

        // right arm receives layer
        c.Check(Near(Deg(*out.GetRotation(RK("Shoulder",Laterality::Right)).LocalDelta, QAxisDeg(80.0f,{0,0,1})), 0.0f, 0.1f), "right shoulder overridden");
        c.Check(Near(Deg(*out.GetRotation(RK("Elbow",Laterality::Right)).LocalDelta, QAxisDeg(90.0f,{0,0,1})), 0.0f, 0.1f), "right elbow overridden");
        c.Check(Near(Deg(*out.GetRotation(RK("Wrist",Laterality::Right)).LocalDelta, QAxisDeg(30.0f,{0,0,1})), 0.0f, 0.1f), "right wrist overridden");

        // left arm keeps base
        c.Check(Near(Deg(*out.GetRotation(RK("Shoulder",Laterality::Left)).LocalDelta, *base.GetRotation(RK("Shoulder",Laterality::Left)).LocalDelta), 0.0f, 0.01f), "left shoulder unchanged");
        c.Check(Near(Deg(*out.GetRotation(RK("Elbow",Laterality::Left)).LocalDelta, *base.GetRotation(RK("Elbow",Laterality::Left)).LocalDelta), 0.0f, 0.01f), "left elbow unchanged");

        // legs/spine/head/pelvis/root keep base
        c.Check(Near(Deg(*out.GetRotation(RK("Knee",Laterality::Left)).LocalDelta, *base.GetRotation(RK("Knee",Laterality::Left)).LocalDelta), 0.0f, 0.01f), "left knee unchanged");
        c.Check(Near(Deg(*out.GetRotation(RK("Knee",Laterality::Right)).LocalDelta, *base.GetRotation(RK("Knee",Laterality::Right)).LocalDelta), 0.0f, 0.01f), "right knee unchanged");
        c.Check(Near(Deg(*out.GetRotation(RK("Hip",Laterality::Left)).LocalDelta, *base.GetRotation(RK("Hip",Laterality::Left)).LocalDelta), 0.0f, 0.01f), "hip unchanged");
        c.Check(Near(Deg(*out.GetRotation(RK("Spine",Laterality::Center)).LocalDelta, *base.GetRotation(RK("Spine",Laterality::Center)).LocalDelta), 0.0f, 0.01f), "spine unchanged");
        c.Check(Near(Deg(*out.GetRotation(RK("Head",Laterality::Center)).LocalDelta, *base.GetRotation(RK("Head",Laterality::Center)).LocalDelta), 0.0f, 0.01f), "head unchanged");
        c.Check(glm::length(out.Root().Position - base.Root().Position) < 0.001f, "root pos unchanged");
    }

    c.Section("C - Additive 50% (base 30 + delta 20*0.5 = 40)");
    {
        SemanticPose base; base.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(30.0f,{0,0,1}));
        SemanticPose add;  add.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(20.0f,{0,0,1})); // additive delta
        auto out = BlendSemanticPoseAdditive(base, add, 0.5f, SemanticBodyMask::FullBody());
        auto q = out.GetRotation(RK("Elbow", Laterality::Left));
        c.Check(q.Status == SemanticPoseRoleStatus::Found, "found");
        c.Check(Near(Deg(*q.LocalDelta), 40.0f, 0.15f), "40 degrees");
    }

    c.Section("D - Weight 0 and 1");
    {
        SemanticPose base; base.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(10.0f,{0,0,1}));
        SemanticPose layer; layer.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(90.0f,{0,0,1}));
        auto w0 = BlendSemanticPoseOverride(base, layer, 0.0f, SemanticBodyMask::FullBody());
        auto w1 = BlendSemanticPoseOverride(base, layer, 1.0f, SemanticBodyMask::FullBody());
        c.Check(Near(Deg(*w0.GetRotation(RK("Elbow",Laterality::Left)).LocalDelta), 10.0f, 0.01f), "weight 0 keeps base");
        c.Check(Near(Deg(*w1.GetRotation(RK("Elbow",Laterality::Left)).LocalDelta), 90.0f, 0.01f), "weight 1 full layer");
    }

    c.Section("E - Empty mask affects nothing");
    {
        SemanticPose base = MakeFullBodyPose(0.0f);
        SemanticPose layer; layer.SetRotation(RK("Elbow", Laterality::Right), QAxisDeg(90.0f,{0,0,1}));
        layer.SetRootPosition(glm::vec3(99,99,99));
        auto out = BlendSemanticPoseOverride(base, layer, 1.0f, SemanticBodyMask::Empty());
        c.Check(Near(Deg(*out.GetRotation(RK("Elbow",Laterality::Right)).LocalDelta, *base.GetRotation(RK("Elbow",Laterality::Right)).LocalDelta), 0.0f, 0.001f), "right elbow unchanged");
        c.Check(glm::length(out.Root().Position - base.Root().Position) < 0.001f, "root unchanged");
    }

    c.Section("F - Missing roles not invented");
    {
        SemanticPose base; base.SetRotation(RK("Knee", Laterality::Left), QAxisDeg(20.0f,{1,0,0}));
        SemanticPose layer; layer.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(90.0f,{0,0,1})); // no knee
        auto out = BlendSemanticPoseOverride(base, layer, 1.0f, SemanticBodyMask::FullBody());
        // knee should remain from base
        c.Check(out.HasRotation(RK("Knee",Laterality::Left)), "knee still present");
        c.Check(Near(Deg(*out.GetRotation(RK("Knee",Laterality::Left)).LocalDelta), 20.0f, 0.01f), "knee unchanged");
        // elbow added from layer (override)
        c.Check(out.HasRotation(RK("Elbow",Laterality::Left)), "elbow present");
        c.Check(Near(Deg(*out.GetRotation(RK("Elbow",Laterality::Left)).LocalDelta), 90.0f, 0.1f), "elbow from layer");
        // no phantom roles
        c.Check(!out.HasRotation(RK("Hip",Laterality::Right)), "no phantom hip");
    }

    c.Section("G - Determinism");
    {
        SemanticPose base = MakeFullBodyPose(10.0f);
        SemanticPose layer = MakeFullBodyPose(80.0f);
        auto m = SemanticBodyMask::FromGroups({SemanticBodyGroup::RightArm});
        auto a = BlendSemanticPoseOverride(base, layer, 0.33f, m);
        auto b = BlendSemanticPoseOverride(base, layer, 0.33f, m);
        bool same = true;
        for (const auto& r : a.GetRotations()) {
            auto rb = b.GetRotation(r.Key);
            if (rb.Status != SemanticPoseRoleStatus::Found) { same=false; break; }
            float d = Deg(r.LocalDelta, *rb.LocalDelta);
            if (d > 0.1f) { same=false; break; }
        }
        c.Check(same, "deterministic");
        c.Check(a.GetRotations().size() == b.GetRotations().size(), "same role count");
    }

    c.Section("H - No mutation");
    {
        SemanticPose base = MakeFullBodyPose(10.0f);
        SemanticPose layer = MakeFullBodyPose(80.0f);
        SemanticPose baseCopy = base;
        SemanticPose layerCopy = layer;
        auto out = BlendSemanticPoseOverride(base, layer, 0.7f, SemanticBodyMask::FromGroups({SemanticBodyGroup::LeftArm}));
        (void)out;
        auto cmpB = CompareSemanticPose(base, baseCopy);
        auto cmpL = CompareSemanticPose(layer, layerCopy);
        c.Check(cmpB.Ok && cmpB.Equivalent, "base not mutated");
        c.Check(cmpL.Ok && cmpL.Equivalent, "layer not mutated");
    }

    c.Section("I - Multiple layers (3 layers, known order)");
    {
        SemanticPose base; base.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(0.0f,{0,0,1}));
        SemanticPose l1; l1.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(100.0f,{0,0,1}));
        SemanticPose l2; l2.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(50.0f,{0,0,1}));
        // base -> l1 at 0.5 => 50, then l2 override at 0.2 => 50 + (50-50?) wait: 50 lerp to 50 = 50. Better use distinct values.
        SemanticPose l2b; l2b.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(0.0f,{0,0,1}));
        auto r1 = BlendSemanticPoseOverride(base, l1, 0.5f, SemanticBodyMask::FullBody()); // 50
        auto r2 = BlendSemanticPoseOverride(r1, l2b, 0.5f, SemanticBodyMask::FullBody()); // 25
        c.Check(Near(Deg(*r1.GetRotation(RK("Elbow",Laterality::Left)).LocalDelta), 50.0f, 0.1f), "layer1 50");
        c.Check(Near(Deg(*r2.GetRotation(RK("Elbow",Laterality::Left)).LocalDelta), 25.0f, 0.1f), "layer2 25");
    }

    c.Section("Acceptance - base full body clip + arm-only imported layer via MobilityController (Override)");
    {
        SemanticPose base = MakeFullBodyPose(0.0f);
        // second clip/source: only right arm animated
        SemanticPose armOnly;
        armOnly.SetRotation(RK("Shoulder", Laterality::Right), QAxisDeg(60.0f,{0,0,1}));
        armOnly.SetRotation(RK("Elbow", Laterality::Right), QAxisDeg(90.0f,{0,0,1}));
        armOnly.SetRotation(RK("Wrist", Laterality::Right), QAxisDeg(20.0f,{0,0,1}));

        MobilityController ctrl;
        auto sBase = std::make_shared<ConstantSemanticMotionSource>("base", base);
        auto sArm = std::make_shared<ConstantSemanticMotionSource>("arm", armOnly);
        c.Check(ctrl.AddSource("base", sBase, 1.0f, 0, true), "add base");
        c.Check(ctrl.AddSource("arm", sArm, 0.5f, 1, true), "add arm");
        c.Check(ctrl.SetMask("arm", SemanticBodyMask::FromGroups({SemanticBodyGroup::RightArm})), "set mask");
        c.Check(ctrl.SetMode("arm", SemanticBlendMode::Override), "set mode");

        auto res = ctrl.Evaluate(0.0);
        c.Check(res.Ok, "ok");
        // right elbow: 0 -> 90 at 0.5 = 45
        c.Check(Near(Deg(*res.Pose.GetRotation(RK("Elbow",Laterality::Right)).LocalDelta), 45.0f, 0.2f), "right elbow 45");
        // right shoulder  -15 -> 60 at 0.5
        float shoulderExpected = Deg(SlerpShortest(QAxisDeg(-15.0f,{0,0,1}), QAxisDeg(60.0f,{0,0,1}), 0.5f));
        c.Check(Near(Deg(*res.Pose.GetRotation(RK("Shoulder",Laterality::Right)).LocalDelta), shoulderExpected, 0.2f), "right shoulder blended");
        // left arm unchanged
        c.Check(Near(Deg(*res.Pose.GetRotation(RK("Elbow",Laterality::Left)).LocalDelta, *base.GetRotation(RK("Elbow",Laterality::Left)).LocalDelta), 0.0f, 0.01f), "left elbow unchanged");
        // legs unchanged
        c.Check(Near(Deg(*res.Pose.GetRotation(RK("Knee",Laterality::Left)).LocalDelta, *base.GetRotation(RK("Knee",Laterality::Left)).LocalDelta), 0.0f, 0.01f), "knee unchanged");
        c.Check(Near(Deg(*res.Pose.GetRotation(RK("Hip",Laterality::Right)).LocalDelta, *base.GetRotation(RK("Hip",Laterality::Right)).LocalDelta), 0.0f, 0.01f), "hip unchanged");
        // spine/head unchanged
        c.Check(Near(Deg(*res.Pose.GetRotation(RK("Spine",Laterality::Center)).LocalDelta, *base.GetRotation(RK("Spine",Laterality::Center)).LocalDelta), 0.0f, 0.01f), "spine unchanged");
        c.Check(Near(Deg(*res.Pose.GetRotation(RK("Head",Laterality::Center)).LocalDelta, *base.GetRotation(RK("Head",Laterality::Center)).LocalDelta), 0.0f, 0.01f), "head unchanged");
        // root unchanged (mask doesn't include root)
        c.Check(glm::length(res.Pose.Root().Position - base.Root().Position) < 0.001f, "root unchanged");
    }

    c.Section("Acceptance - Additive mode via MobilityController");
    {
        SemanticPose base; base.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(30.0f,{0,0,1}));
        SemanticPose add; add.SetRotation(RK("Elbow", Laterality::Left), QAxisDeg(20.0f,{0,0,1}));
        MobilityController ctrl;
        ctrl.AddSource("base", std::make_shared<ConstantSemanticMotionSource>("base", base), 1.0f, 0, true);
        ctrl.AddSource("add", std::make_shared<ConstantSemanticMotionSource>("add", add), 0.5f, 1, true);
        ctrl.SetMode("add", SemanticBlendMode::Additive);
        ctrl.SetMask("add", SemanticBodyMask::FullBody());
        auto res = ctrl.Evaluate(1.0);
        c.Check(res.Ok, "ok");
        c.Check(Near(Deg(*res.Pose.GetRotation(RK("Elbow",Laterality::Left)).LocalDelta), 40.0f, 0.2f), "additive 40 deg");
    }

    c.Section("Mask queries / group rules");
    {
        auto arm = SemanticBodyMask::FromGroups({SemanticBodyGroup::RightArm});
        c.Check(arm.AllowsRole(RK("Elbow", Laterality::Right)), "right elbow allowed");
        c.Check(!arm.AllowsRole(RK("Elbow", Laterality::Left)), "left elbow denied");
        c.Check(!arm.AllowsRole(RK("Knee", Laterality::Right)), "right knee denied");
        c.Check(!arm.IncludesRootPosition(), "root pos not included");
        auto full = SemanticBodyMask::FullBody();
        c.Check(full.AllowsRole(RK("Knee", Laterality::Left)), "full allows all");
        auto empty = SemanticBodyMask::Empty();
        c.Check(!empty.AllowsRole(RK("Elbow", Laterality::Left)), "empty denies");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
