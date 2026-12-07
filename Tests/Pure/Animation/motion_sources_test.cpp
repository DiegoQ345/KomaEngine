#include "Pure/TestSupport.hpp"

#include "Animation/ConstantSemanticMotionSource.hpp"
#include "Animation/ImportedMotionSource.hpp"
#include "Animation/ManualMotionSource.hpp"
#include "Animation/MobilityController.hpp"
#include "Animation/ProceduralMotionSource.hpp"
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
static bool Near(float a, float b, float eps = 1e-3f) { return std::abs(a-b) <= eps; }
static glm::quat QId(){ return glm::quat(1,0,0,0); }
static glm::quat QAxisDeg(float deg, glm::vec3 axis){ return glm::normalize(glm::angleAxis(glm::radians(deg), glm::normalize(axis))); }

static MotionClip MakeRotationClip()
{
    MotionClip clip;
    clip.Name = "rot";
    clip.Capabilities.HasTimestamps = true;
    clip.Capabilities.HasJointRotations = true;
    MotionFrame f0; f0.TimestampSeconds = 0.0;
    MotionJointSample j0; j0.Joint = RK("Elbow", Laterality::Left); j0.Rotation = QId();
    f0.Joints.push_back(j0);
    clip.Frames.push_back(f0);

    MotionFrame f1; f1.TimestampSeconds = 1.0;
    MotionJointSample j1; j1.Joint = RK("Elbow", Laterality::Left); j1.Rotation = QAxisDeg(90.0f, {0,0,1});
    f1.Joints.push_back(j1);
    clip.Frames.push_back(f1);
    return clip;
}

static MotionClip MakePositionClip()
{
    // Simple arm: shoulder fixed, elbow moves so forearm direction changes.
    MotionClip clip;
    clip.Name = "pos";
    clip.Capabilities.HasTimestamps = true;
    clip.Capabilities.HasJointPositions = true;

    auto makeFrame = [&](double t, glm::vec3 elbow, glm::vec3 wrist){
        MotionFrame f; f.TimestampSeconds = t;
        MotionJointSample s; s.Joint = RK("Shoulder", Laterality::Left); s.Position = glm::vec3(0,2,0); f.Joints.push_back(s);
        MotionJointSample e; e.Joint = RK("Elbow", Laterality::Left); e.Position = elbow; f.Joints.push_back(e);
        MotionJointSample w; w.Joint = RK("Wrist", Laterality::Left); w.Position = wrist; f.Joints.push_back(w);
        clip.Frames.push_back(f);
    };
    // frame 0: arm straight down
    makeFrame(0.0, glm::vec3(0,1,0), glm::vec3(0,0,0));
    // frame 1: elbow forward (forearm points +Z)
    makeFrame(1.0, glm::vec3(0,1,0), glm::vec3(0,1,1));
    return clip;
}

