#include "Pure/TestSupport.hpp"

#include "Animation/CorrectiveBoneDriverEvaluator.hpp"
#include "Animation/DeformableRigPose.hpp"
#include "Animation/ReferencePose.hpp"
#include "Animation/SemanticPose.hpp"
#include "Animation/SemanticPoseApplier.hpp"
#include "Assets/Import/ModelImporter.hpp"
#include "Rig/SkeletonProfile.hpp"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <vector>

using namespace KomaEngine;
using namespace KomaEngine::Animation;
using namespace KomaEngine::Rig;

static bool Near(float a, float b, float eps = 1e-4f) { return std::fabs(a-b) <= eps; }
static glm::quat QId() { return glm::quat(1,0,0,0); }
static glm::quat QDeg(float deg, glm::vec3 axis) { return glm::normalize(glm::angleAxis(glm::radians(deg), glm::normalize(axis))); }
static glm::mat4 TRS(const glm::vec3& t, const glm::quat& r, const glm::vec3& s)
{ return glm::translate(glm::mat4(1.0f), t) * glm::mat4_cast(glm::normalize(r)) * glm::scale(glm::mat4(1.0f), s); }
static SemanticRoleKey RK(const char* role, Laterality lat) { return SemanticRoleKey(SemanticRole(role), lat, std::nullopt); }
static ModelNode N(const std::string& name, const glm::vec3& t, const glm::quat& r = QId(), const glm::vec3& s = glm::vec3(1.0f))
{ ModelNode n; n.Name=name; n.LocalTransform=TRS(t,r,s); return n; }
static Model MakeModelFromRoot(const ModelNode& root)
{
    Model m; m.Name="Rig"; m.RootNode=root; m.NodeTable.clear();
    std::function<void(const ModelNode&)> flatten = [&](const ModelNode& node){ m.NodeTable.push_back(std::make_shared<ModelNode>(node)); for (const auto& ch: node.Children) flatten(ch); };
    flatten(m.RootNode); return m;
}
static glm::quat GetLocalRot(const DeformableRigPose& pose, const std::string& name)
{
    auto idx = pose.FindNodeIndexByName(name);
    glm::vec3 t,s; glm::quat r=QId();
    ReferencePose::DecomposeLocalTransformTRS(pose.LocalTransforms[*idx], t, r, s);
    return glm::normalize(r);
}
static bool MatNear(const glm::mat4& a, const glm::mat4& b, float eps=1e-4f)
{ for(int c=0;c<4;++c) for(int r=0;r<4;++r) if(std::fabs(a[c][r]-b[c][r])>eps) return false; return true; }

struct RigFixture {
    Model model;
    ReferencePose ref;
    SkeletonProfile profile;
};

static RigFixture BuildElbowRig()
{
    // Root -> Shoulder_R -> Elbow_R -> Wrist_R
    //       -> Shoulder_R -> ElbowCorrective (corrective bone, child of shoulder, sibling-ish not on main chain end)
    //       -> Hip_L -> Knee_L (independent)
    // Corrective bone is placed as child of Shoulder_R so it's in hierarchy.
    ModelNode root = N("Root", glm::vec3(0,0,0));
    ModelNode shoulder = N("Shoulder_R", glm::vec3(-0.2f,1.4f,0));
    ModelNode elbow = N("Elbow_R", glm::vec3(-0.3f,0,0));
    ModelNode wrist = N("Wrist_R", glm::vec3(-0.25f,0,0));
    ModelNode elbowCorr = N("ElbowCorrective_R", glm::vec3(-0.15f,0,0)); // corrective aux
    ModelNode hipL = N("Hip_L", glm::vec3(0.1f,0.9f,0));
    ModelNode kneeL = N("Knee_L", glm::vec3(0,-0.4f,0));
    elbow.Children.push_back(wrist);
    shoulder.Children.push_back(elbow);
    shoulder.Children.push_back(elbowCorr);
    hipL.Children.push_back(kneeL);
    root.Children.push_back(shoulder);
    root.Children.push_back(hipL);

    RigFixture f;
    f.model = MakeModelFromRoot(root);
    f.ref = *ReferencePose::CaptureBindPose(f.model);
    f.profile = SkeletonProfile("p");
    f.profile.AddBoneRef(BoneRef({"Root","Shoulder_R"},"Shoulder_R"));
    f.profile.AddSemanticAssociation(SemanticRole("Shoulder"), Laterality::Right, std::nullopt, BoneRef({"Root","Shoulder_R"},"Shoulder_R"));
    f.profile.AddBoneRef(BoneRef({"Root","Shoulder_R","Elbow_R"},"Elbow_R"));
    f.profile.AddSemanticAssociation(SemanticRole("Elbow"), Laterality::Right, std::nullopt, BoneRef({"Root","Shoulder_R","Elbow_R"},"Elbow_R"));
    f.profile.AddBoneRef(BoneRef({"Root","Shoulder_R","Elbow_R","Wrist_R"},"Wrist_R"));
    f.profile.AddSemanticAssociation(SemanticRole("Wrist"), Laterality::Right, std::nullopt, BoneRef({"Root","Shoulder_R","Elbow_R","Wrist_R"},"Wrist_R"));
    f.profile.AddBoneRef(BoneRef({"Root","Hip_L"},"Hip_L"));
    f.profile.AddSemanticAssociation(SemanticRole("Hip"), Laterality::Left, std::nullopt, BoneRef({"Root","Hip_L"},"Hip_L"));
    f.profile.AddBoneRef(BoneRef({"Root","Hip_L","Knee_L"},"Knee_L"));
    f.profile.AddSemanticAssociation(SemanticRole("Knee"), Laterality::Left, std::nullopt, BoneRef({"Root","Hip_L","Knee_L"},"Knee_L"));
    f.profile.AddBoneRef(BoneRef({"Root","Shoulder_R","ElbowCorrective_R"},"ElbowCorrective_R"));
    return f;
}

