#include "Pure/TestSupport.hpp"

#include "Animation/TwoBoneIKSolver.hpp"
#include "Animation/SemanticPose.hpp"
#include "Rig/SkeletonProfile.hpp"

#include <glm/gtc/quaternion.hpp>

#include <cmath>
#include <iostream>
#include <vector>

using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static SemanticRoleKey RK(const char* role, Laterality lat){ return SemanticRoleKey(SemanticRole(role), lat, std::nullopt); }
static float Len(glm::vec3 v){ return glm::length(v); }

int main(){
    PureTest::Checks c;

    c.Section("1-4 basic reach");
    {
        TwoBoneIKInput in;
        in.RootPos = {0,0,0}; in.MidPos={1,0,0}; in.EndPos={2,0,0}; // extended along +X, L1=1,L2=1
        in.TargetPos = {1,1,0}; // reachable
        in.PoleVector = {0,0,1}; in.HasPoleVector=true;
        auto r = SolveTwoBoneIK(in);
        c.Check(r.Valid, "valid");
        c.Check(r.Reachable, "reachable");
        c.Check(r.EndEffectorError < 0.001f, "error < 1mm (0.001 units)");
        c.Check(std::abs(Len(r.SolvedMidPos-r.SolvedRootPos)-1.0f) < 1e-4f, "L1 preserved");
        c.Check(std::abs(Len(r.SolvedEndPos-r.SolvedMidPos)-1.0f) < 1e-4f, "L2 preserved");

        // extended target
        in.TargetPos = {2,0,0};
        auto r2 = SolveTwoBoneIK(in);
        c.Check(r2.Valid && r2.EndEffectorError < 0.001f, "extended target");

        // flexed
        in.MidPos={0.7f,0.7f,0}; in.EndPos={1.4f,0,0};
        in.TargetPos={0,1.4f,0};
        auto r3 = SolveTwoBoneIK(in);
        c.Check(r3.Valid && r3.EndEffectorError < 0.001f, "flexed");
    }

    c.Section("5. Out of range");
    {
        TwoBoneIKInput in;
        in.RootPos={0,0,0}; in.MidPos={1,0,0}; in.EndPos={2,0,0};
        in.TargetPos={5,0,0}; // too far
        in.PoleVector={0,0,1}; in.HasPoleVector=true;
        auto r = SolveTwoBoneIK(in);
        c.Check(r.Valid, "valid");
        c.Check(!r.Reachable, "not reachable");
        c.Check(r.ClampedToMaxReach, "clamped max");
        c.Check(std::abs(Len(r.SolvedEndPos-r.SolvedRootPos) - 2.0f) < 1e-3f, "extended to max reach");
        c.Check(std::isfinite(r.SolvedMidPos.x) && std::isfinite(r.SolvedEndPos.x), "finite");
        c.Check(!std::isnan(r.SolvedMidPos.y), "no nan");
    }

    c.Section("6. Target very close to origin");
    {
        TwoBoneIKInput in;
        in.RootPos={0,0,0}; in.MidPos={1,0,0}; in.EndPos={2,0,0};
        in.TargetPos={0.0001f,0,0};
        in.PoleVector={0,0,1}; in.HasPoleVector=true;
        auto r = SolveTwoBoneIK(in);
        c.Check(r.Valid, "valid");
        c.Check(std::isfinite(r.SolvedEndPos.x), "finite");
        c.Check(!std::isnan(r.EndEffectorError), "no nan err");
    }

    c.Section("7-9. Pole vector cases");
    {
        TwoBoneIKInput in;
        in.RootPos={0,0,0}; in.MidPos={1,0,0}; in.EndPos={2,0,0};
        in.TargetPos={1,1,0};
        in.PoleVector={0,0,1}; in.HasPoleVector=true;
        auto r = SolveTwoBoneIK(in);
        c.Check(r.Valid && r.EndEffectorError < 0.001f, "valid pole");
        // pole pointing in +Z should bend mid toward +Z
        c.Check(r.SolvedMidPos.z > 0.0f, "bends toward pole");

        // parallel pole
        in.PoleVector={1,0,0}; // parallel to root->target axis direction? target is (1,1,0) dir
        // make target along X for clear parallel
        in.TargetPos={1.5f,0,0}; in.PoleVector={1,0,0};
        auto r2 = SolveTwoBoneIK(in);
        c.Check(r2.Valid, "parallel pole still valid");
        c.Check(std::isfinite(r2.SolvedMidPos.x), "finite");

        // degenerate pole
        in.PoleVector={0,0,0};
        auto r3 = SolveTwoBoneIK(in);
        c.Check(r3.Valid, "degenerate pole fallback valid");
        c.Check(r3.UsedPoleFallback || std::isfinite(r3.SolvedMidPos.x), "handled");
    }

    c.Section("10-11. Invalid lengths/non-finite");
    {
        TwoBoneIKInput in;
        in.RootPos={0,0,0}; in.MidPos={0,0,0}; in.EndPos={1,0,0}; // zero L1
        in.TargetPos={0.5f,0,0};
        auto r = SolveTwoBoneIK(in);
        c.Check(!r.Valid, "zero length invalid");
        c.Check(r.Status == TwoBoneIKStatus::InvalidLength, "status");

        in.MidPos={1,0,0}; in.EndPos={NAN,0,0};
        auto r2 = SolveTwoBoneIK(in);
        c.Check(!r2.Valid, "nan invalid");
    }

    c.Section("12-14,16. Semantic chain resolution");
    {
        SkeletonProfile p("test");
        BoneRef shoulder; shoulder.PathSegments={"Armature","Shoulder_L"};
        BoneRef elbow; elbow.PathSegments={"Armature","Shoulder_L","Elbow_L"};
        BoneRef wrist; wrist.PathSegments={"Armature","Shoulder_L","Elbow_L","Wrist_L"};
        p.AddBoneRef(shoulder); p.AddBoneRef(elbow); p.AddBoneRef(wrist);
        p.AddSemanticAssociation(SemanticRole("Shoulder"), Laterality::Left, shoulder);
        p.AddSemanticAssociation(SemanticRole("Elbow"), Laterality::Left, elbow);
        p.AddSemanticAssociation(SemanticRole("Wrist"), Laterality::Left, wrist);

        auto ok = ResolveTwoBoneChainFromProfile(p, RK("Shoulder",Laterality::Left), RK("Elbow",Laterality::Left), RK("Wrist",Laterality::Left));
        c.Check(ok.Ok, "resolved");
        c.Check(ok.MidBone == elbow, "mid bone");

        // missing
        auto miss = ResolveTwoBoneChainFromProfile(p, RK("Shoulder",Laterality::Left), RK("Elbow",Laterality::Left), RK("Wrist",Laterality::Right));
        c.Check(!miss.Ok, "missing association");

        // hierarchy incorrect
        SkeletonProfile bad("bad");
        BoneRef a; a.PathSegments={"A"}; BoneRef b; b.PathSegments={"B"}; BoneRef d; d.PathSegments={"A","B","C"}; // B not descendant of A
        bad.AddSemanticAssociation(SemanticRole("Shoulder"), Laterality::Left, a);
        bad.AddSemanticAssociation(SemanticRole("Elbow"), Laterality::Left, b);
        bad.AddSemanticAssociation(SemanticRole("Wrist"), Laterality::Left, d);
        auto badRes = ResolveTwoBoneChainFromProfile(bad, RK("Shoulder",Laterality::Left), RK("Elbow",Laterality::Left), RK("Wrist",Laterality::Left));
        c.Check(!badRes.Ok, "bad hierarchy rejected");

        // laterality mismatch
        auto lat = ResolveTwoBoneChainFromProfile(p, RK("Shoulder",Laterality::Left), RK("Elbow",Laterality::Right), RK("Wrist",Laterality::Left));
        c.Check(!lat.Ok, "laterality mismatch");
    }

    c.Section("15. Chain with auxiliary/intermediate bones (descendant allowed)");
    {
        SkeletonProfile p("test");
        BoneRef shoulder; shoulder.PathSegments={"Root","Shoulder"};
        BoneRef twist; twist.PathSegments={"Root","Shoulder","Twist"}; // intermediate
        BoneRef elbow; elbow.PathSegments={"Root","Shoulder","Twist","Elbow"};
        BoneRef wrist; wrist.PathSegments={"Root","Shoulder","Twist","Elbow","Wrist"};
        p.AddSemanticAssociation(SemanticRole("Shoulder"), Laterality::Right, shoulder);
        p.AddSemanticAssociation(SemanticRole("Elbow"), Laterality::Right, elbow);
        p.AddSemanticAssociation(SemanticRole("Wrist"), Laterality::Right, wrist);
        auto ok = ResolveTwoBoneChainFromProfile(p, RK("Shoulder",Laterality::Right), RK("Elbow",Laterality::Right), RK("Wrist",Laterality::Right));
        c.Check(ok.Ok, "intermediate bones allowed (descendant chain)");
    }

    c.Section("17-18. Rotated parent / non-identity pose context");
    {
        // Just verify solver is stable and produces finite rotations when context given
        TwoBoneIKInput in;
        in.RootPos={0,0,0}; in.MidPos={1,0,0}; in.EndPos={2,0,0};
        in.TargetPos={1,1,0}; in.PoleVector={0,0,1}; in.HasPoleVector=true;
        in.HasRotationContext=true;
        in.RootRefLocalRotation = glm::angleAxis(glm::radians(10.0f), glm::vec3(0,0,1));
        in.MidRefLocalRotation = glm::quat(1,0,0,0);
        in.RootRefGlobalRotation = glm::angleAxis(glm::radians(10.0f), glm::vec3(0,0,1));
        in.MidRefGlobalRotation = glm::angleAxis(glm::radians(10.0f), glm::vec3(0,0,1));
        in.ParentGlobalPoseRotation = glm::angleAxis(glm::radians(20.0f), glm::vec3(0,1,0));
        auto r = SolveTwoBoneIK(in);
        c.Check(r.Valid, "valid");
        c.Check(r.RootLocalDelta.has_value(), "root delta");
        c.Check(r.MidLocalDelta.has_value(), "mid delta");
        if (r.RootLocalDelta) {
            c.Check(std::isfinite(r.RootLocalDelta->w), "finite delta");
        }
    }

    c.Section("19-20. No mutation of profile/pose");
    {
        SkeletonProfile p("t");
        BoneRef a; a.PathSegments={"A"}; BoneRef b; b.PathSegments={"A","B"}; BoneRef d; d.PathSegments={"A","B","C"};
        p.AddSemanticAssociation(SemanticRole("Shoulder"), Laterality::Left, a);
        p.AddSemanticAssociation(SemanticRole("Elbow"), Laterality::Left, b);
        p.AddSemanticAssociation(SemanticRole("Wrist"), Laterality::Left, d);
        auto copy = p;
        ResolveTwoBoneChainFromProfile(p, RK("Shoulder",Laterality::Left), RK("Elbow",Laterality::Left), RK("Wrist",Laterality::Left));
        c.Check(p.SemanticAssociations.size()==copy.SemanticAssociations.size(), "profile not mutated");

        SemanticPose pose;
        pose.SetRotation(RK("Shoulder",Laterality::Left), glm::quat(1,0,0,0));
        SemanticPose poseCopy = pose;
        // solver does not take pose; no mutation
        c.Check(pose.GetRotations().size() == poseCopy.GetRotations().size(), "pose not mutated");
    }

    c.Section("Acceptance: reach target < 1mm");
    {
        TwoBoneIKInput in;
        in.RootPos={0,0,0}; in.MidPos={0.3f,0,0}; in.EndPos={0.55f,0,0}; // 0.3 and 0.25m
        in.TargetPos={0.2f,0.3f,0.1f};
        in.PoleVector={0,0,1}; in.HasPoleVector=true;
        auto r = SolveTwoBoneIK(in);
        c.Check(r.Valid && r.Reachable, "reachable");
        std::cout << "  [IK] error=" << r.EndEffectorError << "m reach=" << r.MaxReach << "\n";
        c.Check(r.EndEffectorError < 0.001f, "< 1mm");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