int main()
{
    PureTest::Checks c;

    c.Section("08-160 ImportedMotionSource (rotation path, 08-152 reuse)");
    {
        ImportedMotionSourceConfig cfg;
        cfg.Path = ImportedMotionPath::Rotation;
        const std::string key = ImportedMotionSource::RoleKeyString(RK("Elbow", Laterality::Left));
        cfg.TargetReferenceLocalRotationsByRole[key] = QId();
        cfg.SourceReferenceLocalRotationsByRole[key] = QId();

        ImportedMotionSource src("clip-rot", MakeRotationClip(), cfg);
        auto r0 = src.Evaluate(0.0);
        auto r1 = src.Evaluate(1.0);
        auto rm = src.Evaluate(0.5);
        c.Check(r0.Ok() && r1.Ok() && rm.Ok(), "evaluations ok");
        auto q0 = r0.Pose.GetRotation(RK("Elbow", Laterality::Left));
        auto q1 = r1.Pose.GetRotation(RK("Elbow", Laterality::Left));
        auto qm = rm.Pose.GetRotation(RK("Elbow", Laterality::Left));
        c.Check(q0.Status == SemanticPoseRoleStatus::Found, "t0 found");
        c.Check(q1.Status == SemanticPoseRoleStatus::Found, "t1 found");
        c.Check(qm.Status == SemanticPoseRoleStatus::Found, "tmid found");
        float ang0 = SemanticPoseQuatAngleDegrees(*q0.LocalDelta, QId());
        float ang1 = SemanticPoseQuatAngleDegrees(*q1.LocalDelta, QAxisDeg(90.0f,{0,0,1}));
        float angm = SemanticPoseQuatAngleDegrees(*qm.LocalDelta, QId());
        c.Check(Near(ang0,0.0f,0.5f), "t0 identity");
        c.Check(Near(ang1,0.0f,0.5f), "t1 = 90deg");
        c.Check(Near(angm,45.0f,1.0f), "mid ~45deg");

        // determinism
        auto rm2 = src.Evaluate(0.5);
        float d = SemanticPoseQuatAngleDegrees(*rm.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta,
                                               *rm2.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta);
        c.Check(Near(d,0.0f,0.001f), "deterministic");

        // irregular/outside range clamp
        auto rNeg = src.Evaluate(-1.0);
        auto rBig = src.Evaluate(99.0);
        c.Check(rNeg.Ok() && rBig.Ok(), "out of range clamped ok");
        float aNeg = SemanticPoseQuatAngleDegrees(*rNeg.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, QId());
        float aBig = SemanticPoseQuatAngleDegrees(*rBig.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, QAxisDeg(90.0f,{0,0,1}));
        c.Check(Near(aNeg,0.0f,0.5f), "clamp to first");
        c.Check(Near(aBig,0.0f,0.5f), "clamp to last");

        // original clip not modified
        c.Check(src.GetClip().Frames.size() == 2, "clip intact");
        c.Check(Near(src.GetClip().Frames[1].Joints[0].Rotation->w, QAxisDeg(90,{0,0,1}).w, 0.01f), "clip data intact");
    }

    c.Section("08-160 ImportedMotionSource (position path, 08-153 reuse)");
    {
        ImportedMotionSourceConfig cfg;
        cfg.Path = ImportedMotionPath::Position;
        ImportedMotionPositionRoleConfig pc;
        pc.Role = RK("Elbow", Laterality::Left);
        pc.ChildRole = RK("Wrist", Laterality::Left);
        pc.HasSecondary = false;
        // reference: arm straight down
        pc.ReferencePosition = glm::vec3(0,1,0); // elbow
        pc.ReferenceChildPosition = glm::vec3(0,0,0); // wrist
        pc.TargetReferenceLocalRotation = QId();
        pc.TargetReferenceGlobalRotation = QId();
        pc.ParentPoseGlobalRotation = QId();
        cfg.PositionRoles.push_back(pc);

        ImportedMotionSource src("clip-pos", MakePositionClip(), cfg);
        auto r0 = src.Evaluate(0.0);
        auto r1 = src.Evaluate(1.0);
        c.Check(r0.Ok(), "pos t0 ok");
        c.Check(r1.Ok(), "pos t1 ok");
        auto q0 = r0.Pose.GetRotation(RK("Elbow", Laterality::Left));
        auto q1 = r1.Pose.GetRotation(RK("Elbow", Laterality::Left));
        c.Check(q0.Status == SemanticPoseRoleStatus::Found, "t0 role found");
        c.Check(q1.Status == SemanticPoseRoleStatus::Found, "t1 role found");
        // t0 matches reference direction => near identity
        float ang0 = SemanticPoseQuatAngleDegrees(*q0.LocalDelta, QId());
        c.Check(Near(ang0, 0.0f, 2.0f), "t0 near reference");
        // t1 direction changed 90deg (down -> forward), delta should be non-identity
        float ang1 = SemanticPoseQuatAngleDegrees(*q1.LocalDelta, QId());
        c.Check(ang1 > 30.0f, "t1 changed orientation");

        auto r1b = src.Evaluate(1.0);
        float det = SemanticPoseQuatAngleDegrees(*r1.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta,
                                                 *r1b.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta);
        c.Check(Near(det,0.0f,0.001f), "deterministic");
    }

    c.Section("08-160 ProceduralMotionSource: oscillation, determinism, params");
    {
        ProceduralOscillationConfig cfg;
        cfg.Role = RK("Elbow", Laterality::Left);
        cfg.AmplitudeRadians = glm::radians(30.0f);
        cfg.FrequencyHz = 1.0f;
        cfg.PhaseRadians = 0.0f;
        cfg.AxisLocal = glm::vec3(1,0,0);
        cfg.Enabled = true;
        ProceduralMotionSource src("proc", cfg);

        auto r0 = src.Evaluate(0.0);
        auto r025 = src.Evaluate(0.25); // sin(pi/2)=1 => amplitude
        auto r05 = src.Evaluate(0.5);   // sin(pi)=0
        c.Check(r0.Ok() && r025.Ok() && r05.Ok(), "ok");
        float a0 = SemanticPoseQuatAngleDegrees(*r0.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, QId());
        float a25 = SemanticPoseQuatAngleDegrees(*r025.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, QId());
        float a05 = SemanticPoseQuatAngleDegrees(*r05.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, QId());
        c.Check(Near(a0, 0.0f, 0.1f), "t=0 angle 0");
        c.Check(Near(a25, 30.0f, 0.2f), "t=0.25 amplitude 30deg");
        c.Check(Near(a05, 0.0f, 0.2f), "t=0.5 back to 0");

        // deterministic
        auto r025b = src.Evaluate(0.25);
        float det = SemanticPoseQuatAngleDegrees(*r025.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta,
                                                 *r025b.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta);
        c.Check(Near(det,0.0f,0.001f), "deterministic");

        // frequency change
        ProceduralOscillationConfig cfg2 = cfg; cfg2.FrequencyHz = 2.0f;
        ProceduralMotionSource src2("proc2", cfg2);
        auto r0125 = src2.Evaluate(0.125); // 2Hz => sin(2*pi*2*0.125)=sin(pi/2)=1
        float a0125 = SemanticPoseQuatAngleDegrees(*r0125.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, QId());
        c.Check(Near(a0125, 30.0f, 0.2f), "frequency affects timing");

        // phase
        ProceduralOscillationConfig cfg3 = cfg; cfg3.PhaseRadians = 1.5707963267948966f; // pi/2
        ProceduralMotionSource src3("proc3", cfg3);
        auto rp = src3.Evaluate(0.0); // sin(pi/2)=1
        float ap = SemanticPoseQuatAngleDegrees(*rp.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, QId());
        c.Check(Near(ap,30.0f,0.2f), "phase works");

        // disabled
        ProceduralOscillationConfig cfg4 = cfg; cfg4.Enabled = false;
        ProceduralMotionSource src4("proc4", cfg4);
        auto rd = src4.Evaluate(0.25);
        c.Check(rd.Ok(), "disabled ok");
        c.Check(!rd.Pose.HasRotation(RK("Elbow", Laterality::Left)), "disabled contributes nothing");

        // invalid params
        ProceduralOscillationConfig bad = cfg; bad.FrequencyHz = -1.0f;
        ProceduralMotionSource srcBad("bad", bad);
        c.Check(!srcBad.Evaluate(0.0).Ok(), "negative frequency rejected");
        ProceduralOscillationConfig bad2 = cfg; bad2.AxisLocal = glm::vec3(0,0,0);
        ProceduralMotionSource srcBad2("bad2", bad2);
        c.Check(!srcBad2.Evaluate(0.0).Ok(), "zero axis rejected");
    }

    c.Section("08-160 Procedural registered in MobilityController (no controller change)");
    {
        ProceduralOscillationConfig cfg;
        cfg.Role = RK("Elbow", Laterality::Left);
        cfg.AmplitudeRadians = glm::radians(30.0f);
        cfg.FrequencyHz = 1.0f;
        cfg.PhaseRadians = 0.0f;
        cfg.AxisLocal = glm::vec3(1,0,0);
        auto proc = std::make_shared<ProceduralMotionSource>("proc", cfg);

        MobilityController ctrl;
        c.Check(ctrl.AddSource("proc", proc, 1.0f, 0, true), "registered");

        auto r = ctrl.Evaluate(0.25);
        c.Check(r.Ok, "controller evaluate ok");
        c.Check(r.Pose.HasRotation(RK("Elbow", Laterality::Left)), "elbow present");
        float ang = SemanticPoseQuatAngleDegrees(*r.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, QId());
        c.Check(Near(ang, 30.0f, 0.3f), "elbow oscillation visible");

        // other roles not changed accidentally
        c.Check(r.Pose.GetRotations().size() == 1, "only elbow");

        // reproducible
        auto r2 = ctrl.Evaluate(0.25);
        float det = SemanticPoseQuatAngleDegrees(*r.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta,
                                                 *r2.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta);
        c.Check(Near(det,0.0f,0.001f), "reproducible");

        // disable
        c.Check(ctrl.SetEnabled("proc", false), "disable");
        auto r3 = ctrl.Evaluate(0.25);
        c.Check(!r3.Pose.HasRotation(RK("Elbow", Laterality::Left)), "disabled removes contribution");

        // coexist with another source (layer blend) without changing controller
        MobilityController ctrl2;
        ctrl2.AddSource("proc", proc, 0.5f, 0, true);
        SemanticPose constPose;
        constPose.SetRotation(RK("Elbow", Laterality::Left), QId());
        ctrl2.AddSource("const", std::make_shared<ConstantSemanticMotionSource>("const", constPose), 0.5f, 0, true);
        auto r4 = ctrl2.Evaluate(0.25);
        c.Check(r4.Ok, "mixed ok");
        float angMix = SemanticPoseQuatAngleDegrees(*r4.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, QId());
        c.Check(Near(angMix, 15.0f, 0.5f), "mixed 50/50 with constant identity => half amplitude");
    }

    c.Section("08-160 ManualMotionSource: set/get/reset/has/evaluate");
    {
        ManualMotionSource src("manual");
        auto qElbow = QAxisDeg(25.0f, {1,0,0});
        std::string err;
        c.Check(src.SetRoleRotation(RK("Elbow", Laterality::Left), qElbow, &err), "set elbow");
        c.Check(src.HasRole(RK("Elbow", Laterality::Left)), "has role");
        auto got = src.GetRoleRotation(RK("Elbow", Laterality::Left));
        c.Check(got.has_value(), "get role");
        float ang = SemanticPoseQuatAngleDegrees(*got, qElbow);
        c.Check(Near(ang,0.0f,0.01f), "rotation matches");

        auto eval = src.Evaluate(1.0);
        c.Check(eval.Ok(), "evaluate ok");
        c.Check(eval.Pose.HasRotation(RK("Elbow", Laterality::Left)), "evaluated pose contains elbow");

        // deterministic
        auto eval2 = src.Evaluate(1.0);
        float det = SemanticPoseQuatAngleDegrees(*eval2.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta,
                                                 *eval.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta);
        c.Check(Near(det,0.0f,0.001f), "deterministic");

        // reset
        c.Check(src.ResetRole(RK("Elbow", Laterality::Left), &err), "reset");
        c.Check(!src.HasRole(RK("Elbow", Laterality::Left)), "no longer has role");
        auto eval3 = src.Evaluate(1.0);
        c.Check(!eval3.Pose.HasRotation(RK("Elbow", Laterality::Left)), "pose without role");

        // invalid role
        SemanticRoleKey bad; bad.Role = SemanticRole(""); bad.Lat = Laterality::Center;
        c.Check(!src.SetRoleRotation(bad, QId(), &err), "invalid role rejected");
        c.Check(!err.empty(), "error message set");

        // invalid quat
        c.Check(!src.SetRoleRotation(RK("Elbow", Laterality::Left), glm::quat(0,0,0,0), &err), "zero quat rejected");

        // nonexistent reset
        c.Check(!src.ResetRole(RK("Wrist", Laterality::Right), &err), "reset nonexistent fails");
    }

    c.Section("08-160 Isolation");
    {
        ManualMotionSource a("a");
        ManualMotionSource b("b");
        a.SetRoleRotation(RK("Elbow", Laterality::Left), QAxisDeg(10.0f,{1,0,0}));
        b.SetRoleRotation(RK("Elbow", Laterality::Left), QAxisDeg(50.0f,{1,0,0}));
        auto ea = a.Evaluate(0.0);
        auto eb = b.Evaluate(0.0);
        float aa = SemanticPoseQuatAngleDegrees(*ea.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, QId());
        float ab = SemanticPoseQuatAngleDegrees(*eb.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, QId());
        c.Check(Near(aa,10.0f,0.1f), "a independent");
        c.Check(Near(ab,50.0f,0.1f), "b independent");

        // mutate result doesn't affect source
        ea.Pose.SetRotation(RK("Elbow", Laterality::Left), QId());
        auto ea2 = a.Evaluate(0.0);
        float aa2 = SemanticPoseQuatAngleDegrees(*ea2.Pose.GetRotation(RK("Elbow", Laterality::Left)).LocalDelta, QId());
        c.Check(Near(aa2,10.0f,0.1f), "source not mutated by result mutation");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
