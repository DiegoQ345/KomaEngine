#include "Pure/TestSupport.hpp"

#include "Animation/SemanticConstraints.hpp"
#include "Animation/SemanticPose.hpp"

#include <glm/gtc/quaternion.hpp>
#include <cmath>
#include <iostream>

using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static SemanticRoleKey RK(const char* role, Laterality lat){ return SemanticRoleKey(SemanticRole(role), lat, std::nullopt); }
static glm::quat QAxisDeg(float deg, glm::vec3 axis){ return glm::normalize(glm::angleAxis(glm::radians(deg), glm::normalize(axis))); }
static float TwistDeg(const glm::quat& q, glm::vec3 axis){
    axis = glm::normalize(axis);
    glm::quat t,s; SC_DecomposeTwistSwing(glm::normalize(q), axis, t, s);
    return SC_TwistAngleDegrees(t, axis);
}

int main(){
    PureTest::Checks c;
    const glm::vec3 elbowAxis(1,0,0); // flexion axis (local)

    c.Section("1. Angular limit - within range");
    {
        SemanticPose pose;
        pose.SetRotation(RK("Elbow",Laterality::Left), QAxisDeg(30.0f, elbowAxis));
        SemanticConstraintSet set;
        AngularLimitConstraint lim; lim.Role = RK("Elbow",Laterality::Left); lim.Axis=elbowAxis; lim.MinDegrees=0.0f; lim.MaxDegrees=140.0f; lim.Weight=1.0f; lim.Enabled=true;
        set.AngularLimits.push_back(lim);
        auto r = ApplySemanticConstraints(pose, set);
        c.Check(r.Ok, "ok");
        c.Check(r.Diagnostics.size()==1 && r.Diagnostics[0].Applied, "applied");
        float ang = TwistDeg(*r.Pose.GetRotation(lim.Role).LocalDelta, elbowAxis);
        c.Check(std::abs(ang - 30.0f) < 0.5f, "angle preserved");
    }

    c.Section("2. Elbow hyperextension blocked (main acceptance)");
    {
        // hyperextension = negative angle beyond 0
        SemanticPose pose;
        pose.SetRotation(RK("Elbow",Laterality::Left), QAxisDeg(-25.0f, elbowAxis)); // hyperextended
        SemanticPose original = pose;

        SemanticConstraintSet set;
        AngularLimitConstraint lim; lim.Role = RK("Elbow",Laterality::Left); lim.Axis=elbowAxis; lim.MinDegrees=0.0f; lim.MaxDegrees=140.0f; lim.Weight=1.0f; lim.Enabled=true;
        set.AngularLimits.push_back(lim);

        auto r = ApplySemanticConstraints(pose, set);
        c.Check(r.Ok, "ok");
        float inAng = r.Diagnostics[0].InputAngleDegrees;
        float clamped = r.Diagnostics[0].ClampedAngleDegrees;
        float outAng = TwistDeg(*r.Pose.GetRotation(lim.Role).LocalDelta, elbowAxis);
        std::cout << "  [ELBOW] input="<<inAng<<" clamped="<<clamped<<" out="<<outAng<<"\n";
        c.Check(inAng < -20.0f, "input was hyperextended");
        c.Check(outAng >= -0.5f && outAng <= 0.5f, "clamped to 0 (no hyperextension)");
        // original unchanged
        float origAng = TwistDeg(*pose.GetRotation(lim.Role).LocalDelta, elbowAxis);
        c.Check(origAng < -20.0f, "original pose unchanged");
    }

    c.Section("3. Weight 0 keeps free");
    {
        SemanticPose pose; pose.SetRotation(RK("Elbow",Laterality::Left), QAxisDeg(-25.0f, elbowAxis));
        SemanticConstraintSet set; AngularLimitConstraint lim; lim.Role=RK("Elbow",Laterality::Left); lim.Axis=elbowAxis; lim.MinDegrees=0; lim.MaxDegrees=140; lim.Weight=0.0f; lim.Enabled=true; set.AngularLimits.push_back(lim);
        auto r = ApplySemanticConstraints(pose, set);
        float outAng = TwistDeg(*r.Pose.GetRotation(lim.Role).LocalDelta, elbowAxis);
        c.Check(outAng < -20.0f, "weight 0 preserved hyperextension");
    }

    c.Section("4. Weight 0.5 interpolates");
    {
        SemanticPose pose; pose.SetRotation(RK("Elbow",Laterality::Left), QAxisDeg(-20.0f, elbowAxis));
        SemanticConstraintSet set; AngularLimitConstraint lim; lim.Role=RK("Elbow",Laterality::Left); lim.Axis=elbowAxis; lim.MinDegrees=0; lim.MaxDegrees=140; lim.Weight=0.5f; lim.Enabled=true; set.AngularLimits.push_back(lim);
        auto r = ApplySemanticConstraints(pose, set);
        float outAng = TwistDeg(*r.Pose.GetRotation(lim.Role).LocalDelta, elbowAxis);
        std::cout << "  [HALF] out="<<outAng<<"\n";
        c.Check(outAng > -15.0f && outAng < -5.0f, "halfway between -20 and 0");
    }

    c.Section("5. Disabled restores free behavior");
    {
        SemanticPose pose; pose.SetRotation(RK("Elbow",Laterality::Left), QAxisDeg(-25.0f, elbowAxis));
        SemanticConstraintSet set; AngularLimitConstraint lim; lim.Role=RK("Elbow",Laterality::Left); lim.Axis=elbowAxis; lim.MinDegrees=0; lim.MaxDegrees=140; lim.Weight=1.0f; lim.Enabled=false; set.AngularLimits.push_back(lim);
        auto r = ApplySemanticConstraints(pose, set);
        float outAng = TwistDeg(*r.Pose.GetRotation(lim.Role).LocalDelta, elbowAxis);
        c.Check(outAng < -20.0f, "disabled keeps free");
        c.Check(r.Diagnostics[0].Skipped, "skipped");
    }

    c.Section("6. Above flexion limit / knee");
    {
        SemanticPose pose; pose.SetRotation(RK("Knee",Laterality::Right), QAxisDeg(160.0f, elbowAxis));
        SemanticConstraintSet set; AngularLimitConstraint lim; lim.Role=RK("Knee",Laterality::Right); lim.Axis=elbowAxis; lim.MinDegrees=0; lim.MaxDegrees=140; lim.Weight=1.0f; set.AngularLimits.push_back(lim);
        auto r = ApplySemanticConstraints(pose, set);
        float outAng = TwistDeg(*r.Pose.GetRotation(lim.Role).LocalDelta, elbowAxis);
        c.Check(outAng > 135.0f && outAng < 145.0f, "clamped to max 140");
    }

    c.Section("7. Orientation constraint");
    {
        SemanticPose pose; pose.SetRotation(RK("Wrist",Laterality::Left), QAxisDeg(0.0f, glm::vec3(0,1,0)));
        glm::quat target = QAxisDeg(90.0f, glm::vec3(0,1,0));
        SemanticConstraintSet set; OrientationConstraint oc; oc.Role=RK("Wrist",Laterality::Left); oc.TargetLocalDelta=target; oc.Weight=1.0f; oc.Enabled=true; set.Orientations.push_back(oc);
        auto r = ApplySemanticConstraints(pose, set);
        c.Check(r.Ok && r.Diagnostics[0].Applied, "applied");
        auto got = *r.Pose.GetRotation(oc.Role).LocalDelta;
        float ang = glm::degrees(2.0f*std::acos(std::clamp(std::abs(glm::dot(glm::normalize(got), glm::normalize(target))),0.0f,1.0f)));
        c.Check(ang < 1.0f, "reached target");

        // weight 0.5
        oc.Weight=0.5f; set.Orientations.clear(); set.Orientations.push_back(oc);
        auto r2 = ApplySemanticConstraints(pose,set);
        auto got2 = *r2.Pose.GetRotation(oc.Role).LocalDelta;
        float ang2 = glm::degrees(2.0f*std::acos(std::clamp(std::abs(glm::dot(glm::normalize(got2), glm::normalize(target))),0.0f,1.0f)));
        c.Check(ang2 > 30.0f && ang2 < 60.0f, "halfway");

        // disabled
        oc.Weight=1.0f; oc.Enabled=false; set.Orientations.clear(); set.Orientations.push_back(oc);
        auto r3 = ApplySemanticConstraints(pose,set);
        auto got3 = *r3.Pose.GetRotation(oc.Role).LocalDelta;
        float ang3 = glm::degrees(2.0f*std::acos(std::clamp(std::abs(glm::dot(glm::normalize(got3), glm::normalize(target))),0.0f,1.0f)));
        c.Check(ang3 > 80.0f, "disabled keeps free");
    }

    c.Section("8. Look-at");
    {
        SemanticPose pose; pose.SetRotation(RK("Head",Laterality::Center), glm::quat(1,0,0,0));
        SemanticConstraintSet set; LookAtConstraint lc; lc.Role=RK("Head",Laterality::Center);
        lc.ForwardLocal = glm::vec3(0,0,1); // facing +Z
        lc.TargetDirectionLocal = glm::vec3(1,0,0); // want to face +X (right)
        lc.Weight=1.0f; lc.Enabled=true;
        set.LookAts.push_back(lc);
        auto r = ApplySemanticConstraints(pose, set);
        c.Check(r.Ok && r.Diagnostics[0].Applied, "applied");
        // resulting delta should rotate +Z to +X
        glm::quat q = *r.Pose.GetRotation(lc.Role).LocalDelta;
        glm::vec3 fwd = glm::normalize(q * lc.ForwardLocal);
        float dot = glm::dot(fwd, glm::normalize(lc.TargetDirectionLocal));
        std::cout << "  [LOOKAT] dot="<<dot<<" fwd="<<fwd.x<<","<<fwd.y<<","<<fwd.z<<"\n";
        c.Check(dot > 0.99f, "faces target");

        // weight 0.5
        lc.Weight=0.5f; set.LookAts.clear(); set.LookAts.push_back(lc);
        auto r2 = ApplySemanticConstraints(pose,set);
        glm::vec3 fwd2 = glm::normalize((*r2.Pose.GetRotation(lc.Role).LocalDelta) * glm::vec3(0,0,1));
        float dot2 = glm::dot(fwd2, glm::normalize(glm::vec3(1,0,0)));
        c.Check(dot2 > 0.5f && dot2 < 0.95f, "partial");

        // disabled
        lc.Weight=1.0f; lc.Enabled=false; set.LookAts.clear(); set.LookAts.push_back(lc);
        auto r3 = ApplySemanticConstraints(pose,set);
        glm::vec3 fwd3 = glm::normalize((*r3.Pose.GetRotation(lc.Role).LocalDelta) * glm::vec3(0,0,1));
        c.Check(glm::dot(fwd3, glm::vec3(0,0,1)) > 0.99f, "disabled");

        // degenerate: target same as position (zero direction)
        lc.Enabled=true; lc.Weight=1.0f; lc.TargetDirectionLocal = glm::vec3(0,0,0); set.LookAts.clear(); set.LookAts.push_back(lc);
        auto r4 = ApplySemanticConstraints(pose,set);
        c.Check(r4.Diagnostics[0].Error, "degenerate target error");
        c.Check(!std::isnan(r4.Pose.GetRotation(lc.Role).LocalDelta->w), "no nan");

        // non-finite
        lc.TargetDirectionLocal = glm::vec3(NAN,0,0); set.LookAts.clear(); set.LookAts.push_back(lc);
        auto r5 = ApplySemanticConstraints(pose,set);
        c.Check(r5.Diagnostics[0].Error, "nan direction error");
    }

    c.Section("9. Invalid configs / missing role");
    {
        SemanticPose pose; pose.SetRotation(RK("Elbow",Laterality::Left), QAxisDeg(10,elbowAxis));
        SemanticConstraintSet set; AngularLimitConstraint lim; lim.Role=RK("Elbow",Laterality::Left); lim.Axis=elbowAxis; lim.MinDegrees=0; lim.MaxDegrees=140; lim.Weight=2.0f; set.AngularLimits.push_back(lim);
        auto r = ApplySemanticConstraints(pose,set);
        c.Check(r.Diagnostics[0].Error, "weight out of range");

        set.AngularLimits.clear(); lim.Weight=1.0f; lim.Role=RK("Knee",Laterality::Left); set.AngularLimits.push_back(lim);
        auto r2 = ApplySemanticConstraints(pose,set);
        c.Check(r2.Diagnostics[0].Skipped && !r2.Diagnostics[0].Error, "missing role skipped explicitly");

        // invalid quat target
        SemanticConstraintSet set2; OrientationConstraint oc; oc.Role=RK("Elbow",Laterality::Left); oc.TargetLocalDelta = glm::quat(0,0,0,0); set2.Orientations.push_back(oc);
        auto r3 = ApplySemanticConstraints(pose,set2);
        c.Check(r3.Diagnostics[0].Error, "invalid target quat");
    }

    c.Section("10. Determinism / no mutation");
    {
        SemanticPose pose; pose.SetRotation(RK("Elbow",Laterality::Left), QAxisDeg(-30.0f, elbowAxis));
        SemanticPose copy = pose;
        SemanticConstraintSet set; AngularLimitConstraint lim; lim.Role=RK("Elbow",Laterality::Left); lim.Axis=elbowAxis; lim.MinDegrees=0; lim.MaxDegrees=140; lim.Weight=1.0f; set.AngularLimits.push_back(lim);
        auto r1 = ApplySemanticConstraints(pose,set);
        auto r2 = ApplySemanticConstraints(pose,set);
        float a1 = TwistDeg(*r1.Pose.GetRotation(lim.Role).LocalDelta, elbowAxis);
        float a2 = TwistDeg(*r2.Pose.GetRotation(lim.Role).LocalDelta, elbowAxis);
        c.Check(std::abs(a1-a2) < 1e-4f, "deterministic");
        float orig = TwistDeg(*pose.GetRotation(lim.Role).LocalDelta, elbowAxis);
        c.Check(orig < -25.0f, "input not mutated");
        // pose equals copy
        auto cmp = CompareSemanticPose(pose, copy);
        c.Check(cmp.Equivalent, "input identical to copy");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