static CorrectiveBoneDriverConfig MakeElbowDriver()
{
    CorrectiveBoneDriverConfig d;
    d.Id = "elbow.corrective";
    d.CorrectiveBone = BoneRef({"Root","Shoulder_R","ElbowCorrective_R"},"ElbowCorrective_R");
    d.DriverRole = RK("Elbow", Laterality::Right);
    d.MeasurementAxisLocal = glm::vec3(0,0,1); // measure bend around Z
    d.Curve = { {0.0f, 0.0f}, {45.0f, 0.5f}, {90.0f, 1.0f} };
    d.MaxRotationDelta = QDeg(20.0f, glm::vec3(0,1,0)); // corrective rotation at full weight
    d.Enabled = true;
    return d;
}

int main()
{
    PureTest::Checks c;

    c.Section("A - Neutral pose / zero curve => identity relative to reference");
    {
        RigFixture f = BuildElbowRig();
        f.profile.CorrectiveBoneDrivers.push_back(MakeElbowDriver());
        SemanticPose pose; // neutral
        auto res = ApplySemanticPoseToRig(f.profile, f.ref, f.model, pose);
        c.Check(res.Ok, "ok");
        auto iCorr = *res.Pose.FindNodeIndexByName("ElbowCorrective_R");
        c.Check(MatNear(res.Pose.LocalTransforms[iCorr], f.ref.GetNodeLocalTransforms()[iCorr], 1e-5f), "corrective stays at reference");
        // no corrective applied count? weight 0 at angle 0 => still applies identity (stable). Count may be 1.
    }

    c.Section("B - Curve evaluation");
    {
        using Rig::CorrectiveDriverRules::EvaluateCurve;
        std::vector<Rig::CorrectiveDriverCurvePoint> curve = {{0,0},{45,0.5f},{90,1.0f}};
        c.Check(Near(EvaluateCurve(curve, 0.0f), 0.0f), "at 0");
        c.Check(Near(EvaluateCurve(curve, 45.0f), 0.5f), "at 45");
        c.Check(Near(EvaluateCurve(curve, 90.0f), 1.0f), "at 90");
        c.Check(Near(EvaluateCurve(curve, 22.5f), 0.25f), "interp 22.5");
        c.Check(Near(EvaluateCurve(curve, 67.5f), 0.75f), "interp 67.5");
        c.Check(Near(EvaluateCurve(curve, -10.0f), 0.0f), "below min clamp no extrap");
        c.Check(Near(EvaluateCurve(curve, 120.0f), 1.0f), "above max clamp no extrap");
        // invalid curves
        c.Check(!Rig::CorrectiveDriverRules::IsValidCurve({{0,0}}), "single point invalid");
        c.Check(!Rig::CorrectiveDriverRules::IsValidCurve({{10,0},{0,1}}), "unsorted invalid");
        c.Check(!Rig::CorrectiveDriverRules::IsValidCurve({{0,-1},{10,1}}), "weight out of range invalid");
    }

    c.Section("C - Elbow driver activates corrective; main bone and independent chain intact");
    {
        RigFixture f = BuildElbowRig();
        f.profile.CorrectiveBoneDrivers.push_back(MakeElbowDriver());
        SemanticPose pose;
        pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(90.0f, glm::vec3(0,0,1))); // 90 around Z

        auto refBuilt = *DeformableRigPose::BuildFromReferencePose(f.model, f.ref);
        auto res = ApplySemanticPoseToRig(f.profile, f.ref, f.model, pose);
        c.Check(res.Ok, "ok");
        c.Check(res.CorrectiveBonesAppliedCount == 1, "corrective applied");

        auto iCorr = *res.Pose.FindNodeIndexByName("ElbowCorrective_R");
        auto iElbow = *res.Pose.FindNodeIndexByName("Elbow_R");
        auto iHipL = *res.Pose.FindNodeIndexByName("Hip_L");
        auto iKneeL = *res.Pose.FindNodeIndexByName("Knee_L");

        // corrective changed from reference
        c.Check(!MatNear(res.Pose.LocalTransforms[iCorr], f.ref.GetNodeLocalTransforms()[iCorr], 1e-4f), "corrective changed");
        // corrective is ref * maxDelta (weight 1 at 90deg)
        glm::vec3 t,s; glm::quat rRef;
        ReferencePose::DecomposeLocalTransformTRS(f.ref.GetNodeLocalTransforms()[iCorr], t, rRef, s);
        glm::quat expectedR = glm::normalize(glm::normalize(rRef) * QDeg(20.0f, glm::vec3(0,1,0)));
        glm::vec3 t2,s2; glm::quat rGot;
        ReferencePose::DecomposeLocalTransformTRS(res.Pose.LocalTransforms[iCorr], t2, rGot, s2);
        c.Check(SemanticPoseQuatAngleDegrees(rGot, expectedR) < 0.5f, "corrective matches expected");
        // translation/scale preserved
        c.Check(glm::length(t2-t) < 1e-4f, "corrective translation preserved");
        c.Check(glm::length(s2-s) < 1e-4f, "corrective scale preserved");

        // main bone still has its semantic rotation (not replaced by corrective)
        glm::vec3 te,se; glm::quat rElbow;
        ReferencePose::DecomposeLocalTransformTRS(res.Pose.LocalTransforms[iElbow], te, rElbow, se);
        float elbowAngle = SemanticPoseQuatAngleDegrees(rElbow, QId());
        c.Check(elbowAngle > 80.0f, "elbow main bone rotated");

        // independent chain intact
        c.Check(MatNear(res.Pose.LocalTransforms[iHipL], f.ref.GetNodeLocalTransforms()[iHipL], 1e-5f), "hipL intact");
        c.Check(MatNear(res.Pose.LocalTransforms[iKneeL], f.ref.GetNodeLocalTransforms()[iKneeL], 1e-5f), "kneeL intact");
    }

    c.Section("D - Shoulder driver independent");
    {
        RigFixture f = BuildElbowRig();
        // add shoulder corrective
        CorrectiveBoneDriverConfig d;
        d.Id = "shoulder.corrective";
        d.CorrectiveBone = BoneRef({"Root","Shoulder_R","ElbowCorrective_R"},"ElbowCorrective_R");
        d.DriverRole = RK("Shoulder", Laterality::Right);
        d.MeasurementAxisLocal = glm::vec3(0,0,1);
        d.Curve = {{0,0},{60,1.0f}};
        d.MaxRotationDelta = QDeg(10.0f, glm::vec3(1,0,0));
        d.Enabled = true;
        f.profile.CorrectiveBoneDrivers.push_back(d);

        // drive shoulder, not elbow
        SemanticPose pose;
        pose.SetRotation(RK("Shoulder", Laterality::Right), QDeg(60.0f, glm::vec3(0,0,1)));
        auto res = ApplySemanticPoseToRig(f.profile, f.ref, f.model, pose);
        c.Check(res.Ok, "ok");
        auto iCorr = *res.Pose.FindNodeIndexByName("ElbowCorrective_R");
        c.Check(!MatNear(res.Pose.LocalTransforms[iCorr], f.ref.GetNodeLocalTransforms()[iCorr], 1e-4f), "corrective activated by shoulder");
        // elbow unchanged
        auto iElbow = *res.Pose.FindNodeIndexByName("Elbow_R");
        c.Check(MatNear(res.Pose.LocalTransforms[iElbow], f.ref.GetNodeLocalTransforms()[iElbow], 1e-5f), "elbow unchanged");
    }

    c.Section("E - Determinism and no accumulation / return to neutral");
    {
        RigFixture f = BuildElbowRig();
        f.profile.CorrectiveBoneDrivers.push_back(MakeElbowDriver());
        SemanticPose pose;
        pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(90.0f, glm::vec3(0,0,1)));

        auto r1 = ApplySemanticPoseToRig(f.profile, f.ref, f.model, pose);
        auto r2 = ApplySemanticPoseToRig(f.profile, f.ref, f.model, pose);
        auto r3 = ApplySemanticPoseToRig(f.profile, f.ref, f.model, pose);
        auto iCorr = *r1.Pose.FindNodeIndexByName("ElbowCorrective_R");
        c.Check(MatNear(r1.Pose.LocalTransforms[iCorr], r2.Pose.LocalTransforms[iCorr], 1e-6f), "deterministic 1==2");
        c.Check(MatNear(r2.Pose.LocalTransforms[iCorr], r3.Pose.LocalTransforms[iCorr], 1e-6f), "deterministic 2==3 (no accumulation)");

        // return to neutral
        SemanticPose neutral;
        auto rn = ApplySemanticPoseToRig(f.profile, f.ref, f.model, neutral);
        c.Check(MatNear(rn.Pose.LocalTransforms[iCorr], f.ref.GetNodeLocalTransforms()[iCorr], 1e-5f), "neutral restores reference");

        // apply bent again after neutral -> same as before
        auto r4 = ApplySemanticPoseToRig(f.profile, f.ref, f.model, pose);
        c.Check(MatNear(r4.Pose.LocalTransforms[iCorr], r1.Pose.LocalTransforms[iCorr], 1e-5f), "re-apply after neutral same result");
    }

    c.Section("F - Invalid config => diagnostic + fallback (no wrong mutation)");
    {
        RigFixture f = BuildElbowRig();
        CorrectiveBoneDriverConfig bad = MakeElbowDriver();
        bad.Curve = {{0,0}}; // invalid
        f.profile.CorrectiveBoneDrivers.push_back(bad);
        SemanticPose pose; pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(90.0f, glm::vec3(0,0,1)));
        auto res = ApplySemanticPoseToRig(f.profile, f.ref, f.model, pose);
        c.Check(res.Ok, "ok structurally");
        auto iCorr = *res.Pose.FindNodeIndexByName("ElbowCorrective_R");
        // no correction applied (fallback) - stays at reference
        c.Check(MatNear(res.Pose.LocalTransforms[iCorr], f.ref.GetNodeLocalTransforms()[iCorr], 1e-5f), "invalid curve => no correction");
        c.Check(!res.Diagnostics.empty(), "diagnostic reported");
    }

    c.Section("G - No mutation of inputs");
    {
        RigFixture f = BuildElbowRig();
        f.profile.CorrectiveBoneDrivers.push_back(MakeElbowDriver());
        SemanticPose pose; pose.SetRotation(RK("Elbow", Laterality::Right), QDeg(90.0f, glm::vec3(0,0,1)));
        SemanticPose poseCopy = pose;
        auto refBefore = f.ref.GetNodeLocalTransforms();
        auto driversCount = f.profile.CorrectiveBoneDrivers.size();
        auto res = ApplySemanticPoseToRig(f.profile, f.ref, f.model, pose);
        c.Check(res.Ok, "ok");
        auto cmp = CompareSemanticPose(pose, poseCopy);
        c.Check(cmp.Ok && cmp.Equivalent, "SemanticPose not mutated");
        bool same = true;
        for(size_t i=0;i<refBefore.size();++i) if(!MatNear(f.ref.GetNodeLocalTransforms()[i], refBefore[i], 1e-6f)) same=false;
        c.Check(same, "ReferencePose not mutated");
        c.Check(f.profile.CorrectiveBoneDrivers.size() == driversCount, "profile not mutated");
    }

    std::cout << "Passed: " << c.Passed << "\nFailed: " << c.Failed << "\n";
    return c.Failed == 0 ? 0 : 1;
}
